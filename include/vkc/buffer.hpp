#pragma once

#include "context.hpp"
#include <cstddef>
#include <span>
#include <type_traits>

struct VmaAllocation_T;

namespace vkc {

    namespace detail {

        struct Allocation
        {
            std::shared_ptr<Device> dev;
            VkBuffer buffer{};
            VmaAllocation_T* allocation{};
            std::size_t bytes{};
            Memory memory{};
            void* mapped{};
            std::uint32_t pending{}; // Number of submissions still using this buffer.
            bool downloaded{};

            Allocation() = default;
            Allocation(const Allocation&) = delete;

            Allocation& operator=(const Allocation&) = delete;

            ~Allocation();
        };

    } // namespace detail

    class Buffer
    {
    public:
        Buffer(Context& context, std::size_t bytes);
        Buffer(const Buffer&) = delete;
        Buffer(Buffer&&) noexcept = default;

        Buffer& operator=(const Buffer&) = delete;
        Buffer& operator=(Buffer&&) noexcept = default;

        [[nodiscard]] std::size_t size() const { return data_->bytes; }

        // Read the entire buffer returned by CommandList::download after wait().
        void read(std::span<std::byte> destination) const;

        template <class Range>
        void read(Range& destination) const
        {
            auto elements = std::span(destination);
            static_assert(std::is_trivially_copyable_v<typename decltype(elements)::value_type>);
            read(std::span<std::byte>(std::as_writable_bytes(elements)));
        }

    private:
        friend class Bindings;
        friend class CommandList;

        void write(std::span<const std::byte> source);

        Buffer(const std::shared_ptr<detail::Device>& dev, std::size_t bytes, Memory memory);

        std::shared_ptr<detail::Allocation> data_;
    };

} // namespace vkc
