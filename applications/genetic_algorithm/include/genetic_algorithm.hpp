#pragma once

#include "config.hpp"
#include <vkc/context.hpp>
#include <vector>

namespace ga {

    struct GenerationStats
    {
        float mean;
        float best;
    };

    class GeneticAlgorithm
    {
    public:
        GeneticAlgorithm(vkc::Context& gpu, const CustomConfig& config);
        ~GeneticAlgorithm();

        void Run();

        [[nodiscard]] const std::vector<GenerationStats>& GetStatistics() const;
        [[nodiscard]] const std::vector<float>& GetBestPoint() const;

    private:
        struct State;

        std::unique_ptr<State> state_;
    };

}
