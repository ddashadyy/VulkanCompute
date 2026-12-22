#include <vkc/bindings.hpp>
#include <vkc/buffer.hpp>
#include <vkc/kernel.hpp>

#include <cstdint>
#include <memory>
#include <vector>

namespace vkc {

    using detail::check;
    using detail::require;

    Bindings::Bindings(const Kernel& kernel, std::span<const Buffer* const> buffers)
        : data_(std::make_shared<detail::Set>())
    {
        auto& set = *data_;
        set.kernel = kernel.data_;

        auto& d = *set.kernel->dev;
        const auto count = set.kernel->spec.bindings;

        require(buffers.size() == count, "Wrong binding count");

        std::vector<VkDescriptorBufferInfo> infos;
        for (auto* buffer : buffers)
        {
            require(buffer && buffer->data_ && buffer->data_->dev == set.kernel->dev &&
                        buffer->data_->memory == Memory::Device,
                    "Expected SSBO from same context");

            set.buffers.push_back(buffer->data_);
            infos.push_back({buffer->data_->buffer, 0, buffer->size()});
        }

        VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, count};
        VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pool.maxSets = 1;
        pool.poolSizeCount = 1;
        pool.pPoolSizes = &size;

        check(vkCreateDescriptorPool(d.handle, &pool, nullptr, &set.pool), "vkCreateDescriptorPool");

        VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        alloc.descriptorPool = set.pool;
        alloc.descriptorSetCount = 1;
        alloc.pSetLayouts = &set.kernel->setLayout;

        check(vkAllocateDescriptorSets(d.handle, &alloc, &set.handle), "vkAllocateDescriptorSets");

        std::vector<VkWriteDescriptorSet> writes(count);
        for (uint32_t i = 0; i < count; ++i)
        {
            auto& w = writes[i];
            w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet = set.handle;
            w.dstBinding = i;
            w.descriptorCount = 1;
            w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            w.pBufferInfo = &infos[i];
        }

        vkUpdateDescriptorSets(d.handle, count, writes.data(), 0, nullptr);
    }

    detail::Set::~Set()
    {
        if (pool)
            vkDestroyDescriptorPool(kernel->dev->handle, pool, nullptr);
    }

} // namespace vkc
