#include "population.hpp"

ga::Population::Generation::Generation(vkc::Context& context, const CustomConfig& config)
    : genomes(context, config.PopulationBytes()), fitness(context, config.FitnessBytes())
{
}

ga::Population::Population(vkc::Context& context, const CustomConfig& config)
    : current_(context, config), next_(context, config)
{
}
