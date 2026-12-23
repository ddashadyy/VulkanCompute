#include "genetic_algorithm.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

static int run(int argc, char** argv)
try
{
    ga::CustomConfig config{};
    bool validate = false;
    std::string csv;
    for (int i = 1; i < argc; ++i)
    {
        const std::string_view option = argv[i];
        auto argument = [&]() {
            if (++i == argc)
                throw std::invalid_argument("Missing value for " + std::string(option));
            return argv[i];
        };

        auto parse = [&](auto& value) {
            const std::string_view text = argument();
            const auto end = text.data() + text.size();
            auto result = std::from_chars(text.data(), end, value);
            if (result.ec != std::errc{} || result.ptr != end)
                throw std::invalid_argument("Invalid value for " + std::string(option));
        };

        if (option == "--validate")
            validate = true;
        else if (option == "--no-elitism")
            config.elitism = false;
        else if (option == "--reset-mutation")
            config.adaptiveMutation = false;
        else if (option == "--generations")
            parse(config.generations);
        else if (option == "--population")
            parse(config.populationSize);
        else if (option == "--dimensions")
            parse(config.dimensions);
        else if (option == "--seed")
            parse(config.seed);
        else if (option == "--group")
            parse(config.groupSize);
        else if (option == "--islands")
            parse(config.islandCount);
        else if (option == "--interval")
            parse(config.migrationInterval);
        else if (option == "--fraction")
            parse(config.fraction);
        else if (option == "--mutation")
            parse(config.mutationProbability.emplace());
        else if (option == "--csv")
            csv = argument();
        else if (option == "--help")
        {
            std::cout << "genetic_algorithm [--validate] [--generations N] [--seed N] [--group N] [--islands N]\n"
                         "  [--population N] [--dimensions N] [--interval N (0 disables migration)]\n"
                         "  [--fraction N] [--mutation 0..1] [--no-elitism] [--reset-mutation] [--csv path]\n";
            return 0;
        }
        else
            throw std::invalid_argument("Unknown option " + std::string(option));
    }

    vkc::Context gpu(validate);
    ga::GeneticAlgorithm algorithm(gpu, config);
    std::cout << "GPU: " << gpu.caps().name << " | generations: " << config.generations
              << " | group: " << config.groupSize << " | islands: " << config.islandCount << " | seed: " << config.seed
              << std::endl;

    const auto start = std::chrono::steady_clock::now();
    algorithm.Run();
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

    const auto& stats = algorithm.GetStatistics();
    const auto best = std::min_element(stats.begin(), stats.end(), [](auto a, auto b) { return a.best < b.best; });
    for (auto sample : stats)
        if (!std::isfinite(sample.mean) || !std::isfinite(sample.best) || sample.best < 0 ||
            sample.best > sample.mean * 1.00001f)
            throw std::runtime_error("Invalid generation statistics");

    const auto& point = algorithm.GetBestPoint();
    double reference = 0;
    for (size_t j = 0; j < point.size(); ++j)
    {
        const double x = point[j];
        if (!(x >= config.lowerBound && x <= config.upperBound))
            throw std::runtime_error("Best point outside configured bounds");
        reference += double(j + 1) * x * x;
    }
    if (std::abs(reference - best->best) > 1e-5 * std::max(1.0, reference))
        throw std::runtime_error("Best point does not match fitness history");

    std::cout << std::setprecision(9) << "Initial mean / best: " << stats.front().mean << " / " << stats.front().best
              << "\nFinal mean / best: " << stats.back().mean << " / " << stats.back().best << "\nBest: " << best->best
              << " at generation " << (best - stats.begin()) << "\nRun time: " << seconds << " s\n";

    if (!csv.empty())
    {
        std::ofstream out;
        out.exceptions(std::ios::badbit | std::ios::failbit);
        out.open(csv);
        out << std::setprecision(9) << "generation,mean,best\n";
        for (size_t t = 0; t < stats.size(); ++t)
            out << t << ',' << stats[t].mean << ',' << stats[t].best << '\n';
        out.close();
        std::cout << "History: " << csv << '\n';
    }
    return gpu.validationErrors() ? 1 : 0;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}

int main(int argc, char** argv)
{
    const int code = run(argc, argv);

#ifdef _WIN32
    DWORD processes[2];
    if (GetConsoleProcessList(processes, 2) == 1)
    {
        std::cout << "\nНажмите Enter для выхода..." << std::flush;
        std::cin.get();
    }
#endif

    return code;
}
