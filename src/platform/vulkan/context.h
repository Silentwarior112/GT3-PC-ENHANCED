// Direct Vulkan 1.4 device, swapchain and frame submission.
#pragma once
#include <vulkan/vulkan.h>
#include <atomic>
#include <cstdint>
#include <vector>

struct SDL_Window;

namespace gt3vk {

void check(VkResult result,const char *operation);

struct Buffer {
    VkBuffer buffer=VK_NULL_HANDLE;
    VkDeviceMemory memory=VK_NULL_HANDLE;
    VkDeviceSize size=0;
    void *mapped=nullptr;
};
struct Image {
    VkImage image=VK_NULL_HANDLE;
    VkDeviceMemory memory=VK_NULL_HANDLE;
    VkImageView view=VK_NULL_HANDLE;
    VkFormat format=VK_FORMAT_UNDEFINED;
    VkImageAspectFlags aspect=VK_IMAGE_ASPECT_COLOR_BIT;
    VkExtent2D extent{};
    VkImageLayout layout=VK_IMAGE_LAYOUT_UNDEFINED;
    VkPipelineStageFlags2 samplingStages=VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT|VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
};

// Record outside a rendering scope. Layout and access dependencies belong to
// the image, including when it is reused by a later frame on the same queue.
void image_barrier(VkCommandBuffer commands,Image &image,VkImageLayout layout);

class Context {
public:
    Context()=default;
    ~Context();
    Context(const Context &)=delete;
    Context &operator=(const Context &)=delete;

    void init(SDL_Window *window,bool validation=false,bool vsync=true);
    void shutdown();
    VkCommandBuffer begin_frame();
    // Capture is synchronous and intended for diagnostics/screenshots.
    std::vector<uint8_t> end_frame(bool capture=false);
    void begin_rendering(const VkClearColorValue &clear,bool load=false);
    void set_presentation(bool vsync,VkExtent2D drawable);
    bool immediate_present()const{return immediatePresent_;}
    void end_rendering();
    // Complete recorded work for a synchronous game readback, then resume
    // recording in the same frame without consuming the acquire twice.
    void submit_and_wait();
    std::vector<uint8_t> read_image(Image &image,VkRect2D rectangle);
    void wait_idle();
    Buffer create_buffer(VkDeviceSize size,VkBufferUsageFlags usage,VkMemoryPropertyFlags properties);
    void destroy_buffer(Buffer &buffer);
    Image create_image(VkExtent2D extent,VkFormat format,VkImageUsageFlags usage,
                       VkImageAspectFlags aspect=VK_IMAGE_ASPECT_COLOR_BIT);
    void destroy_image(Image &image);
    uint32_t memory_type(uint32_t bits,VkMemoryPropertyFlags properties)const;

    VkInstance instance()const{return instance_;}
    VkPhysicalDevice physical_device()const{return physical_;}
    bool fsr_features()const{return fsrFeatures_;}
    // A draw can read its own attachments at the pixel it shades, and the
    // attachments of one pass can have different write masks.
    bool local_read()const{return localRead_;}
    // True when this context turned RADV's hierarchical Z off (RDNA 4).
    bool hiz_disabled()const{return hizDisabled_;}
    VkDevice device()const{return device_;}
    VkQueue queue()const{return queue_;}
    uint32_t queue_family()const{return queueFamily_;}
    VkCommandBuffer commands()const{return frames_[frame_].commands;}
    VkFormat color_format()const{return format_;}
    VkExtent2D extent()const{return extent_;}
    VkImage image()const{return images_[image_];}
    VkImageView image_view()const{return views_[image_];}
    unsigned frame_index()const{return frame_;}
    const VkPhysicalDeviceProperties &properties()const{return properties_;}
    unsigned validation_errors()const{return validationErrors_.load();}
    unsigned validation_warnings()const{return validationWarnings_.load();}

private:
    void create_swapchain();
    void destroy_swapchain();
    void transition(VkImageLayout oldLayout,VkImageLayout newLayout,
                    VkPipelineStageFlags2 sourceStage,VkAccessFlags2 sourceAccess,
                    VkPipelineStageFlags2 destinationStage,VkAccessFlags2 destinationAccess);
    static VKAPI_ATTR VkBool32 VKAPI_CALL debug_message(VkDebugUtilsMessageSeverityFlagBitsEXT,
        VkDebugUtilsMessageTypeFlagsEXT,const VkDebugUtilsMessengerCallbackDataEXT *,void *);

    struct Frame {
        VkCommandPool pool=VK_NULL_HANDLE;
        VkCommandBuffer commands=VK_NULL_HANDLE;
        VkFence fence=VK_NULL_HANDLE;
        VkSemaphore acquired=VK_NULL_HANDLE;
    } frames_[2];
    VkExtent2D drawableSize_{};
    bool immediatePresent_=false;
    VkInstance instance_=VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT debug_=VK_NULL_HANDLE;
    VkPhysicalDevice physical_=VK_NULL_HANDLE;
    VkPhysicalDeviceProperties properties_{};
    VkDevice device_=VK_NULL_HANDLE;
    VkQueue queue_=VK_NULL_HANDLE;
    uint32_t queueFamily_=0;
    VkQueueFlags queueFlags_=0;
    VkSurfaceKHR surface_=VK_NULL_HANDLE;
    VkSwapchainKHR swapchain_=VK_NULL_HANDLE;
    VkFormat format_=VK_FORMAT_UNDEFINED;
    VkExtent2D extent_{};
    std::vector<VkImage> images_;
    std::vector<VkImageView> views_;
    // Per-image semaphores cannot be reused until presentation releases that image.
    std::vector<VkSemaphore> presented_;
    std::vector<bool> initialized_;
    unsigned frame_=0,image_=0;
    bool fsrFeatures_=false,localRead_=false,hizDisabled_=false;
    bool vsync_=true,recording_=false,rendering_=false,acquireConsumed_=false;
    std::atomic<unsigned> validationErrors_{0},validationWarnings_{0};
};
}
