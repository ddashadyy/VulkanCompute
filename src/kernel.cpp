#include <vkc/kernel.hpp>
#include <fstream>
#include <cstdint>
#include <memory>
#include <vector>

namespace vkc {

    using detail::check;
    using detail::require;

    Kernel::Kernel(Context& ctx, const std::filesystem::path& path, KernelSpec spec)
        : data_(std::make_shared<detail::Pipeline>())
    {
        auto& k = *data_;
        k.dev = ctx.dev_;
        k.spec = spec;

        auto& d = *k.dev;
        require(spec.localSize && spec.localSize <= d.caps.maxLocalX, "Invalid local size");
        std::ifstream file(path, std::ios::binary | std::ios::ate);

        const auto bytes = static_cast<std::streamoff>(file.tellg());
        if (bytes <= 0 || bytes % 4)
            throw std::runtime_error("Invalid shader file " + path.string());

        std::vector<uint32_t> spirv(static_cast<size_t>(bytes) / 4);
        file.seekg(0);
        if (!file.read(reinterpret_cast<char*>(spirv.data()), bytes))
            throw std::runtime_error("Cannot read shader " + path.string());

        require(!spirv.empty() && spirv.front() == 0x07230203, "Expected SPIR-V");
        require(spec.bindings && spec.bindings <= d.caps.maxBindings, "Invalid SSBO count");
        require(spec.pushBytes % 4 == 0 && spec.pushBytes <= d.caps.maxPushBytes, "Invalid push range");

        std::vector<VkDescriptorSetLayoutBinding> bindings(spec.bindings);
        for (uint32_t i = 0; i < spec.bindings; ++i)
            bindings[i] = {i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};

        VkDescriptorSetLayoutCreateInfo setInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        setInfo.bindingCount = spec.bindings;
        setInfo.pBindings = bindings.data();

        check(vkCreateDescriptorSetLayout(d.handle, &setInfo, nullptr, &k.setLayout), "vkCreateDescriptorSetLayout");

        VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layout.setLayoutCount = 1;
        layout.pSetLayouts = &k.setLayout;

        VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, spec.pushBytes};
        if (spec.pushBytes)
        {
            layout.pushConstantRangeCount = 1;
            layout.pPushConstantRanges = &range;
        }

        check(vkCreatePipelineLayout(d.handle, &layout, nullptr, &k.layout), "vkCreatePipelineLayout");

        VkShaderModuleCreateInfo module{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        module.codeSize = spirv.size() * sizeof(uint32_t);
        module.pCode = spirv.data();

        VkShaderModule shader{};

        check(vkCreateShaderModule(d.handle, &module, nullptr, &shader), "vkCreateShaderModule");

        VkSpecializationMapEntry entry{0, 0, sizeof(spec.localSize)};
        VkSpecializationInfo constants{1, &entry, sizeof(spec.localSize), &spec.localSize};

        VkComputePipelineCreateInfo info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        info.layout = k.layout;
        info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        info.stage.module = shader;
        info.stage.pName = "main";
        info.stage.pSpecializationInfo = &constants;

        auto result = vkCreateComputePipelines(d.handle, VK_NULL_HANDLE, 1, &info, nullptr, &k.pipeline);

        vkDestroyShaderModule(d.handle, shader, nullptr);
        check(result, "vkCreateComputePipelines");
    }

    detail::Pipeline::~Pipeline()
    {
        if (pipeline)
            vkDestroyPipeline(dev->handle, pipeline, nullptr);
        if (layout)
            vkDestroyPipelineLayout(dev->handle, layout, nullptr);
        if (setLayout)
            vkDestroyDescriptorSetLayout(dev->handle, setLayout, nullptr);
    }

} // namespace vkc
