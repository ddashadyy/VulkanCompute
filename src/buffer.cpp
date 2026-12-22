#include <vkc/buffer.hpp>
#include <vk_mem_alloc.h>

#include <cstddef>
#include <cstring>
#include <memory>

namespace vkc {

    using detail::check;
    using detail::require;

    Buffer::Buffer(Context& ctx, std::size_t bytes) : Buffer(ctx.dev_, bytes, Memory::Device) {}

    Buffer::Buffer(const std::shared_ptr<detail::Device>& dev, std::size_t bytes, Memory memory)
        : data_(std::make_shared<detail::Allocation>())
    {
        require(bytes > 0, "Empty buffer");

        auto& a = *data_;
        a.dev = dev;
        a.bytes = bytes;
        a.memory = memory;

        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = bytes;

        VmaAllocationCreateInfo alloc{};
        if (memory == Memory::Device)
        {
            require(bytes <= dev->caps.maxStorageBytes, "SSBO exceeds maxStorageBufferRange");
            info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
                         VK_BUFFER_USAGE_TRANSFER_DST_BIT;
            alloc.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        }
        else
        {
            const bool upload = memory == Memory::Upload;
            info.usage = upload ? VK_BUFFER_USAGE_TRANSFER_SRC_BIT : VK_BUFFER_USAGE_TRANSFER_DST_BIT;
            alloc.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
            alloc.flags =
                VMA_ALLOCATION_CREATE_MAPPED_BIT | (upload ? VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT
                                                           : VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT);
        }

        VmaAllocationInfo result{};

        check(vmaCreateBuffer(a.dev->allocator, &info, &alloc, &a.buffer, &a.allocation, &result), "vmaCreateBuffer");

        a.mapped = result.pMappedData;
        require(memory == Memory::Device || a.mapped, "Host mapping failed");
    }

    detail::Allocation::~Allocation()
    {
        if (buffer)
            vmaDestroyBuffer(dev->allocator, buffer, allocation);
    }

    void Buffer::write(std::span<const std::byte> source)
    {
        auto& a = *data_;
        require(a.memory == Memory::Upload && !a.pending && source.size() == size(), "Invalid upload");

        std::memcpy(a.mapped, source.data(), size());
        check(vmaFlushAllocation(a.dev->allocator, a.allocation, 0, VK_WHOLE_SIZE), "vmaFlushAllocation");
    }

    void Buffer::read(std::span<std::byte> destination) const
    {
        auto& a = *data_;

        require(a.downloaded && !a.pending, "Read a downloaded buffer after wait()");
        require(destination.size() == size(), "Readback size mismatch");

        check(vmaInvalidateAllocation(a.dev->allocator, a.allocation, 0, VK_WHOLE_SIZE), "vmaInvalidateAllocation");
        std::memcpy(destination.data(), a.mapped, size());
    }

} // namespace vkc
