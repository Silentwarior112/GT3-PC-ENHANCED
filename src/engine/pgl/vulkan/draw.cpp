#include "engine/pgl/vulkan/draw.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace gt3vk {
namespace {
VkShaderModule module(VkDevice device,const std::vector<uint32_t> &code)
{
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};info.codeSize=code.size()*4;info.pCode=code.data();
    VkShaderModule shader;check(vkCreateShaderModule(device,&info,nullptr,&shader),"create game shader module");return shader;
}
void texture_barrier(VkCommandBuffer commands,Image &image,VkImageLayout layout)
{
    VkImageMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    barrier.srcStageMask=image.layout==VK_IMAGE_LAYOUT_UNDEFINED?VK_PIPELINE_STAGE_2_NONE:VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    barrier.srcAccessMask=image.layout==VK_IMAGE_LAYOUT_UNDEFINED?0:VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT;
    barrier.dstStageMask=VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;barrier.dstAccessMask=VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT;
    barrier.oldLayout=image.layout;barrier.newLayout=layout;barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    barrier.image=image.image;barrier.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};dependency.imageMemoryBarrierCount=1;dependency.pImageMemoryBarriers=&barrier;
    vkCmdPipelineBarrier2(commands,&dependency);image.layout=layout;
}
}
DrawRenderer::~DrawRenderer(){shutdown();}
void DrawRenderer::init(const std::vector<uint32_t> &vertex,const std::vector<uint32_t> &fragment)
{
    auto device=context_.device();vertex_=module(device,vertex);fragment_=module(device,fragment);
    VkDescriptorSetLayoutBinding bindings[]={
        {0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT,nullptr},
        {4,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
        {32,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
        {33,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
        {64,VK_DESCRIPTOR_TYPE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}};
    VkDescriptorSetLayoutCreateInfo descriptorInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};descriptorInfo.bindingCount=5;descriptorInfo.pBindings=bindings;
    check(vkCreateDescriptorSetLayout(device,&descriptorInfo,nullptr,&descriptors_),"create game descriptor layout");
    VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};layoutInfo.setLayoutCount=1;layoutInfo.pSetLayouts=&descriptors_;
    check(vkCreatePipelineLayout(device,&layoutInfo,nullptr,&layout_),"create game pipeline layout");
    for(auto &frame:frames_){
        VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,8192},{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,8192},{VK_DESCRIPTOR_TYPE_SAMPLER,4096}};
        VkDescriptorPoolCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};info.maxSets=4096;info.poolSizeCount=3;info.pPoolSizes=sizes;
        check(vkCreateDescriptorPool(device,&info,nullptr,&frame.pool),"create frame descriptor pool");
    }
    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};sampler.magFilter=sampler.minFilter=VK_FILTER_NEAREST;
    sampler.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;sampler.addressModeU=sampler.addressModeV=sampler.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    check(vkCreateSampler(device,&sampler,nullptr,&sampler_),"create texture sampler");
}
void DrawRenderer::begin_frame()
{
    auto &frame=frames_[context_.frame_index()];check(vkResetDescriptorPool(context_.device(),frame.pool,0),"reset frame descriptors");
    frame.chunk=0;frame.offset=0;
}
DrawRenderer::Upload DrawRenderer::upload(size_t size,VkDeviceSize alignment)
{
    auto &frame=frames_[context_.frame_index()];
    auto aligned=(frame.offset+alignment-1)/alignment*alignment;
    if(frame.chunk<frame.chunks.size() && aligned+size>frame.chunks[frame.chunk].size){++frame.chunk;frame.offset=aligned=0;}
    if(frame.chunk==frame.chunks.size()){
        auto capacity=std::max<VkDeviceSize>(8u<<20,size);
        frame.chunks.push_back(context_.create_buffer(capacity,
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_INDEX_BUFFER_BIT|VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT));
    }
    auto &buffer=frame.chunks[frame.chunk];frame.offset=aligned+size;
    return {&buffer,aligned,(uint8_t *)buffer.mapped+aligned};
}
void DrawRenderer::upload_rgba(VkCommandBuffer commands,Image &image,const uint8_t *pixels)
{
    auto data=upload((size_t)image.extent.width*image.extent.height*4,4);memcpy(data.data,pixels,(size_t)image.extent.width*image.extent.height*4);
    texture_barrier(commands,image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy copy{};copy.bufferOffset=data.offset;copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={image.extent.width,image.extent.height,1};
    vkCmdCopyBufferToImage(commands,data.buffer->buffer,image.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
    texture_barrier(commands,image,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}
VkPipeline DrawRenderer::pipeline(VkFormat format,bool blendOn)
{
    uint64_t key=(uint64_t)format<<1|blendOn;auto found=pipelines_.find(key);if(found!=pipelines_.end())return found->second;
    VkPipelineShaderStageCreateInfo stages[2]{};stages[0].sType=stages[1].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT;stages[0].module=vertex_;stages[0].pName="vs_gs";
    stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;stages[1].module=fragment_;stages[1].pName="ps_main";
    VkVertexInputBindingDescription binding{0,sizeof(pglr::GsVtx),VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attributes[]={
        {0,0,VK_FORMAT_R32G32B32A32_SFLOAT,0},{1,0,VK_FORMAT_R32G32_SFLOAT,16},
        {2,0,VK_FORMAT_R8G8B8A8_UINT,24},{3,0,VK_FORMAT_R32_SFLOAT,28},{4,0,VK_FORMAT_R32G32B32A32_SFLOAT,32}};
    VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};input.vertexBindingDescriptionCount=1;input.pVertexBindingDescriptions=&binding;
    input.vertexAttributeDescriptionCount=5;input.pVertexAttributeDescriptions=attributes;
    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};assembly.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};viewport.viewportCount=viewport.scissorCount=1;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};raster.polygonMode=VK_POLYGON_MODE_FILL;raster.cullMode=VK_CULL_MODE_NONE;raster.lineWidth=1;
    VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};samples.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState attachment{};attachment.colorWriteMask=0xf;attachment.blendEnable=blendOn;
    attachment.srcColorBlendFactor=VK_BLEND_FACTOR_SRC1_ALPHA;attachment.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA;attachment.colorBlendOp=VK_BLEND_OP_ADD;
    attachment.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE;attachment.dstAlphaBlendFactor=VK_BLEND_FACTOR_ZERO;attachment.alphaBlendOp=VK_BLEND_OP_ADD;
    VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};blend.attachmentCount=1;blend.pAttachments=&attachment;
    VkDynamicState dynamic[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamics{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};dynamics.dynamicStateCount=2;dynamics.pDynamicStates=dynamic;
    VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};rendering.colorAttachmentCount=1;rendering.pColorAttachmentFormats=&format;
    VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};info.pNext=&rendering;info.stageCount=2;info.pStages=stages;
    info.pVertexInputState=&input;info.pInputAssemblyState=&assembly;info.pViewportState=&viewport;info.pRasterizationState=&raster;
    info.pMultisampleState=&samples;info.pColorBlendState=&blend;info.pDynamicState=&dynamics;info.layout=layout_;
    VkPipeline result;check(vkCreateGraphicsPipelines(context_.device(),VK_NULL_HANDLE,1,&info,nullptr,&result),"create GS Vulkan pipeline");
    pipelines_[key]=result;return result;
}
void DrawRenderer::draw_gs(VkCommandBuffer commands,VkFormat format,const pglr::GsVtx *vertices,size_t count,
    const pglr::CbGs &vs,const pglr::CbPs &ps,const Image &texture,bool blend)
{
    auto alignment=context_.properties().limits.minUniformBufferOffsetAlignment;
    auto vertexData=upload(count*sizeof(*vertices),4);memcpy(vertexData.data,vertices,count*sizeof(*vertices));
    // Copy handles/offsets before further uploads can grow the chunk vector.
    VkBuffer vb=vertexData.buffer->buffer;VkDeviceSize vertexOffset=vertexData.offset;
    auto vertexConstants=upload(sizeof(vs),alignment);memcpy(vertexConstants.data,&vs,sizeof(vs));
    VkDescriptorBufferInfo buffers[2]={{vertexConstants.buffer->buffer,vertexConstants.offset,sizeof(vs)},{}};
    auto pixelConstants=upload(sizeof(ps),alignment);memcpy(pixelConstants.data,&ps,sizeof(ps));
    buffers[1]={pixelConstants.buffer->buffer,pixelConstants.offset,sizeof(ps)};
    auto &frame=frames_[context_.frame_index()];VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    allocate.descriptorPool=frame.pool;allocate.descriptorSetCount=1;allocate.pSetLayouts=&descriptors_;VkDescriptorSet set;
    check(vkAllocateDescriptorSets(context_.device(),&allocate,&set),"allocate GS draw descriptors");
    VkDescriptorImageInfo images[3]={{VK_NULL_HANDLE,texture.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
        {VK_NULL_HANDLE,texture.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{sampler_,VK_NULL_HANDLE,VK_IMAGE_LAYOUT_UNDEFINED}};
    VkWriteDescriptorSet writes[5]{};
    for(auto &write:writes){write.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;write.dstSet=set;write.descriptorCount=1;}
    writes[0].dstBinding=0;writes[0].descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;writes[0].pBufferInfo=&buffers[0];
    writes[1].dstBinding=4;writes[1].descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;writes[1].pBufferInfo=&buffers[1];
    writes[2].dstBinding=32;writes[2].descriptorType=VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;writes[2].pImageInfo=&images[0];
    writes[3].dstBinding=33;writes[3].descriptorType=VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;writes[3].pImageInfo=&images[1];
    writes[4].dstBinding=64;writes[4].descriptorType=VK_DESCRIPTOR_TYPE_SAMPLER;writes[4].pImageInfo=&images[2];
    vkUpdateDescriptorSets(context_.device(),5,writes,0,nullptr);
    vkCmdBindPipeline(commands,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline(format,blend));
    vkCmdBindDescriptorSets(commands,VK_PIPELINE_BIND_POINT_GRAPHICS,layout_,0,1,&set,0,nullptr);
    vkCmdBindVertexBuffers(commands,0,1,&vb,&vertexOffset);vkCmdDraw(commands,(uint32_t)count,1,0,0);
}
void DrawRenderer::shutdown()
{
    if(!context_.device())return;context_.wait_idle();auto device=context_.device();
    for(auto [key,pipeline]:pipelines_)vkDestroyPipeline(device,pipeline,nullptr);pipelines_.clear();
    for(auto &frame:frames_){for(auto &buffer:frame.chunks)context_.destroy_buffer(buffer);frame.chunks.clear();if(frame.pool)vkDestroyDescriptorPool(device,frame.pool,nullptr);frame.pool=VK_NULL_HANDLE;}
    if(sampler_)vkDestroySampler(device,sampler_,nullptr);sampler_=VK_NULL_HANDLE;
    if(layout_)vkDestroyPipelineLayout(device,layout_,nullptr);layout_=VK_NULL_HANDLE;
    if(descriptors_)vkDestroyDescriptorSetLayout(device,descriptors_,nullptr);descriptors_=VK_NULL_HANDLE;
    if(vertex_)vkDestroyShaderModule(device,vertex_,nullptr);vertex_=VK_NULL_HANDLE;
    if(fragment_)vkDestroyShaderModule(device,fragment_,nullptr);fragment_=VK_NULL_HANDLE;
}
}
