#include <vkc/context.hpp>
#include <vk_mem_alloc.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace vkc::detail {

    static VKAPI_ATTR VkBool32 VKAPI_CALL report(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                                 VkDebugUtilsMessageTypeFlagsEXT,
                                                 const VkDebugUtilsMessengerCallbackDataEXT* data, void* user)
    {
        if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
            ++static_cast<Device*>(user)->errors;
        std::fprintf(stderr, "%s\n", data->pMessage);

        return VK_FALSE;
    }

    void Device::init(bool validation)
    {
        createInstance(validation);
        select();
        createDevice();
        createAllocator();
        createCommandPool();
    }

    void Device::createInstance(bool validation)
    {
        uint32_t version = 0;
        check(vkEnumerateInstanceVersion(&version), "vkEnumerateInstanceVersion");
        require(version >= VK_API_VERSION_1_3, "Need Vulkan loader 1.3");

        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "VulkanCompute";
        app.apiVersion = VK_API_VERSION_1_3;

        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo = &app;

        const char* layer = "VK_LAYER_KHRONOS_validation";
        const char* extensions[] = {VK_EXT_DEBUG_UTILS_EXTENSION_NAME, VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME};

        VkDebugUtilsMessengerCreateInfoEXT debug{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        debug.messageSeverity =
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        debug.messageType =
            VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        debug.pfnUserCallback = report;
        debug.pUserData = this;

        VkValidationFeatureEnableEXT sync = VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT;
        VkValidationFeaturesEXT vf{VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT, &debug};
        vf.enabledValidationFeatureCount = 1;
        vf.pEnabledValidationFeatures = &sync;
        if (validation)
        {
            ci.enabledLayerCount = 1;
            ci.ppEnabledLayerNames = &layer;
            ci.enabledExtensionCount = 2;
            ci.ppEnabledExtensionNames = extensions;
            ci.pNext = &vf;
        }

        check(vkCreateInstance(&ci, nullptr, &instance), "vkCreateInstance");

        if (validation)
        {
            // Debug utils is an instance extension. Resolve both operations before creating the messenger.
            const auto createMessenger = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
                vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT"));
            destroyMessenger = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
                vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT"));
            require(createMessenger && destroyMessenger, "VK_EXT_debug_utils functions unavailable");
            check(createMessenger(instance, &debug, nullptr, &messenger), "vkCreateDebugUtilsMessengerEXT");
        }
    }

    void Device::select()
    {
        uint32_t count = 0;
        check(vkEnumeratePhysicalDevices(instance, &count, nullptr), "Enumerate GPUs");

        require(count > 0, "No Vulkan devices");

        std::vector<VkPhysicalDevice> devices(count);
        check(vkEnumeratePhysicalDevices(instance, &count, devices.data()), "Enumerate GPUs");

        int best = -1;
        for (auto gpu : devices)
        {
            VkPhysicalDeviceProperties props{};
            vkGetPhysicalDeviceProperties(gpu, &props);
            if (props.apiVersion < VK_API_VERSION_1_3)
                continue;

            VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
            VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &f13};
            vkGetPhysicalDeviceFeatures2(gpu, &features);
            if (!f13.synchronization2 || !f13.maintenance4)
                continue;

            uint32_t n = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, nullptr);
            std::vector<VkQueueFamilyProperties> families(n);
            vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, families.data());
            for (uint32_t i = 0; i < n; ++i)
            {
                const auto& q = families[i];
                if (!q.queueCount || !(q.queueFlags & VK_QUEUE_COMPUTE_BIT))
                    continue;
                int score = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 4 : 0;
                if (!(q.queueFlags & VK_QUEUE_GRAPHICS_BIT))
                    score += 2;
                if (score <= best)
                    continue;
                best = score;
                physical = gpu;
                const auto& l = props.limits;
                caps.name = props.deviceName;
                caps.queueFamily = i;
                caps.maxLocalX = std::min(l.maxComputeWorkGroupSize[0], l.maxComputeWorkGroupInvocations);
                caps.maxGroupsX = l.maxComputeWorkGroupCount[0];
                caps.maxStorageBytes = l.maxStorageBufferRange;
                caps.maxBindings = std::min(
                    {l.maxDescriptorSetStorageBuffers, l.maxPerStageDescriptorStorageBuffers, l.maxPerStageResources});
                caps.maxPushBytes = l.maxPushConstantsSize;
            }
        }
        require(physical != VK_NULL_HANDLE, "Need Vulkan 1.3, synchronization2, maintenance4 and COMPUTE");
    }

    void Device::createDevice()
    {
        const float priority = 1.f;
        VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        queueInfo.queueFamilyIndex = caps.queueFamily;
        queueInfo.queueCount = 1;
        queueInfo.pQueuePriorities = &priority;
        VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        f13.synchronization2 = f13.maintenance4 = VK_TRUE;
        VkDeviceCreateInfo deviceInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13};
        deviceInfo.queueCreateInfoCount = 1;
        deviceInfo.pQueueCreateInfos = &queueInfo;
        check(vkCreateDevice(physical, &deviceInfo, nullptr, &handle), "vkCreateDevice");
        vkGetDeviceQueue(handle, caps.queueFamily, 0, &queue);
    }

    void Device::createAllocator()
    {
        VmaAllocatorCreateInfo info{};
        info.instance = instance;
        info.physicalDevice = physical;
        info.device = handle;
        info.vulkanApiVersion = VK_API_VERSION_1_3;
        check(vmaCreateAllocator(&info, &allocator), "vmaCreateAllocator");
    }

    void Device::createCommandPool()
    {
        VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolInfo.queueFamilyIndex = caps.queueFamily;
        check(vkCreateCommandPool(handle, &poolInfo, nullptr, &pool), "vkCreateCommandPool");
    }

    Device::~Device()
    {
        if (pool)
            vkDestroyCommandPool(handle, pool, nullptr);
        if (allocator)
            vmaDestroyAllocator(allocator);
        if (handle)
            vkDestroyDevice(handle, nullptr);
        if (messenger)
            destroyMessenger(instance, messenger, nullptr);
        if (instance)
            vkDestroyInstance(instance, nullptr);
    }

} // namespace vkc::detail

namespace vkc {

    Context::Context(bool validate) : dev_(std::make_shared<detail::Device>())
    {
        dev_->init(validate);
    }

} // namespace vkc
