#include <vkc/commands.hpp>
#include <vkc/kernel.hpp>

#include <algorithm>

namespace vkc {

    using detail::check;
    using detail::require;

    struct CommandList::State
    {
        enum Phase
        {
            Empty,
            Recording,
            Executable,
            Pending
        };

        Phase phase = Empty;

        std::shared_ptr<detail::Device> dev;

        VkCommandBuffer cmd{};
        VkFence fence{};

        std::vector<std::shared_ptr<detail::Set>> sets;
        std::vector<std::shared_ptr<detail::Allocation>> buffers;

        void track(const std::shared_ptr<detail::Allocation>& buffer)
        {
            require(buffer && buffer->dev == dev, "Buffer from another context");
            if (std::find(buffers.begin(), buffers.end(), buffer) == buffers.end())
                buffers.push_back(buffer);
        }

        void dependency(VkPipelineStageFlags2 from, VkAccessFlags2 writes, VkPipelineStageFlags2 to,
                        VkAccessFlags2 accesses) const
        {
            VkMemoryBarrier2 memory{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
            memory.srcStageMask = from;
            memory.srcAccessMask = writes;
            memory.dstStageMask = to;
            memory.dstAccessMask = accesses;

            VkDependencyInfo info{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            info.memoryBarrierCount = 1;
            info.pMemoryBarriers = &memory;

            vkCmdPipelineBarrier2(cmd, &info);
        }

        VkResult finish()
        {
            if (phase != Pending)
                return VK_SUCCESS;
            auto result = vkWaitForFences(dev->handle, 1, &fence, VK_TRUE, UINT64_MAX);
            if (result == VK_SUCCESS)
            {
                for (auto& buffer : buffers)
                {
                    --buffer->pending;
                    if (buffer->memory == Memory::Readback)
                        buffer->downloaded = true;
                }
                phase = Executable;
            }
            return result;
        }

        ~State()
        {
            finish(); // A pending submission still owns its buffers and descriptor sets.
            if (cmd)
                vkFreeCommandBuffers(dev->handle, dev->pool, 1, &cmd);
            if (fence)
                vkDestroyFence(dev->handle, fence, nullptr);
        }
    };

    CommandList::CommandList(Context& context) : state_(std::make_unique<State>())
    {
        auto& s = *state_;
        s.dev = context.dev_;

        VkCommandBufferAllocateInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        info.commandPool = s.dev->pool;
        info.commandBufferCount = 1;
        info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;

        check(vkAllocateCommandBuffers(s.dev->handle, &info, &s.cmd), "vkAllocateCommandBuffers");

        VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};

        check(vkCreateFence(s.dev->handle, &fence, nullptr, &s.fence), "vkCreateFence");
    }

    CommandList::~CommandList() = default;
    CommandList::CommandList(CommandList&&) noexcept = default;
    CommandList& CommandList::operator=(CommandList&&) noexcept = default;

    void CommandList::begin()
    {
        auto& s = *state_;

        require(s.phase != State::Pending, "Wait before re-recording");
        check(vkResetCommandBuffer(s.cmd, 0), "vkResetCommandBuffer");

        s.phase = State::Empty;
        s.buffers.clear();
        s.sets.clear();

        VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};

        check(vkBeginCommandBuffer(s.cmd, &info), "vkBeginCommandBuffer");

        s.phase = State::Recording;
    }

    static constexpr auto compute = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    static constexpr auto copy = VK_PIPELINE_STAGE_2_COPY_BIT;
    static constexpr auto shaderWrite = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    static constexpr auto shaderAccess = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | shaderWrite;

    void CommandList::uploadBytes(Buffer& device, std::span<const std::byte> bytes)
    {
        auto& s = *state_;

        require(s.phase == State::Recording, "Call begin before upload");

        s.track(device.data_);

        require(device.data_->memory == Memory::Device && bytes.size() == device.size(), "Invalid upload");

        Buffer staging(s.dev, device.size(), Memory::Upload);
        staging.write(bytes);

        s.track(staging.data_);
        VkBufferCopy region{0, 0, device.size()};

        s.dependency(compute | copy, shaderWrite | VK_ACCESS_2_TRANSFER_WRITE_BIT, copy,
                     VK_ACCESS_2_TRANSFER_WRITE_BIT);
        vkCmdCopyBuffer(s.cmd, staging.data_->buffer, device.data_->buffer, 1, &region);
        s.dependency(copy, VK_ACCESS_2_TRANSFER_WRITE_BIT, compute, shaderAccess);
    }

    Buffer CommandList::download(const Buffer& device)
    {
        auto& s = *state_;

        require(s.phase == State::Recording, "Call begin before download");

        s.track(device.data_);
        require(device.data_->memory == Memory::Device, "Expected device buffer");

        Buffer staging(s.dev, device.size(), Memory::Readback);

        s.track(staging.data_);
        s.dependency(compute | copy, shaderWrite | VK_ACCESS_2_TRANSFER_WRITE_BIT, copy,
                     VK_ACCESS_2_TRANSFER_READ_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT);

        VkBufferCopy region{0, 0, device.size()};

        vkCmdCopyBuffer(s.cmd, device.data_->buffer, staging.data_->buffer, 1, &region);
        s.dependency(copy, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_HOST_BIT | compute,
                     VK_ACCESS_2_HOST_READ_BIT | shaderAccess);

        return staging;
    }

    void CommandList::dispatchBytes(const Bindings& bindings, uint32_t count, std::span<const std::byte> params)
    {
        auto& s = *state_;

        require(s.phase == State::Recording && bindings.data_, "Missing recording or bindings");

        const auto& set = *bindings.data_;
        const auto& kernel = *set.kernel;

        require(kernel.dev == s.dev && count, "Invalid dispatch");
        require(kernel.spec.pushBytes == params.size(), "Wrong push constant size");

        const auto groups = 1 + (count - 1) / kernel.spec.localSize;

        require(groups <= s.dev->caps.maxGroupsX, "Dispatch exceeds device limit");

        if (std::find(s.sets.begin(), s.sets.end(), bindings.data_) == s.sets.end())
        {
            for (auto& buffer : set.buffers)
                s.track(buffer);
            s.sets.push_back(bindings.data_);
        }

        vkCmdBindPipeline(s.cmd, VK_PIPELINE_BIND_POINT_COMPUTE, kernel.pipeline);
        vkCmdBindDescriptorSets(s.cmd, VK_PIPELINE_BIND_POINT_COMPUTE, kernel.layout, 0, 1, &set.handle, 0, nullptr);

        if (!params.empty())
            vkCmdPushConstants(s.cmd, kernel.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, kernel.spec.pushBytes,
                               params.data());

        vkCmdDispatch(s.cmd, groups, 1, 1);
    }

    void CommandList::barrier()
    {
        auto& s = *state_;
        require(s.phase == State::Recording, "Call begin before barrier");
        s.dependency(compute, shaderWrite, compute, shaderAccess);
    }

    void CommandList::end()
    {
        auto& s = *state_;
        require(s.phase == State::Recording, "Call begin before end");
        check(vkEndCommandBuffer(s.cmd), "vkEndCommandBuffer");
        s.phase = State::Executable;
    }

    CommandList& CommandList::submit()
    {
        auto& s = *state_;

        require(s.phase == State::Executable, "End recording or wait before submit");
        check(vkResetFences(s.dev->handle, 1, &s.fence), "vkResetFences");

        VkCommandBufferSubmitInfo command{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
        command.commandBuffer = s.cmd;

        VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
        submit.commandBufferInfoCount = 1;
        submit.pCommandBufferInfos = &command;

        check(vkQueueSubmit2(s.dev->queue, 1, &submit, s.fence), "vkQueueSubmit2");

        s.phase = State::Pending;
        for (auto& buffer : s.buffers)
            ++buffer->pending;

        return *this;
    }

    void CommandList::wait()
    {
        check(state_->finish(), "vkWaitForFences");
    }

} // namespace vkc
