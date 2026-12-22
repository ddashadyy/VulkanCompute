#pragma once

#include "types.hpp"
#include <atomic>
#include <memory>

struct VmaAllocator_T;

namespace vkc {

    namespace detail {

        struct Device
        {
            VkInstance instance{};
            VkDebugUtilsMessengerEXT messenger{};
            PFN_vkDestroyDebugUtilsMessengerEXT destroyMessenger{};
            VkPhysicalDevice physical{};
            VkDevice handle{};
            VkQueue queue{};
            VmaAllocator_T* allocator{};
            VkCommandPool pool{};
            Capabilities caps{};
            std::atomic_uint32_t errors{};

            Device() = default;
            Device(const Device&) = delete;

            Device& operator=(const Device&) = delete;

            ~Device();

            // Called after construction so the destructor can unwind partial initialization.
            void init(bool validation);

        private:
            void createInstance(bool validation);
            void select();
            void createDevice();
            void createAllocator();
            void createCommandPool();
        };

    } // namespace detail

    // One compute queue. Serialize host calls that use this context.
    class Context
    {
    public:
        explicit Context(bool validate = false);
        Context(const Context&) = delete;
        Context(Context&&) noexcept = default;

        Context& operator=(const Context&) = delete;
        Context& operator=(Context&&) noexcept = default;

        [[nodiscard]] const Capabilities& caps() const { return dev_->caps; }
        [[nodiscard]] std::uint32_t validationErrors() const { return dev_->errors.load(); }

    private:
        friend class Buffer;
        friend class Kernel;
        friend class CommandList;

        std::shared_ptr<detail::Device> dev_;
    };

} // namespace vkc
