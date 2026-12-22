#pragma once

#include <vulkan/vulkan_core.h>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace vkc {

    enum class Memory
    {
        Device,
        Upload,
        Readback
    };

    struct Capabilities
    {
        std::string name;
        std::uint32_t queueFamily, maxStorageBytes, maxBindings, maxPushBytes;
        std::uint32_t maxLocalX, maxGroupsX;
    };

    struct KernelSpec
    {
        std::uint32_t localSize; // Specialization constant 0. Y and Z are 1.
        std::uint32_t bindings;  // SSBOs in set 0, starting at binding 0.
        std::uint32_t pushBytes = 0;
    };

    namespace detail {

        inline void check(VkResult result, const char* operation)
        {
            if (result != VK_SUCCESS)
                throw std::runtime_error(std::string(operation) + " failed, VkResult " + std::to_string(result));
        }

        inline void require(bool condition, const char* message)
        {
            if (!condition)
                throw std::logic_error(message);
        }

    } // namespace detail

} // namespace vkc
