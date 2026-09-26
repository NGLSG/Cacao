#include <vulkan/vulkan.h>
#include <cstdio>
#include <vector>
#include <cstring>

int main() {
    uint32_t loaderVersion = VK_API_VERSION_1_0;
    auto enumerateVersion = reinterpret_cast<PFN_vkEnumerateInstanceVersion>(
        vkGetInstanceProcAddr(nullptr, "vkEnumerateInstanceVersion"));
    if (enumerateVersion) enumerateVersion(&loaderVersion);
    printf("loader=%u.%u.%u\n", VK_VERSION_MAJOR(loaderVersion),
           VK_VERSION_MINOR(loaderVersion), VK_VERSION_PATCH(loaderVersion));
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo create{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    create.pApplicationInfo = &app;
    VkInstance instance = VK_NULL_HANDLE;
    auto result = vkCreateInstance(&create, nullptr, &instance);
    printf("createInstance=%d\n", result);
    if (result != VK_SUCCESS) return 1;
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(instance, &count, nullptr);
    std::vector<VkPhysicalDevice> devices(count);
    vkEnumeratePhysicalDevices(instance, &count, devices.data());
    printf("devices=%u\n", count);
    for (auto device : devices) {
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(device, &props);
        printf("device=%s api=%u.%u.%u\n", props.deviceName,
               VK_VERSION_MAJOR(props.apiVersion), VK_VERSION_MINOR(props.apiVersion),
               VK_VERSION_PATCH(props.apiVersion));
        uint32_t extensionCount = 0;
        vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, nullptr);
        std::vector<VkExtensionProperties> extensions(extensionCount);
        vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, extensions.data());
        bool hasAccelerationStructure = false;
        bool hasRayTracingPipeline = false;
        bool hasRayQuery = false;
        for (const auto& ext : extensions)
        {
            hasAccelerationStructure |= std::strcmp(ext.extensionName,
                VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) == 0;
            hasRayTracingPipeline |= std::strcmp(ext.extensionName,
                VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME) == 0;
            hasRayQuery |= std::strcmp(ext.extensionName,
                VK_KHR_RAY_QUERY_EXTENSION_NAME) == 0;
            if (std::strstr(ext.extensionName, "dynamic_rendering") ||
                std::strstr(ext.extensionName, "maintenance4") ||
                std::strstr(ext.extensionName, "swapchain") ||
                std::strstr(ext.extensionName, "ray_tracing") ||
                std::strstr(ext.extensionName, "ray_query") ||
                std::strstr(ext.extensionName, "acceleration_structure") ||
                std::strstr(ext.extensionName, "buffer_device_address") ||
                std::strstr(ext.extensionName, "deferred_host_operations"))
                printf("extension=%s\n", ext.extensionName);
        }
        printf("rayTracingPipelineExtension=%u accelerationStructureExtension=%u rayQueryExtension=%u\n",
            hasRayTracingPipeline, hasAccelerationStructure, hasRayQuery);
        if (hasAccelerationStructure && (hasRayTracingPipeline || hasRayQuery)) {
            VkPhysicalDeviceRayTracingPipelineFeaturesKHR pipelineFeatures{
                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR};
            VkPhysicalDeviceRayQueryFeaturesKHR queryFeatures{
                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
            VkPhysicalDeviceAccelerationStructureFeaturesKHR accelerationFeatures{
                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};
            VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
            features.pNext = &accelerationFeatures;
            if (hasRayTracingPipeline) {
                accelerationFeatures.pNext = &pipelineFeatures;
                if (hasRayQuery) pipelineFeatures.pNext = &queryFeatures;
            } else if (hasRayQuery) {
                accelerationFeatures.pNext = &queryFeatures;
            }
            auto getFeatures2 = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures2>(
                vkGetInstanceProcAddr(instance, "vkGetPhysicalDeviceFeatures2"));
            if (getFeatures2) {
                getFeatures2(device, &features);
                printf("rayTracingPipeline=%s accelerationStructure=%u rayQuery=%s\n",
                    hasRayTracingPipeline ?
                        (pipelineFeatures.rayTracingPipeline ? "supported" : "unsupported") : "unavailable",
                    accelerationFeatures.accelerationStructure,
                    hasRayQuery ? (queryFeatures.rayQuery ? "supported" : "unsupported") : "unavailable");
            }
        }
    }
    vkDestroyInstance(instance, nullptr);
}
