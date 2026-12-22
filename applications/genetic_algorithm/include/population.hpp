#pragma once

#include <vkc/vkc.hpp>
#include <config.hpp>
#include <utility>

namespace ga {

    class Population
    {
    public:
        Population(vkc::Context& context, const CustomConfig& config);

        [[nodiscard]] vkc::Buffer& GetCurrentPopulation() noexcept { return current_.genomes; }
        [[nodiscard]] const vkc::Buffer& GetCurrentPopulation() const noexcept { return current_.genomes; }

        [[nodiscard]] vkc::Buffer& GetNextPopulation() noexcept { return next_.genomes; }
        [[nodiscard]] const vkc::Buffer& GetNextPopulation() const noexcept { return next_.genomes; }

        [[nodiscard]] vkc::Buffer& GetCurrentFitness() noexcept { return current_.fitness; }
        [[nodiscard]] const vkc::Buffer& GetCurrentFitness() const noexcept { return current_.fitness; }

        [[nodiscard]] vkc::Buffer& GetNextFitness() noexcept { return next_.fitness; }
        [[nodiscard]] const vkc::Buffer& GetNextFitness() const noexcept { return next_.fitness; }

        void SwapBuffers() noexcept { std::swap(current_, next_); }

    private:
        struct Generation
        {
            Generation(vkc::Context& context, const CustomConfig& config);

            vkc::Buffer genomes;
            vkc::Buffer fitness;
        };

        Generation current_;
        Generation next_;
    };

}
