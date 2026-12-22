#ifndef GA_RANDOM_GLSL
#define GA_RANDOM_GLSL

// PCG hash
uint PCGHash(uint key)
{
    uint state = key * 747796405u + 2891336453u;
    uint shift = (state >> 28u) + 4u;
    uint word = (state ^ (state >> shift)) * 277803737u;

    return word ^ (word >> 22u);
}

// Uniform random value in [0, 1)
float RandomFloat(uint key)
{
    const float scale = 1.0 / float(1u << 24u);

    uint bits = PCGHash(key) >> 8u;

    return float(bits) * scale;
}

// Uniform random value within the specified bounds
float RandomRange(uint key, float lowerBound, float upperBound)
{
    return mix(lowerBound, upperBound, RandomFloat(key));
}

#endif
