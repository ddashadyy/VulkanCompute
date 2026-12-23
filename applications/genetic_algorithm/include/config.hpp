#pragma once

#include <cstdint>
#include <optional>

namespace ga {

    namespace cfg {

        inline constexpr float DEFAULT_LOWER_BOUND = -100.0f;
        inline constexpr float DEFAULT_UPPER_BOUND = 100.0f;

        inline constexpr uint32_t DEFAULT_DIMENSIONS = 1'000;
        inline constexpr uint32_t DEFAULT_POPULATION_SIZE = 4'096;
        inline constexpr uint32_t DEFAULT_MAX_GENERATIONS = 10'000;
        inline constexpr uint32_t DEFAULT_MIGRATION_INTERVAL = 100;
        inline constexpr uint32_t DEFAULT_FRACTION = 4;
        inline constexpr uint32_t DEFAULT_ISLAND_COUNT = 16;

        inline constexpr uint32_t DEFAULT_SEED = 42;

    }

    struct CustomConfig
    {
        // task parameters
        uint32_t dimensions = cfg::DEFAULT_DIMENSIONS;
        float lowerBound = cfg::DEFAULT_LOWER_BOUND;
        float upperBound = cfg::DEFAULT_UPPER_BOUND;

        // simulation parameters
        uint32_t populationSize = cfg::DEFAULT_POPULATION_SIZE;
        uint32_t islandCount = cfg::DEFAULT_ISLAND_COUNT;
        uint32_t generations = cfg::DEFAULT_MAX_GENERATIONS;

        // migration parameters
        uint32_t migrationInterval = cfg::DEFAULT_MIGRATION_INTERVAL;
        uint32_t fraction = cfg::DEFAULT_FRACTION;

        // random parameters
        uint32_t seed = cfg::DEFAULT_SEED;
        std::optional<float> mutationProbability; // defaults to 1 / dimensions
        uint32_t groupSize = 256;
        bool elitism = true;
        bool adaptiveMutation = true;

        [[nodiscard]] constexpr uint32_t IslandSize() const noexcept { return populationSize / islandCount; }
        [[nodiscard]] constexpr uint32_t GeneCount() const noexcept { return populationSize * dimensions; }
        [[nodiscard]] constexpr uint32_t PopulationBytes() const noexcept { return GeneCount() * sizeof(float); }
        [[nodiscard]] constexpr uint32_t FitnessBytes() const noexcept { return populationSize * sizeof(float); }
    };

}
