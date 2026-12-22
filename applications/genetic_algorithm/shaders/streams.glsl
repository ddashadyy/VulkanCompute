#ifndef GA_STREAMS_GLSL
#define GA_STREAMS_GLSL

#include "random.glsl"

// Separate random draws for each generation and operator.
uint RandomKey(uint seed, uint generation, uint index, uint stream)
{
    uint epoch = PCGHash(PCGHash(seed) ^ generation);
    return index ^ PCGHash(epoch + stream);
}

#endif
