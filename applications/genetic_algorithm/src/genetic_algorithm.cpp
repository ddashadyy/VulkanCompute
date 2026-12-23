#include "genetic_algorithm.hpp"
#include "population.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>

namespace ga {
    namespace {

        struct InitParams
        {
            uint32_t seed;
            float lower, upper;
        };
        struct SelectionParams
        {
            uint32_t seed, generation, islandSize, elitism;
        };
        struct CrossoverParams
        {
            uint32_t seed, generation, dimensions;
        };
        struct MutationParams
        {
            uint32_t seed, generation;
            float probability, lower, upper, sigma;
            uint32_t islandGenes, eliteGenes;
        };
        struct CollectParams
        {
            uint32_t seed, generation, dimensions, islandSize, migrants;
        };
        struct MigrationParams
        {
            uint32_t dimensions, islandSize, migrants;
        };

        static_assert(sizeof(GenerationStats) == 8 && sizeof(MutationParams) == 32);

        void Validate(const CustomConfig& c, const vkc::Capabilities& caps)
        {
            if (!c.populationSize || !c.dimensions || !c.islandCount || c.populationSize % c.islandCount)
                throw std::invalid_argument("Need positive dimensions and equally sized nonempty islands");
            if (!std::isfinite(c.lowerBound) || !std::isfinite(c.upperBound) || c.lowerBound >= c.upperBound)
                throw std::invalid_argument("Invalid gene bounds");
            if (c.mutationProbability && !(*c.mutationProbability >= 0 && *c.mutationProbability <= 1))
                throw std::invalid_argument("Mutation probability must be in [0,1]");
            if (c.migrationInterval && c.islandCount > 1 && (!c.fraction || c.fraction > c.IslandSize()))
                throw std::invalid_argument("Migration requires 1 <= fraction <= island size");
            if (c.elitism && c.IslandSize() < 2)
                throw std::invalid_argument("Elitism needs at least two individuals per island. Try --no-elitism.");
            if (c.elitism && c.islandCount > 1 && c.migrationInterval && c.migrationInterval <= c.generations &&
                c.fraction == 1)
                throw std::invalid_argument("Full migration overwrites elites. Use --fraction 2 or --no-elitism.");
            if (!std::has_single_bit(c.groupSize) || c.groupSize > caps.maxLocalX || c.groupSize > 1024)
                throw std::invalid_argument("Group size must be a supported power of two up to 1024");

            const uint64_t genes = uint64_t(c.populationSize) * c.dimensions;
            if (genes > caps.maxStorageBytes / sizeof(float) || uint64_t(c.populationSize) * 8 > caps.maxStorageBytes ||
                (uint64_t(c.generations) + 1) * sizeof(GenerationStats) > caps.maxStorageBytes ||
                (uint64_t(c.dimensions) + 1) * sizeof(float) > caps.maxStorageBytes)
                throw std::invalid_argument("Buffer exceeds device storage limit");

            if (c.populationSize > caps.maxGroupsX || c.populationSize > UINT32_MAX / c.groupSize ||
                genes > uint64_t(caps.maxGroupsX) * c.groupSize)
                throw std::invalid_argument("Dispatch exceeds device limits; increase group size or reduce population");
        }

    }

    struct GeneticAlgorithm::State
    {
        struct Passes
        {
            vkc::Bindings fitness, statistics, selection, crossover, mutation;
            std::optional<vkc::Bindings> collect, distribute;
        };

        CustomConfig config;

        vkc::CommandList cmd;
        vkc::Buffer history, record;
        vkc::Bindings init;

        std::vector<Passes> passes;

        uint32_t migrants = 0;

        std::vector<GenerationStats> results;
        std::vector<float> bestPoint;

        State(vkc::Context& gpu, const CustomConfig& c, Population& population)
            : config(c), cmd(gpu), history(gpu, (size_t(c.generations) + 1) * sizeof(GenerationStats)),
              record(gpu, (size_t(c.dimensions) + 1) * sizeof(float)),
              init(vkc::Kernel(gpu, std::filesystem::path(VKC_SHADER_DIR) / "initialization.spv",
                               {c.groupSize, 1, sizeof(InitParams)})
                       .bind(population.GetCurrentPopulation()))
        {
            const std::filesystem::path shaders = VKC_SHADER_DIR;

            auto kernel = [&](const char* file, uint32_t bindings, uint32_t bytes) {
                return vkc::Kernel(gpu, shaders / file, {c.groupSize, bindings, bytes});
            };

            auto fitness = kernel("fitness.spv", 2, 4);
            auto statistics = kernel("statistics.spv", 4, 4);
            auto selection = kernel("selection.spv", 2, sizeof(SelectionParams));
            auto crossover = kernel("crossover.spv", 3, sizeof(CrossoverParams));
            auto mutation = kernel("mutation.spv", 1, sizeof(MutationParams));

            vkc::Buffer parents(gpu, size_t(c.populationSize) * 8);

            // Index i names the source generation.
            passes.reserve(2);
            for (int i = 0; i < 2; ++i)
            {
                auto& genes = population.GetCurrentPopulation();
                auto& scores = population.GetCurrentFitness();
                auto& next = population.GetNextPopulation();

                passes.push_back({fitness.bind(genes, scores),
                                  statistics.bind(scores, history, genes, record),
                                  selection.bind(scores, parents),
                                  crossover.bind(genes, parents, next),
                                  mutation.bind(next),
                                  {},
                                  {}});
                population.SwapBuffers();
            }
            if (c.islandCount > 1 && c.migrationInterval && c.migrationInterval <= c.generations)
            {
                migrants = c.IslandSize() / c.fraction;

                const size_t count = size_t(migrants) * c.islandCount;
                vkc::Buffer pool(gpu, count * c.dimensions * sizeof(float)), scores(gpu, count * sizeof(float));

                auto collect = kernel("migration_collect.spv", 4, sizeof(CollectParams));
                auto distribute = kernel("migration.spv", 4, sizeof(MigrationParams));

                for (auto& pass : passes)
                {
                    auto& genes = population.GetCurrentPopulation();
                    auto& values = population.GetCurrentFitness();
                    pass.collect = collect.bind(genes, values, pool, scores);
                    pass.distribute = distribute.bind(pool, scores, genes, values);
                    population.SwapBuffers();
                }
            }
        }

        void RecordGeneration(uint32_t t)
        {
            const auto& c = config;
            const auto& current = passes[t % 2];
            if (t == 0)
                cmd.dispatch(init, c.GeneCount(), InitParams{c.seed, c.lowerBound, c.upperBound});
            else
            {
                const auto& previous = passes[(t - 1) % 2];

                cmd.dispatch(previous.selection, c.populationSize, SelectionParams{c.seed, t, c.IslandSize(), c.elitism});
                cmd.barrier();

                cmd.dispatch(previous.crossover, c.GeneCount(), CrossoverParams{c.seed, t, c.dimensions});
                cmd.barrier();

                const float probability = c.mutationProbability.value_or(1.0f / float(c.dimensions));

                if (probability > 0)
                {
                    // Geometric cooling from 5% to 0.0005% of the search interval.
                    const float progress = float(t - 1) / float(std::max(1u, c.generations - 1));
                    const float sigma = c.adaptiveMutation
                        ? (c.upperBound - c.lowerBound) * 0.05f * std::pow(0.0001f, progress)
                        : 0.0f;
                    cmd.dispatch(previous.mutation, c.GeneCount(),
                                 MutationParams{c.seed, t, probability, c.lowerBound, c.upperBound, sigma,
                                                c.IslandSize() * c.dimensions, c.elitism ? c.dimensions : 0u});
                }
            }

            cmd.barrier();
            cmd.dispatch(current.fitness, c.populationSize * c.groupSize, c.dimensions);
            cmd.barrier();

            if (t && migrants && t % c.migrationInterval == 0)
            {
                const uint32_t threads = migrants * c.islandCount * c.groupSize;
                cmd.dispatch(*current.collect, threads,
                             CollectParams{c.seed, t, c.dimensions, c.IslandSize(), migrants});
                cmd.barrier();
                cmd.dispatch(*current.distribute, threads, MigrationParams{c.dimensions, c.IslandSize(), migrants});
                cmd.barrier();
            }

            cmd.dispatch(current.statistics, c.groupSize, t);
            cmd.barrier();
        }

        void Run()
        {
            constexpr uint32_t batchSize = 64;
            const uint32_t count = config.generations + 1;
            for (uint32_t first = 0; first < count; first += batchSize)
            {
                cmd.begin();

                const auto end = std::min(first + batchSize, count);
                for (uint32_t t = first; t < end; ++t)
                    RecordGeneration(t);

                cmd.end();
                cmd.submit().wait();
            }

            cmd.begin();
            auto stats = cmd.download(history);
            auto point = cmd.download(record);
            cmd.end();

            cmd.submit().wait();
            results.resize(count);

            stats.read(results);
            bestPoint.resize(config.dimensions + 1);

            point.read(bestPoint);
            bestPoint.erase(bestPoint.begin());
        }
    };

    GeneticAlgorithm::GeneticAlgorithm(vkc::Context& gpu, const CustomConfig& config)
    {
        Validate(config, gpu.caps());
        Population population(gpu, config);
        state_ = std::make_unique<State>(gpu, config, population);
    }

    GeneticAlgorithm::~GeneticAlgorithm() = default;

    void GeneticAlgorithm::Run()
    {
        state_->Run();
    }

    const std::vector<GenerationStats>& GeneticAlgorithm::GetStatistics() const
    {
        return state_->results;
    }

    const std::vector<float>& GeneticAlgorithm::GetBestPoint() const
    {
        return state_->bestPoint;
    }

}
