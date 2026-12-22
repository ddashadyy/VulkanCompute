#pragma once

#include "buffer.hpp"
#include <vector>

namespace vkc {

    namespace detail {

        struct Pipeline;

        // The descriptor pool, pipeline and referenced allocations share the set's lifetime.
        struct Set
        {
            std::shared_ptr<Pipeline> kernel;
            std::vector<std::shared_ptr<Allocation>> buffers;

            VkDescriptorPool pool{};
            VkDescriptorSet handle{};

            Set() = default;
            Set(const Set&) = delete;

            Set& operator=(const Set&) = delete;

            ~Set();
        };

    } // namespace detail

    class Kernel;

    class Bindings
    {
    public:
        Bindings(const Bindings&) = delete;
        Bindings(Bindings&&) noexcept = default;

        Bindings& operator=(const Bindings&) = delete;
        Bindings& operator=(Bindings&&) noexcept = default;

    private:
        friend class Kernel;
        friend class CommandList;

        Bindings(const Kernel& kernel, std::span<const Buffer* const> buffers);

        std::shared_ptr<detail::Set> data_;
    };

} // namespace vkc
