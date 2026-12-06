#include "platform/vulkan/context.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>

namespace gt3vk {
void check(VkResult result,const char *operation)
{
    if(result!=VK_SUCCESS)throw std::runtime_error(std::string(operation)+": Vulkan result "+std::to_string(result));
}

namespace {
struct ImageAccess {
    VkPipelineStageFlags2 stages;
    VkAccessFlags2 access;
};

ImageAccess image_access(VkImageLayout layout, VkPipelineStageFlags2 samplingStages)
{
    switch(layout) {
    case VK_IMAGE_LAYOUT_UNDEFINED:
        return {VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE};
    case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
        return {VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT};
    case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
        return {VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT};
    case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
        return {VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT};
    case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
        return {VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT};
    case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
        return {samplingStages, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT};
    case VK_IMAGE_LAYOUT_RENDERING_LOCAL_READ:
        // A colour attachment that fragment shaders of the same pass also read.
        return {VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT |
                VK_ACCESS_2_INPUT_ATTACHMENT_READ_BIT};
    default:
        // GENERAL includes images handed to the external FSR provider.
        return {VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT};
    }
}

// Mesa 26.3.1: with RADV's hierarchical Z on RDNA 4, 16-pixel blocks of the picture change
// between runs of the same frame. RADV reads RADV_DEBUG each time an instance is created.
bool disable_radv_hiz(VkInstance instance)
{
    const char *choice=std::getenv("GT3PC_RADV_HIZ");
    if(choice && strcmp(choice,"native")==0)return false;
    const char *current=std::getenv("RADV_DEBUG");
    std::string options=current ? current : "";
    for(size_t at=0;at<options.size();){
        const auto end=std::min(options.find(',',at),options.size());
        if(options.compare(at,end-at,"nohiz")==0)return false;
        at=end+1;
    }
    uint32_t count=0;
    check(vkEnumeratePhysicalDevices(instance,&count,nullptr),"enumerate physical devices");
    std::vector<VkPhysicalDevice> devices(count);
    check(vkEnumeratePhysicalDevices(instance,&count,devices.data()),"enumerate physical devices");
    devices.resize(count);
    const bool affected=std::any_of(devices.begin(),devices.end(),[](VkPhysicalDevice device){
        VkPhysicalDeviceProperties base;vkGetPhysicalDeviceProperties(device,&base);
        if(base.apiVersion<VK_API_VERSION_1_4)return false;
        VkPhysicalDeviceDriverProperties driver{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
        VkPhysicalDeviceProperties2 properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};properties.pNext=&driver;
        vkGetPhysicalDeviceProperties2(device,&properties);
        return driver.driverID==VK_DRIVER_ID_MESA_RADV && strstr(base.deviceName,"RADV GFX12");
    });
    if(!affected)return false;
    if(!options.empty())options+=',';
    options+="nohiz";
    return setenv("RADV_DEBUG",options.c_str(),1)==0;
}
}

void image_barrier(VkCommandBuffer commands,Image &image,VkImageLayout layout)
{
    VkImageMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    const auto source=image_access(image.layout,image.samplingStages);
    const auto destination=image_access(layout,image.samplingStages);
    barrier.srcStageMask=source.stages;barrier.srcAccessMask=source.access;
    barrier.dstStageMask=destination.stages;barrier.dstAccessMask=destination.access;
    barrier.oldLayout=image.layout;barrier.newLayout=layout;
    barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    barrier.image=image.image;barrier.subresourceRange={image.aspect,0,1,0,1};
    VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dependency.imageMemoryBarrierCount=1;dependency.pImageMemoryBarriers=&barrier;
    vkCmdPipelineBarrier2(commands,&dependency);image.layout=layout;
}

VKAPI_ATTR VkBool32 VKAPI_CALL Context::debug_message(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    VkDebugUtilsMessageTypeFlagsEXT,const VkDebugUtilsMessengerCallbackDataEXT *data,void *user)
{
    auto &context=*static_cast<Context *>(user);
    if(severity&VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)++context.validationErrors_;
    else if(severity&VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT)++context.validationWarnings_;
    fprintf(stderr,"Vulkan validation: %s\n",data->pMessage);
    return VK_FALSE;
}

Context::~Context(){shutdown();}
void Context::init(SDL_Window *window,bool validation,bool vsync)
{
    int w,h;
    if(!SDL_GetWindowSizeInPixels(window,&w,&h) || w<=0 || h<=0)
        throw std::runtime_error("Could not determine Vulkan drawable size");
    drawableSize_={static_cast<uint32_t>(w),static_cast<uint32_t>(h)};
    vsync_=vsync;
    uint32_t count=0;
    auto required=SDL_Vulkan_GetInstanceExtensions(&count);
    if(!required)throw std::runtime_error(SDL_GetError());
    std::vector<const char *> extensions(required,required+count),layers;
    VkValidationFeatureEnableEXT synchronizationValidation=VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT;
    VkValidationFeaturesEXT validationFeatures{VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT};
    validationFeatures.enabledValidationFeatureCount=1;validationFeatures.pEnabledValidationFeatures=&synchronizationValidation;
    VkDebugUtilsMessengerCreateInfoEXT debugInfo{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
    debugInfo.messageSeverity=VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT|VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    debugInfo.messageType=VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT|VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT|VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    debugInfo.pfnUserCallback=debug_message;debugInfo.pUserData=this;
    if(validation){
        check(vkEnumerateInstanceLayerProperties(&count,nullptr),"enumerate instance layers");
        std::vector<VkLayerProperties> available(count);
        check(vkEnumerateInstanceLayerProperties(&count,available.data()),"enumerate instance layers");
        if(std::none_of(available.begin(),available.end(),[](auto &layer){return strcmp(layer.layerName,"VK_LAYER_KHRONOS_validation")==0;}))
            throw std::runtime_error("The Vulkan validation layer for this executable's architecture is not installed");
        layers.push_back("VK_LAYER_KHRONOS_validation");extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        extensions.push_back(VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
        debugInfo.pNext=&validationFeatures;
    }
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName="Open Tourist 3";app.applicationVersion=1;app.pEngineName="Open Tourist 3 Vulkan";app.apiVersion=VK_API_VERSION_1_4;
    VkInstanceCreateInfo instanceInfo{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    instanceInfo.pApplicationInfo=&app;instanceInfo.enabledExtensionCount=(uint32_t)extensions.size();instanceInfo.ppEnabledExtensionNames=extensions.data();
    instanceInfo.enabledLayerCount=(uint32_t)layers.size();instanceInfo.ppEnabledLayerNames=layers.data();
    if(validation)instanceInfo.pNext=&debugInfo;
    check(vkCreateInstance(&instanceInfo,nullptr,&instance_),"create Vulkan 1.4 instance");
    if((hizDisabled_=disable_radv_hiz(instance_))){
        vkDestroyInstance(instance_,nullptr);instance_=VK_NULL_HANDLE;
        check(vkCreateInstance(&instanceInfo,nullptr,&instance_),"create Vulkan 1.4 instance");
    }
    // The validation settings are part of instance creation, not messenger creation.
    debugInfo.pNext=nullptr;
    if(validation){
        auto create=(PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance_,"vkCreateDebugUtilsMessengerEXT");
        if(!create)throw std::runtime_error("Vulkan debug utilities are unavailable");
        check(create(instance_,&debugInfo,nullptr,&debug_),"create validation messenger");
    }
    if(!SDL_Vulkan_CreateSurface(window,instance_,nullptr,&surface_))throw std::runtime_error(SDL_GetError());
    check(vkEnumeratePhysicalDevices(instance_,&count,nullptr),"enumerate physical devices");
    std::vector<VkPhysicalDevice> devices(count);
    check(vkEnumeratePhysicalDevices(instance_,&count,devices.data()),"enumerate physical devices");
    for(auto candidate:devices){
        VkPhysicalDeviceProperties props;vkGetPhysicalDeviceProperties(candidate,&props);
        if(props.apiVersion<VK_API_VERSION_1_4)continue;
        uint32_t families=0;vkGetPhysicalDeviceQueueFamilyProperties(candidate,&families,nullptr);
        std::vector<VkQueueFamilyProperties> queues(families);vkGetPhysicalDeviceQueueFamilyProperties(candidate,&families,queues.data());
        for(uint32_t i=0;i<families;i++){
            VkBool32 present=VK_FALSE;check(vkGetPhysicalDeviceSurfaceSupportKHR(candidate,i,surface_,&present),"query surface presentation support");
            if((queues[i].queueFlags&VK_QUEUE_GRAPHICS_BIT) && present){physical_=candidate;properties_=props;queueFamily_=i;queueFlags_=queues[i].queueFlags;break;}
        }
        if(physical_)break;
    }
    if(!physical_)throw std::runtime_error("A Vulkan 1.4 GPU with graphics and direct-display presentation is required");
    VkPhysicalDeviceVulkan14Features features14{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_4_FEATURES};
    VkPhysicalDeviceVulkan13Features features13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};features13.pNext=&features14;
    VkPhysicalDeviceVulkan12Features features12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};features12.pNext=&features13;
    VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};features.pNext=&features12;
    vkGetPhysicalDeviceFeatures2(physical_,&features);
    if(!features13.dynamicRendering || !features13.synchronization2 || !features12.timelineSemaphore || !features13.shaderDemoteToHelperInvocation)
        throw std::runtime_error("Vulkan dynamic rendering, synchronization2, timeline semaphores and shader demote are required");
    // Enable only the queried features used by this backend.
    localRead_=features14.dynamicRenderingLocalRead && features.features.independentBlend;
    VkPhysicalDeviceVulkan14Features enable14{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_4_FEATURES};
    enable14.dynamicRenderingLocalRead=features14.dynamicRenderingLocalRead;
    VkPhysicalDeviceVulkan13Features enable13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    enable13.dynamicRendering=VK_TRUE;enable13.synchronization2=VK_TRUE;
    enable13.shaderDemoteToHelperInvocation=VK_TRUE;enable13.pNext=&enable14;
    VkPhysicalDeviceVulkan12Features enable12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    enable12.timelineSemaphore=VK_TRUE;enable12.pNext=&enable13;
    if(!features.features.dualSrcBlend || !features.features.geometryShader)
        throw std::runtime_error("The game renderer requires Vulkan dual-source blending and geometry shaders");
    VkPhysicalDeviceFeatures base{};base.samplerAnisotropy=features.features.samplerAnisotropy;
    base.dualSrcBlend=features.features.dualSrcBlend;base.independentBlend=features.features.independentBlend;
    base.sampleRateShading=features.features.sampleRateShading;
    base.geometryShader=features.features.geometryShader;base.depthClamp=features.features.depthClamp;
    float priority=1;
    VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    queueInfo.queueFamilyIndex=queueFamily_;queueInfo.queueCount=1;queueInfo.pQueuePriorities=&priority;
    std::vector<const char *> deviceExtensions{VK_KHR_SWAPCHAIN_EXTENSION_NAME};
#ifdef GT3PC_FSR4
    // Query the exact compute features used by AMD's SDK, including its RDNA 4 FP8 kernels.
    uint32_t extensionCount=0;
    check(vkEnumerateDeviceExtensionProperties(physical_,nullptr,&extensionCount,nullptr),"count device extensions");
    std::vector<VkExtensionProperties> extensionsAvailable(extensionCount);
    check(vkEnumerateDeviceExtensionProperties(physical_,nullptr,&extensionCount,extensionsAvailable.data()),"list device extensions");
    VkPhysicalDeviceVulkan11Features f11{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
    VkPhysicalDeviceComputeShaderDerivativesFeaturesKHR derivatives{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COMPUTE_SHADER_DERIVATIVES_FEATURES_KHR};
    VkPhysicalDeviceCoherentMemoryFeaturesAMD coherent{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COHERENT_MEMORY_FEATURES_AMD};
    VkPhysicalDeviceCooperativeMatrixFeaturesKHR matrix{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_MATRIX_FEATURES_KHR};
    VkPhysicalDeviceShaderFloat8FeaturesEXT float8{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT8_FEATURES_EXT};
    VkPhysicalDeviceCooperativeMatrixMaintenance1FeaturesEXT matrixConversions{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_MATRIX_MAINTENANCE_1_FEATURES_EXT};
    auto opt=[&](const char *name,auto &feature){
        if(std::any_of(extensionsAvailable.begin(),extensionsAvailable.end(),[&](auto &e){return strcmp(e.extensionName,name)==0;})){
            deviceExtensions.push_back(name);
            feature.pNext=features14.pNext;features14.pNext=&feature;
        }
    };
    if(properties_.vendorID==0x1002){
        opt(VK_KHR_COMPUTE_SHADER_DERIVATIVES_EXTENSION_NAME,derivatives);
        opt(VK_AMD_DEVICE_COHERENT_MEMORY_EXTENSION_NAME,coherent);
        opt(VK_KHR_COOPERATIVE_MATRIX_EXTENSION_NAME,matrix);
        opt(VK_EXT_SHADER_FLOAT8_EXTENSION_NAME,float8);
        opt(VK_EXT_COOPERATIVE_MATRIX_MAINTENANCE_1_EXTENSION_NAME,matrixConversions);
        f11.pNext=&features12; features.pNext=&f11; vkGetPhysicalDeviceFeatures2(physical_,&features);
        fsrFeatures_=(queueFlags_ & VK_QUEUE_COMPUTE_BIT) && features14.pushDescriptor &&
            features12.shaderFloat16 && features12.shaderInt8 && features13.shaderIntegerDotProduct &&
            features.features.shaderStorageImageReadWithoutFormat && features.features.shaderStorageImageWriteWithoutFormat &&
            features.features.shaderStorageImageExtendedFormats && features13.subgroupSizeControl &&
            (!matrix.cooperativeMatrix || (float8.shaderFloat8CooperativeMatrix && matrixConversions.cooperativeMatrixConversions));
    }
#endif
    VkDeviceCreateInfo deviceInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    deviceInfo.pNext=&enable12;deviceInfo.pEnabledFeatures=&base;deviceInfo.queueCreateInfoCount=1;deviceInfo.pQueueCreateInfos=&queueInfo;
    #ifdef GT3PC_FSR4
    if(fsrFeatures_){deviceInfo.pNext=&features;deviceInfo.pEnabledFeatures=nullptr;}
    else deviceExtensions.resize(1);
#endif
    deviceInfo.enabledExtensionCount=deviceExtensions.size();deviceInfo.ppEnabledExtensionNames=deviceExtensions.data();
    check(vkCreateDevice(physical_,&deviceInfo,nullptr,&device_),"create Vulkan device");
    vkGetDeviceQueue(device_,queueFamily_,0,&queue_);
    for(auto &frame:frames_){
        VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        poolInfo.flags=VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;poolInfo.queueFamilyIndex=queueFamily_;
        check(vkCreateCommandPool(device_,&poolInfo,nullptr,&frame.pool),"create frame command pool");
        VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocate.commandPool=frame.pool;allocate.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;allocate.commandBufferCount=1;
        check(vkAllocateCommandBuffers(device_,&allocate,&frame.commands),"allocate frame command buffer");
        VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};fenceInfo.flags=VK_FENCE_CREATE_SIGNALED_BIT;
        check(vkCreateFence(device_,&fenceInfo,nullptr,&frame.fence),"create frame fence");
        VkSemaphoreCreateInfo semaphoreInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        check(vkCreateSemaphore(device_,&semaphoreInfo,nullptr,&frame.acquired),"create acquire semaphore");
    }
    create_swapchain();
    fprintf(stderr,"Vulkan 1.4: %s, %s %ux%u, %zu swapchain images\n",properties_.deviceName,strcmp(SDL_GetCurrentVideoDriver(),"kmsdrm")==0 ? "KMS" : SDL_GetCurrentVideoDriver(),extent_.width,extent_.height,images_.size());
}

void Context::wait_idle(){if(device_)check(vkDeviceWaitIdle(device_),"wait for Vulkan device");}
void Context::set_presentation(bool vsync,VkExtent2D drawable)
{
    if(vsync==vsync_ && drawable.width==drawableSize_.width && drawable.height==drawableSize_.height)return;
    if(recording_)throw std::runtime_error("Change the present mode between Vulkan frames");
    vsync_=vsync;
    drawableSize_=drawable;
    create_swapchain();
}
void Context::destroy_swapchain()
{
    for(auto view:views_)vkDestroyImageView(device_,view,nullptr);
    for(auto semaphore:presented_)vkDestroySemaphore(device_,semaphore,nullptr);
    views_.clear();presented_.clear();images_.clear();initialized_.clear();
    if(swapchain_)vkDestroySwapchainKHR(device_,swapchain_,nullptr);swapchain_=VK_NULL_HANDLE;
}
void Context::create_swapchain()
{
    wait_idle();
    VkSurfaceCapabilitiesKHR caps;check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical_,surface_,&caps),"query surface capabilities");
    uint32_t count=0;check(vkGetPhysicalDeviceSurfaceFormatsKHR(physical_,surface_,&count,nullptr),"query surface formats");
    std::vector<VkSurfaceFormatKHR> formats(count);check(vkGetPhysicalDeviceSurfaceFormatsKHR(physical_,surface_,&count,formats.data()),"query surface formats");
    if(formats.empty())throw std::runtime_error("The Vulkan surface has no formats");
    auto selected=formats.front();
    for(auto format:formats)if(format.format==VK_FORMAT_B8G8R8A8_UNORM && format.colorSpace==VK_COLOR_SPACE_SRGB_NONLINEAR_KHR){selected=format;break;}
    format_=selected.format;extent_=caps.currentExtent;
    if(extent_.width==UINT32_MAX){
        extent_.width=std::clamp(drawableSize_.width,caps.minImageExtent.width,caps.maxImageExtent.width);
        extent_.height=std::clamp(drawableSize_.height,caps.minImageExtent.height,caps.maxImageExtent.height);
    }
    count=std::max(3u,caps.minImageCount);if(caps.maxImageCount)count=std::min(count,caps.maxImageCount);
    VkPresentModeKHR present=VK_PRESENT_MODE_FIFO_KHR;
    if(!vsync_){
        uint32_t n=0;check(vkGetPhysicalDeviceSurfacePresentModesKHR(physical_,surface_,&n,nullptr),"query present modes");
        std::vector<VkPresentModeKHR> modes(n);check(vkGetPhysicalDeviceSurfacePresentModesKHR(physical_,surface_,&n,modes.data()),"query present modes");
        if(std::find(modes.begin(),modes.end(),VK_PRESENT_MODE_IMMEDIATE_KHR)!=modes.end())present=VK_PRESENT_MODE_IMMEDIATE_KHR;
    }
    immediatePresent_ = present == VK_PRESENT_MODE_IMMEDIATE_KHR;
    VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    info.surface=surface_;info.minImageCount=count;info.imageFormat=format_;info.imageColorSpace=selected.colorSpace;
    info.imageExtent=extent_;info.imageArrayLayers=1;info.imageUsage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if((caps.supportedUsageFlags&info.imageUsage)!=info.imageUsage)throw std::runtime_error("Vulkan swapchain does not support color rendering and screenshot readback");
    info.imageSharingMode=VK_SHARING_MODE_EXCLUSIVE;info.preTransform=caps.currentTransform;
    info.compositeAlpha=VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;info.presentMode=present;info.clipped=VK_TRUE;info.oldSwapchain=swapchain_;
    VkSwapchainKHR replacement;check(vkCreateSwapchainKHR(device_,&info,nullptr,&replacement),"create swapchain");
    destroy_swapchain();swapchain_=replacement;
    check(vkGetSwapchainImagesKHR(device_,swapchain_,&count,nullptr),"get swapchain images");
    images_.resize(count);check(vkGetSwapchainImagesKHR(device_,swapchain_,&count,images_.data()),"get swapchain images");
    views_.resize(count,VK_NULL_HANDLE);presented_.resize(count,VK_NULL_HANDLE);initialized_.assign(count,false);
    for(uint32_t i=0;i<count;i++){
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};view.image=images_[i];view.viewType=VK_IMAGE_VIEW_TYPE_2D;view.format=format_;
        view.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        check(vkCreateImageView(device_,&view,nullptr,&views_[i]),"create swapchain image view");
        VkSemaphoreCreateInfo semaphore{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        check(vkCreateSemaphore(device_,&semaphore,nullptr,&presented_[i]),"create presentation semaphore");
    }
}

void Context::transition(VkImageLayout oldLayout,VkImageLayout newLayout,VkPipelineStageFlags2 sourceStage,
    VkAccessFlags2 sourceAccess,VkPipelineStageFlags2 destinationStage,VkAccessFlags2 destinationAccess)
{
    VkImageMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    barrier.srcStageMask=sourceStage;barrier.srcAccessMask=sourceAccess;barrier.dstStageMask=destinationStage;barrier.dstAccessMask=destinationAccess;
    barrier.oldLayout=oldLayout;barrier.newLayout=newLayout;barrier.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    barrier.image=images_[image_];barrier.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};dependency.imageMemoryBarrierCount=1;dependency.pImageMemoryBarriers=&barrier;
    vkCmdPipelineBarrier2(commands(),&dependency);
}

VkCommandBuffer Context::begin_frame()
{
    auto &frame=frames_[frame_];check(vkWaitForFences(device_,1,&frame.fence,VK_TRUE,UINT64_MAX),"wait for frame fence");
    VkResult result;
    for (;;) {
        result=vkAcquireNextImageKHR(device_,swapchain_,UINT64_MAX,frame.acquired,VK_NULL_HANDLE,&image_);
        if(result!=VK_ERROR_OUT_OF_DATE_KHR) break;
        create_swapchain();
    }
    if(result!=VK_SUBOPTIMAL_KHR)check(result,"acquire swapchain image");
    check(vkResetCommandPool(device_,frame.pool,0),"reset command pool");
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vkBeginCommandBuffer(frame.commands,&begin),"begin frame commands");recording_=true;acquireConsumed_=false;
    transition(initialized_[image_]?VK_IMAGE_LAYOUT_PRESENT_SRC_KHR:VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        // Chain the layout transition to the acquire semaphore's wait stage.
        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,0,
        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    return frame.commands;
}
void Context::begin_rendering(const VkClearColorValue &clear,bool load)
{
    VkRenderingAttachmentInfo attachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    attachment.imageView=image_view();attachment.imageLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachment.loadOp=load?VK_ATTACHMENT_LOAD_OP_LOAD:VK_ATTACHMENT_LOAD_OP_CLEAR;attachment.storeOp=VK_ATTACHMENT_STORE_OP_STORE;attachment.clearValue.color=clear;
    VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};info.renderArea.extent=extent_;info.layerCount=1;
    info.colorAttachmentCount=1;info.pColorAttachments=&attachment;
    vkCmdBeginRendering(commands(),&info);rendering_=true;
}
void Context::end_rendering(){if(rendering_){vkCmdEndRendering(commands());rendering_=false;}}

void Context::submit_and_wait()
{
    if(!recording_)throw std::runtime_error("Readback requires an active Vulkan frame");
    end_rendering();auto &frame=frames_[frame_];
    check(vkEndCommandBuffer(frame.commands),"end readback commands");
    VkSemaphoreSubmitInfo acquired{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    acquired.semaphore=frame.acquired;acquired.stageMask=VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkCommandBufferSubmitInfo command{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};command.commandBuffer=frame.commands;
    VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    submit.commandBufferInfoCount=1;submit.pCommandBufferInfos=&command;
    if(!acquireConsumed_){submit.waitSemaphoreInfoCount=1;submit.pWaitSemaphoreInfos=&acquired;}
    check(vkResetFences(device_,1,&frame.fence),"reset readback fence");
    check(vkQueueSubmit2(queue_,1,&submit,frame.fence),"submit game readback");acquireConsumed_=true;
    check(vkWaitForFences(device_,1,&frame.fence,VK_TRUE,UINT64_MAX),"wait for game readback");
    check(vkResetCommandPool(device_,frame.pool,0),"reset readback command pool");
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vkBeginCommandBuffer(frame.commands,&begin),"resume frame after readback");
}
std::vector<uint8_t> Context::read_image(Image &image,VkRect2D rectangle)
{
    if(rectangle.offset.x<0 || rectangle.offset.y<0 ||
       rectangle.extent.width>image.extent.width || rectangle.extent.height>image.extent.height ||
       (uint32_t)rectangle.offset.x>image.extent.width-rectangle.extent.width ||
       (uint32_t)rectangle.offset.y>image.extent.height-rectangle.extent.height)
        throw std::runtime_error("Image readback rectangle is out of bounds");
    if(!rectangle.extent.width || !rectangle.extent.height)return {};
    if(image.format!=VK_FORMAT_R8G8B8A8_UNORM && image.format!=VK_FORMAT_B8G8R8A8_UNORM &&
       image.format!=VK_FORMAT_D32_SFLOAT && image.format!=VK_FORMAT_R16G16_SFLOAT)
        throw std::runtime_error("Unsupported game readback format");
    auto staging=create_buffer((VkDeviceSize)rectangle.extent.width*rectangle.extent.height*4,VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    try{
        image_barrier(commands(),image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkBufferImageCopy copy{};copy.imageSubresource={image.aspect,0,0,1};
        copy.imageOffset={rectangle.offset.x,rectangle.offset.y,0};copy.imageExtent={rectangle.extent.width,rectangle.extent.height,1};
        vkCmdCopyImageToBuffer(commands(),image.image,image.layout,staging.buffer,1,&copy);
        VkBufferMemoryBarrier2 host{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
        host.srcStageMask=VK_PIPELINE_STAGE_2_COPY_BIT;host.srcAccessMask=VK_ACCESS_2_TRANSFER_WRITE_BIT;
        host.dstStageMask=VK_PIPELINE_STAGE_2_HOST_BIT;host.dstAccessMask=VK_ACCESS_2_HOST_READ_BIT;
        host.srcQueueFamilyIndex=host.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;host.buffer=staging.buffer;host.size=VK_WHOLE_SIZE;
        VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};dependency.bufferMemoryBarrierCount=1;dependency.pBufferMemoryBarriers=&host;
        vkCmdPipelineBarrier2(commands(),&dependency);submit_and_wait();
        std::vector<uint8_t> result((size_t)staging.size);memcpy(result.data(),staging.mapped,result.size());destroy_buffer(staging);
        if(image.format==VK_FORMAT_B8G8R8A8_UNORM)for(size_t i=0;i<result.size();i+=4)std::swap(result[i],result[i+2]);
        return result;
    }catch(...){destroy_buffer(staging);throw;}
}

std::vector<uint8_t> Context::end_frame(bool capture)
{
    end_rendering();auto &frame=frames_[frame_];Buffer staging;
    if(capture){
        if(format_!=VK_FORMAT_B8G8R8A8_UNORM && format_!=VK_FORMAT_R8G8B8A8_UNORM)throw std::runtime_error("Screenshot format is not RGBA8/BGRA8");
        staging=create_buffer((VkDeviceSize)extent_.width*extent_.height*4,VK_BUFFER_USAGE_TRANSFER_DST_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        transition(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,VK_PIPELINE_STAGE_2_COPY_BIT,VK_ACCESS_2_TRANSFER_READ_BIT);
        VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={extent_.width,extent_.height,1};
        vkCmdCopyImageToBuffer(commands(),image(),VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,staging.buffer,1,&copy);
        VkBufferMemoryBarrier2 host{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
        host.srcStageMask=VK_PIPELINE_STAGE_2_COPY_BIT;host.srcAccessMask=VK_ACCESS_2_TRANSFER_WRITE_BIT;
        host.dstStageMask=VK_PIPELINE_STAGE_2_HOST_BIT;host.dstAccessMask=VK_ACCESS_2_HOST_READ_BIT;
        host.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;host.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;host.buffer=staging.buffer;host.size=VK_WHOLE_SIZE;
        VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};dependency.bufferMemoryBarrierCount=1;dependency.pBufferMemoryBarriers=&host;
        vkCmdPipelineBarrier2(commands(),&dependency);
    }
    transition(capture?VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
        capture?VK_PIPELINE_STAGE_2_COPY_BIT:VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        capture?VK_ACCESS_2_TRANSFER_READ_BIT:VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,VK_PIPELINE_STAGE_2_NONE,0);
    check(vkEndCommandBuffer(frame.commands),"end frame commands");recording_=false;
    VkSemaphoreSubmitInfo acquired{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};acquired.semaphore=frame.acquired;acquired.stageMask=VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSemaphoreSubmitInfo rendered{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};rendered.semaphore=presented_[image_];rendered.stageMask=VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkCommandBufferSubmitInfo command{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};command.commandBuffer=frame.commands;
    VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    if(!acquireConsumed_){submit.waitSemaphoreInfoCount=1;submit.pWaitSemaphoreInfos=&acquired;}
    submit.commandBufferInfoCount=1;submit.pCommandBufferInfos=&command;submit.signalSemaphoreInfoCount=1;submit.pSignalSemaphoreInfos=&rendered;
    check(vkResetFences(device_,1,&frame.fence),"reset frame fence");check(vkQueueSubmit2(queue_,1,&submit,frame.fence),"submit frame");
    initialized_[image_]=true;
    VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};present.waitSemaphoreCount=1;present.pWaitSemaphores=&presented_[image_];
    present.swapchainCount=1;present.pSwapchains=&swapchain_;present.pImageIndices=&image_;
    auto result=vkQueuePresentKHR(queue_,&present);
    std::vector<uint8_t> pixels;
    if(capture){
        check(vkWaitForFences(device_,1,&frame.fence,VK_TRUE,UINT64_MAX),"wait for screenshot");
        pixels.resize((size_t)staging.size);memcpy(pixels.data(),staging.mapped,pixels.size());destroy_buffer(staging);
        if(format_==VK_FORMAT_B8G8R8A8_UNORM)for(size_t i=0;i<pixels.size();i+=4)std::swap(pixels[i],pixels[i+2]);
    }
    frame_=(frame_+1)%2;
    if(result==VK_ERROR_OUT_OF_DATE_KHR || result==VK_SUBOPTIMAL_KHR)create_swapchain();else check(result,"present frame");
    return pixels;
}

uint32_t Context::memory_type(uint32_t bits,VkMemoryPropertyFlags properties)const
{
    VkPhysicalDeviceMemoryProperties memory;vkGetPhysicalDeviceMemoryProperties(physical_,&memory);
    for(uint32_t i=0;i<memory.memoryTypeCount;i++)if((bits&(1u<<i)) && (memory.memoryTypes[i].propertyFlags&properties)==properties)return i;
    throw std::runtime_error("No Vulkan memory type supports the requested resource");
}
Buffer Context::create_buffer(VkDeviceSize size,VkBufferUsageFlags usage,VkMemoryPropertyFlags properties)
{
    Buffer buffer;buffer.size=size;
    try{
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};info.size=size;info.usage=usage;info.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        check(vkCreateBuffer(device_,&info,nullptr,&buffer.buffer),"create Vulkan buffer");
        VkMemoryRequirements requirements;vkGetBufferMemoryRequirements(device_,buffer.buffer,&requirements);
        VkMemoryAllocateInfo allocate{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};allocate.allocationSize=requirements.size;allocate.memoryTypeIndex=memory_type(requirements.memoryTypeBits,properties);
        check(vkAllocateMemory(device_,&allocate,nullptr,&buffer.memory),"allocate buffer memory");
        check(vkBindBufferMemory(device_,buffer.buffer,buffer.memory,0),"bind buffer memory");
        if(properties&VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)check(vkMapMemory(device_,buffer.memory,0,size,0,&buffer.mapped),"map buffer memory");
    }catch(...){destroy_buffer(buffer);throw;}
    return buffer;
}
void Context::destroy_buffer(Buffer &buffer)
{
    if(buffer.mapped)vkUnmapMemory(device_,buffer.memory);
    if(buffer.buffer)vkDestroyBuffer(device_,buffer.buffer,nullptr);
    if(buffer.memory)vkFreeMemory(device_,buffer.memory,nullptr);buffer={};
}
Image Context::create_image(VkExtent2D extent,VkFormat format,VkImageUsageFlags usage,VkImageAspectFlags aspect)
{
    Image image;image.extent=extent;image.format=format;image.aspect=aspect;
    if(queueFlags_&VK_QUEUE_COMPUTE_BIT)image.samplingStages|=VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    try{
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};info.imageType=VK_IMAGE_TYPE_2D;info.format=format;
        info.extent={extent.width,extent.height,1};info.mipLevels=info.arrayLayers=1;info.samples=VK_SAMPLE_COUNT_1_BIT;
        info.tiling=VK_IMAGE_TILING_OPTIMAL;info.usage=usage;info.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        check(vkCreateImage(device_,&info,nullptr,&image.image),"create GPU image");
        VkMemoryRequirements requirements;vkGetImageMemoryRequirements(device_,image.image,&requirements);
        VkMemoryAllocateInfo allocate{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};allocate.allocationSize=requirements.size;
        allocate.memoryTypeIndex=memory_type(requirements.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        check(vkAllocateMemory(device_,&allocate,nullptr,&image.memory),"allocate GPU image memory");
        check(vkBindImageMemory(device_,image.image,image.memory,0),"bind GPU image memory");
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};view.image=image.image;view.viewType=VK_IMAGE_VIEW_TYPE_2D;view.format=format;
        view.subresourceRange={aspect,0,1,0,1};
        check(vkCreateImageView(device_,&view,nullptr,&image.view),"create GPU image view");
    }catch(...){destroy_image(image);throw;}
    return image;
}
void Context::destroy_image(Image &image)
{
    if(image.view)vkDestroyImageView(device_,image.view,nullptr);
    if(image.image)vkDestroyImage(device_,image.image,nullptr);
    if(image.memory)vkFreeMemory(device_,image.memory,nullptr);image={};
}
void Context::shutdown()
{
    if(device_){
        vkDeviceWaitIdle(device_);destroy_swapchain();
        for(auto &frame:frames_){
            if(frame.acquired)vkDestroySemaphore(device_,frame.acquired,nullptr);
            if(frame.fence)vkDestroyFence(device_,frame.fence,nullptr);
            if(frame.pool)vkDestroyCommandPool(device_,frame.pool,nullptr);frame={};
        }
        vkDestroyDevice(device_,nullptr);device_=VK_NULL_HANDLE;
    }
    if(surface_){SDL_Vulkan_DestroySurface(instance_,surface_,nullptr);surface_=VK_NULL_HANDLE;}
    if(debug_){auto destroy=(PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance_,"vkDestroyDebugUtilsMessengerEXT");if(destroy)destroy(instance_,debug_,nullptr);debug_=VK_NULL_HANDLE;}
    if(instance_){vkDestroyInstance(instance_,nullptr);instance_=VK_NULL_HANDLE;}
}
}
