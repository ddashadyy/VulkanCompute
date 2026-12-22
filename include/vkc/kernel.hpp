#pragma once

#include "bindings.hpp"
#include <array>
#include <filesystem>

namespace vkc {
    namespace detail {

        struct Pipeline
        {
            std::shared_ptr<Device> dev;
            KernelSpec spec{};
            VkDescriptorSetLayout setLayout{};
            VkPipelineLayout layout{};
            VkPipeline pipeline{};

            Pipeline() = default;
            Pipeline(const Pipeline&) = delete;
            Pipeline& operator=(const Pipeline&) = delete;
            ~Pipeline();
        };

    } // namespace detail

    class Kernel
    {
    public:
        Kernel(Context& context, const std::filesystem::path& spirv, KernelSpec spec);
        Kernel(const Kernel&) = delete;
        Kernel(Kernel&&) noexcept = default;

        Kernel& operator=(const Kernel&) = delete;
        Kernel& operator=(Kernel&&) noexcept = default;

        // Arguments follow SSBO binding order. Reuse the returned set across dispatches.
        template <class... Buffers>
        [[nodiscard]] Bindings bind(const Buffers&... buffers) const
        {
            const std::array<const Buffer*, sizeof...(Buffers)> list{&buffers...};
            return Bindings(*this, list);
        }

    private:
        friend class Bindings;

        std::shared_ptr<detail::Pipeline> data_;
    };

} // namespace vkc
