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
VkBlendFactor factor(pgl::gs::BlendFactor value)
{
    using F=pgl::gs::BlendFactor;
    switch(value){
    case F::Zero:return VK_BLEND_FACTOR_ZERO;
    case F::One:return VK_BLEND_FACTOR_ONE;
    case F::SrcC:return VK_BLEND_FACTOR_SRC1_ALPHA;
    case F::InvSrcC:return VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA;
    case F::DstAlpha:return VK_BLEND_FACTOR_DST_ALPHA;
    case F::InvDstAlpha:return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    case F::DstColor:return VK_BLEND_FACTOR_DST_COLOR;
    }
    throw std::runtime_error("Unknown GS blend factor");
}
VkBlendOp operation(pgl::gs::BlendOp value)
{
    using O=pgl::gs::BlendOp;
    switch(value){case O::Add:return VK_BLEND_OP_ADD;case O::Subtract:return VK_BLEND_OP_SUBTRACT;case O::RevSubtract:return VK_BLEND_OP_REVERSE_SUBTRACT;}
    throw std::runtime_error("Unknown GS blend operation");
}
VkCompareOp comparison(pgl::gs::Compare value)
{
    using C=pgl::gs::Compare;
    switch(value){
    case C::Never:return VK_COMPARE_OP_NEVER;case C::Always:return VK_COMPARE_OP_ALWAYS;
    case C::Less:return VK_COMPARE_OP_LESS;case C::LessEqual:return VK_COMPARE_OP_LESS_OR_EQUAL;
    case C::Equal:return VK_COMPARE_OP_EQUAL;case C::GreaterEqual:return VK_COMPARE_OP_GREATER_OR_EQUAL;
    case C::Greater:return VK_COMPARE_OP_GREATER;case C::NotEqual:return VK_COMPARE_OP_NOT_EQUAL;
    }
    throw std::runtime_error("Unknown GS comparison");
}
const char *effect_entry(Effect effect)
{
    switch(effect){
    case Effect::Present:return "ps_present";case Effect::Color:return "ps_pfx_color";
    case Effect::Plane:return "ps_plane";case Effect::Flare:return "ps_flare";case Effect::Fxaa:return "ps_fxaa";
    case Effect::Snapshot:return "ps_snapshot";
    default:throw std::runtime_error("Unknown Vulkan post-processing shader");
    }
}
}
DrawRenderer::~DrawRenderer(){shutdown();}
void DrawRenderer::init(const std::vector<uint32_t> &vertex,const std::vector<uint32_t> &fragment)
{
    auto device=context_.device();vertex_=module(device,vertex);fragment_=module(device,fragment);
    VkDescriptorSetLayoutBinding bindings[]={
        {0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,1,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_GEOMETRY_BIT,nullptr},
        {4,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
        {32,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
        {33,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
        {64,VK_DESCRIPTOR_TYPE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
        {96,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1,VK_SHADER_STAGE_VERTEX_BIT,nullptr},
        {97,VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT,nullptr},
        {98,VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT,nullptr},
        // The target's snapshot (34) and the target (35), read where they are attached.
        {34,VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
        {35,VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}};
    VkDescriptorSetLayoutCreateInfo descriptorInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};descriptorInfo.bindingCount=10;descriptorInfo.pBindings=bindings;
    check(vkCreateDescriptorSetLayout(device,&descriptorInfo,nullptr,&descriptors_),"create game descriptor layout");
    VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};layoutInfo.setLayoutCount=1;layoutInfo.pSetLayouts=&descriptors_;
    check(vkCreatePipelineLayout(device,&layoutInfo,nullptr,&layout_),"create game pipeline layout");
    for(auto &frame:frames_)frame.pools.push_back(descriptor_pool());
    // Nonmerged draws use constants for lighting and no part records. Bind
    // valid dummy views for the unused shader branches as Vulkan requires.
    dummy_=context_.create_buffer(256,VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    memset(dummy_.mapped,0,256);
    VkBufferViewCreateInfo view{VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};view.buffer=dummy_.buffer;view.range=256;
    view.format=VK_FORMAT_R32G32B32A32_UINT;check(vkCreateBufferView(device,&view,nullptr,&dummyUint_),"create part-record buffer view");
    view.format=VK_FORMAT_R32G32B32A32_SFLOAT;check(vkCreateBufferView(device,&view,nullptr,&dummyFloat_),"create lighting buffer view");
}
void DrawRenderer::init_vu1(const std::vector<uint32_t> &vertex,const std::vector<uint32_t> &geometry,
    const std::vector<uint32_t> &direct,const std::vector<uint32_t> &flat,const std::vector<uint32_t> &smooth)
{
    auto device=context_.device();vu1_=module(device,vertex);geometry_=module(device,geometry);
    direct_=module(device,direct);flat_=module(device,flat);
    if(!smooth.empty())smooth_=module(device,smooth);
}
void DrawRenderer::init_effects(const std::vector<uint32_t> &vertex,const std::map<Effect,std::vector<uint32_t>> &fragments)
{
    if(!full_)full_=module(context_.device(),vertex);
    for(const auto &[effect,code]:fragments)effects_[effect]=module(context_.device(),code);
}
void DrawRenderer::init_overlay(const std::vector<uint32_t> &vertex,const std::vector<uint32_t> &fragment)
{overlayVertex_=module(context_.device(),vertex);overlay_=module(context_.device(),fragment);}
void DrawRenderer::init_depth(const std::vector<uint32_t> &copy,const std::vector<uint32_t> &color)
{depthCopy_=module(context_.device(),copy);depthColor_=module(context_.device(),color);}
void DrawRenderer::init_feedback(const std::vector<uint32_t> &vertex,const std::vector<uint32_t> &fragment,
    const std::vector<uint32_t> &flat,const std::vector<uint32_t> &snapshot,const std::vector<uint32_t> &smooth)
{
    if(!full_)full_=module(context_.device(),vertex);
    feedback_=module(context_.device(),fragment);feedbackFlat_=module(context_.device(),flat);
    if(!smooth.empty())feedbackSmooth_=module(context_.device(),smooth);
    effects_[Effect::Snapshot]=snapshot_=module(context_.device(),snapshot);
}
void DrawRenderer::begin_frame()
{
    auto &frame=frames_[context_.frame_index()];
    drawDescriptors_.clear();
    for(auto pool:frame.pools)check(vkResetDescriptorPool(context_.device(),pool,0),"reset frame descriptors");
    frame.pool=frame.sets=frame.chunk=0;frame.offset=0;
}
VkDescriptorPool DrawRenderer::descriptor_pool()
{
    VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,8192},{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,12288},
        {VK_DESCRIPTOR_TYPE_SAMPLER,4096},{VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER,8192},{VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT,8192}};
    VkDescriptorPoolCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};info.maxSets=4096;info.poolSizeCount=5;info.pPoolSizes=sizes;
    VkDescriptorPool pool;check(vkCreateDescriptorPool(context_.device(),&info,nullptr,&pool),"create frame descriptor pool");return pool;
}
VkDescriptorSet DrawRenderer::descriptor_set()
{
    auto &frame=frames_[context_.frame_index()];
    if(frame.sets==4096){++frame.pool;frame.sets=0;}
    if(frame.pool==frame.pools.size())frame.pools.push_back(descriptor_pool());
    VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    allocate.descriptorPool=frame.pools[frame.pool];allocate.descriptorSetCount=1;allocate.pSetLayouts=&descriptors_;
    VkDescriptorSet set;check(vkAllocateDescriptorSets(context_.device(),&allocate,&set),"allocate draw descriptors");++frame.sets;return set;
}
DrawRenderer::Upload DrawRenderer::upload(size_t size,VkDeviceSize alignment)
{
    auto &frame=frames_[context_.frame_index()];
    auto aligned=(frame.offset+alignment-1)&~(alignment-1);
    // Dynamic uniform offsets are 32-bit even when a large texture upload
    // required a bigger staging chunk.
    while(frame.chunk<frame.chunks.size() && (aligned>UINT32_MAX || aligned+size>frame.chunks[frame.chunk].size)){
        ++frame.chunk;frame.offset=aligned=0;
    }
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
    image_barrier(commands,image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy copy{};copy.bufferOffset=data.offset;copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={image.extent.width,image.extent.height,1};
    vkCmdCopyBufferToImage(commands,data.buffer->buffer,image.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
    uploadedBytes_+=uint64_t(image.extent.width)*image.extent.height*4;
    image_barrier(commands,image,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}
VkSampler DrawRenderer::sampler(SamplerState state)
{
    unsigned key=state.linear|(state.repeatU<<1)|(state.repeatV<<2);
    auto found=samplers_.find(key);if(found!=samplers_.end())return found->second;
    VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    info.magFilter=info.minFilter=state.linear?VK_FILTER_LINEAR:VK_FILTER_NEAREST;
    info.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;
    info.addressModeU=state.repeatU?VK_SAMPLER_ADDRESS_MODE_REPEAT:VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeV=state.repeatV?VK_SAMPLER_ADDRESS_MODE_REPEAT:VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkSampler result;check(vkCreateSampler(context_.device(),&info,nullptr,&result),"create GS sampler");
    samplers_[key]=result;return result;
}
VkPipeline DrawRenderer::pipeline(const PipelineState &state)
{
    uint32_t blendKey=(unsigned)state.blend.enable|((unsigned)state.blend.src<<1)|((unsigned)state.blend.dst<<5)|
        ((unsigned)state.blend.op<<9)|((unsigned)state.writeMask<<12);
    uint32_t depthKey=(unsigned)state.depthTest|((unsigned)state.depthWrite<<1)|((unsigned)state.depthFunc<<2);
    uint32_t vertexKey=state.model|(state.clip<<1)|(state.flat<<2)|(state.cull<<3)|((unsigned)state.effect<<8)|
        (state.half<<16)|(state.overlay<<17)|(state.depthFrame<<18)|(state.depthColor<<19)|
        (state.snapshotAttached<<20)|(state.feedback<<21);
    PipelineKey key{state.colorFormat,state.depthFormat,blendKey,depthKey,vertexKey};
    auto found=pipelines_.find(key);if(found!=pipelines_.end())return found->second;
    if(state.model && (!vu1_ || !geometry_ || !direct_ || !flat_))throw std::runtime_error("VU1 shaders have not been initialized");
    bool full=state.effect!=Effect::None;
    if(full && (!full_ || effects_.find(state.effect)==effects_.end()))throw std::runtime_error("Post-processing shader has not been initialized");
    VkPipelineShaderStageCreateInfo stages[3]{};
    for(auto &stage:stages)stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT;stages[0].module=state.model?(state.clip?vu1_:direct_):vertex_;
    stages[0].pName=state.model?(state.clip?"vs_vu1":"vs_vu1_direct"):"vs_gs";
    stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;stages[1].module=state.flat?flat_:fragment_;stages[1].pName=state.flat?"ps_main_flat":"ps_main";
    // Smooth-shaded models have a pixel shader of their own: the same pixels
    // with the clipper's geometry stage (clip) and without it.
    if(state.model && !state.flat && smooth_){stages[1].module=smooth_;stages[1].pName="ps_model";}
    if(state.feedback){
        if(!feedback_ready() || !state.snapshotAttached)throw std::runtime_error("Destination read needs the attached snapshot and its shaders");
        stages[1].module=state.flat?feedbackFlat_:feedback_;stages[1].pName=state.flat?"ps_main_flat_fb":"ps_main_fb";
        if(state.model && !state.flat && feedbackSmooth_){stages[1].module=feedbackSmooth_;stages[1].pName="ps_model_fb";}
    }
    if(state.model && !state.clip && !state.flat && (!smooth_ || (state.feedback && !feedbackSmooth_)))
        throw std::runtime_error("A model drawn without the clipper needs the models' pixel shader");
    if(state.effect==Effect::Snapshot && !state.snapshotAttached)throw std::runtime_error("The snapshot copy needs the snapshot attached");
    stages[2].stage=VK_SHADER_STAGE_GEOMETRY_BIT;stages[2].module=geometry_;stages[2].pName="gs_vu1";
    if(full){stages[0].module=full_;stages[0].pName="vs_full";stages[1].module=effects_.at(state.effect);stages[1].pName=effect_entry(state.effect);}
    if(state.overlay){
        if(!overlay_ || !overlayVertex_)throw std::runtime_error("Overlay shader has not been initialized");
        stages[0].module=overlayVertex_;stages[0].pName="main";
        stages[1].module=overlay_;stages[1].pName="main";
    }
    if(state.depthFrame){
        stages[1].module=state.depthColor?depthColor_:depthCopy_;
        if(!stages[1].module)throw std::runtime_error("Depth framebuffer shaders have not been initialized");
        stages[1].pName=state.depthColor?"ps_depth_color":"ps_depth_copy";
    }
    VkVertexInputBindingDescription bindings[]={{0,sizeof(pglr::GsVtx),VK_VERTEX_INPUT_RATE_VERTEX},
        {1,sizeof(pglr::Vu1Inst)+sizeof(uint32_t),VK_VERTEX_INPUT_RATE_INSTANCE}};
    VkVertexInputAttributeDescription gsAttributes[]={
        {0,0,VK_FORMAT_R32G32B32A32_SFLOAT,0},{1,0,VK_FORMAT_R32G32_SFLOAT,16},
        {2,0,VK_FORMAT_R8G8B8A8_UINT,24},{3,0,VK_FORMAT_R32_SFLOAT,28},{4,0,VK_FORMAT_R32G32B32A32_SFLOAT,32}};
    VkVertexInputAttributeDescription modelAttributes[]={
        {0,0,VK_FORMAT_R32G32B32_SFLOAT,0},{1,0,VK_FORMAT_R32G32B32_SFLOAT,12},
        {2,0,VK_FORMAT_R32G32B32_SFLOAT,24},{3,0,VK_FORMAT_R32G32B32_SFLOAT,36},
        {4,0,VK_FORMAT_R32G32_SFLOAT,48},{5,0,VK_FORMAT_R32G32_SFLOAT,56},
        {6,0,VK_FORMAT_R8G8B8A8_UINT,64},{7,0,VK_FORMAT_R8G8B8A8_UINT,68},
        {8,1,VK_FORMAT_R32G32B32A32_SFLOAT,0},{9,1,VK_FORMAT_R32G32B32A32_SFLOAT,16},
        {10,1,VK_FORMAT_R32G32B32A32_SFLOAT,32},{11,1,VK_FORMAT_R32G32B32A32_SFLOAT,48},
        {12,1,VK_FORMAT_R32_UINT,64}};
    VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    input.vertexBindingDescriptionCount=state.model?2:1;input.pVertexBindingDescriptions=bindings;
    input.vertexAttributeDescriptionCount=state.model?13:5;input.pVertexAttributeDescriptions=state.model?modelAttributes:gsAttributes;
    if(state.model)bindings[0].stride=sizeof(gt3vif::Vertex);
    if(full)input.vertexBindingDescriptionCount=input.vertexAttributeDescriptionCount=0;
    VkVertexInputAttributeDescription overlayAttributes[]={{0,0,VK_FORMAT_R32G32_SFLOAT,0},{1,0,VK_FORMAT_R8G8B8A8_UNORM,8}};
    if(state.overlay){bindings[0].stride=sizeof(OverlayVertex);input.vertexBindingDescriptionCount=1;
        input.vertexAttributeDescriptionCount=2;input.pVertexAttributeDescriptions=overlayAttributes;}
    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};assembly.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};viewport.viewportCount=viewport.scissorCount=1;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};raster.polygonMode=VK_POLYGON_MODE_FILL;raster.cullMode=state.cull;raster.lineWidth=1;
    raster.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;
    VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};samples.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState attachment{};attachment.colorWriteMask=state.writeMask;attachment.blendEnable=state.blend.enable;
    attachment.srcColorBlendFactor=factor(state.blend.src);attachment.dstColorBlendFactor=factor(state.blend.dst);attachment.colorBlendOp=operation(state.blend.op);
    attachment.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE;attachment.dstAlphaBlendFactor=VK_BLEND_FACTOR_ZERO;attachment.alphaBlendOp=VK_BLEND_OP_ADD;
    if(state.half){attachment.blendEnable=VK_TRUE;attachment.srcColorBlendFactor=VK_BLEND_FACTOR_CONSTANT_ALPHA;
        attachment.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA;}
    if(state.overlay){attachment.blendEnable=VK_TRUE;attachment.srcColorBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;
        attachment.dstColorBlendFactor=attachment.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;}
    // The snapshot beside the target is written by the snapshot copy alone.
    VkPipelineColorBlendAttachmentState attachments[2]{attachment,{}};
    if(state.effect==Effect::Snapshot){
        attachments[0]={};attachments[1].colorWriteMask=VK_COLOR_COMPONENT_R_BIT|VK_COLOR_COMPONENT_G_BIT|VK_COLOR_COMPONENT_B_BIT|VK_COLOR_COMPONENT_A_BIT;
    }
    VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blend.attachmentCount=state.snapshotAttached?2:1;blend.pAttachments=attachments;
    if(state.depthFrame)blend.attachmentCount=0;
    for(auto &v:blend.blendConstants)v=0.5f;
    VkDynamicState dynamic[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamics{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};dynamics.dynamicStateCount=2;dynamics.pDynamicStates=dynamic;
    VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    depth.depthTestEnable=state.depthTest||state.depthWrite;depth.depthWriteEnable=state.depthWrite;
    depth.depthCompareOp=state.depthTest?comparison(state.depthFunc):VK_COMPARE_OP_ALWAYS;
    const VkFormat colorFormats[2]{state.colorFormat,state.colorFormat};
    VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rendering.colorAttachmentCount=state.snapshotAttached?2:1;rendering.pColorAttachmentFormats=colorFormats;
    if(state.depthFrame)rendering.colorAttachmentCount=0;
    rendering.depthAttachmentFormat=state.depthFormat;
    VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};info.pNext=&rendering;info.stageCount=state.model&&state.clip?3:2;info.pStages=stages;
    info.pVertexInputState=&input;info.pInputAssemblyState=&assembly;info.pViewportState=&viewport;info.pRasterizationState=&raster;
    info.pMultisampleState=&samples;info.pColorBlendState=&blend;info.pDepthStencilState=&depth;info.pDynamicState=&dynamics;info.layout=layout_;
    VkPipeline result;check(vkCreateGraphicsPipelines(context_.device(),VK_NULL_HANDLE,1,&info,nullptr,&result),"create GS Vulkan pipeline");
    pipelines_[key]=result;return result;
}
void DrawRenderer::draw_gs(VkCommandBuffer commands,VkFormat format,const pglr::GsVtx *vertices,size_t count,
    const pglr::CbGs &vs,const pglr::CbPs &ps,const Image &texture,bool blend)
{
    PipelineState state;state.colorFormat=format;state.blend.enable=blend;
    state.blend.src=pgl::gs::BlendFactor::SrcC;state.blend.dst=pgl::gs::BlendFactor::InvSrcC;
    draw_gs(commands,state,vertices,count,vs,ps,texture);
}
void DrawRenderer::draw_gs(VkCommandBuffer commands,const PipelineState &state,const pglr::GsVtx *vertices,size_t count,
    const pglr::CbGs &vs,const pglr::CbPs &ps,const Image &texture,const Image *destination,SamplerState samplerState)
{
    record(commands,state,vertices,count*sizeof(*vertices),count,&vs,sizeof(vs),&ps,sizeof(ps),texture,destination,samplerState);
}
void DrawRenderer::draw_vu1(VkCommandBuffer commands,const PipelineState &state,const gt3vif::Vertex *vertices,size_t vertexCount,
    const uint32_t *indices,size_t indexCount,const pglr::CbVu1 &vs,const pglr::Vu1Inst &instance,
    const pglr::CbPs &ps,const Image &texture,const Image *destination,SamplerState samplerState,const Image *flare)
{
    if(!indexCount)return;
    auto modelState=state;modelState.model=true;
    record(commands,modelState,vertices,vertexCount*sizeof(*vertices),vertexCount,&vs,sizeof(vs),&ps,sizeof(ps),
        texture,destination,samplerState,&instance,indices,indexCount,flare);
}
void DrawRenderer::draw_effect(VkCommandBuffer commands,Effect effect,PipelineState state,const void *constants,size_t bytes,
    const Image &source,const Image *auxiliary,SamplerState samplerState)
{
    state.effect=effect;state.model=false;state.flat=false;
    const uint32_t dummy[4]{};
    record(commands,state,nullptr,0,3,dummy,sizeof(dummy),constants,bytes,source,auxiliary,samplerState);
}
void DrawRenderer::draw_snapshot(VkCommandBuffer commands,PipelineState state,const Image &target,const Image &dummyImage)
{
    const uint32_t dummy[4]{};
    state.effect=Effect::Snapshot;state.model=false;state.flat=false;state.feedback=false;state.snapshotAttached=true;
    state.blend={};state.depthTest=state.depthWrite=false;state.cull=VK_CULL_MODE_NONE;
    record(commands,state,nullptr,0,3,dummy,sizeof(dummy),dummy,sizeof(dummy),dummyImage,&target,{});
}
void DrawRenderer::draw_overlay(VkCommandBuffer commands,VkFormat format,const OverlayVertex *vertices,size_t count,const Image &dummyImage)
{
    const uint32_t dummy[4]{};PipelineState state;state.colorFormat=format;state.overlay=true;
    record(commands,state,vertices,count*sizeof(*vertices),count,dummy,sizeof(dummy),dummy,sizeof(dummy),dummyImage,nullptr,{});
}
VkDescriptorSet DrawRenderer::draw_descriptors(const DescriptorKey &key)
{
    auto [entry,inserted]=drawDescriptors_.try_emplace(key,VK_NULL_HANDLE);
    if(!inserted)return entry->second;
    const auto &[vs,vsBytes,ps,psBytes,texture,destination,vertexTexture,sampler,snapshotInput,targetInput]=key;
    const VkDescriptorBufferInfo buffers[2]={{vs,0,vsBytes},{ps,0,psBytes}};
    const VkDescriptorImageInfo images[3]={{VK_NULL_HANDLE,texture,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
        {VK_NULL_HANDLE,destination,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{sampler,VK_NULL_HANDLE,VK_IMAGE_LAYOUT_UNDEFINED}};
    const VkDescriptorImageInfo vertexImage{VK_NULL_HANDLE,vertexTexture,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorSet set=descriptor_set();
    const VkDescriptorImageInfo inputs[2]={{VK_NULL_HANDLE,snapshotInput,VK_IMAGE_LAYOUT_RENDERING_LOCAL_READ},
        {VK_NULL_HANDLE,targetInput,VK_IMAGE_LAYOUT_RENDERING_LOCAL_READ}};
    VkWriteDescriptorSet writes[10]{};
    for(auto &write:writes){write.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;write.dstSet=set;write.descriptorCount=1;}
    writes[0].dstBinding=0;writes[0].descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;writes[0].pBufferInfo=&buffers[0];
    writes[1].dstBinding=4;writes[1].descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;writes[1].pBufferInfo=&buffers[1];
    writes[2].dstBinding=32;writes[2].descriptorType=VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;writes[2].pImageInfo=&images[0];
    writes[3].dstBinding=33;writes[3].descriptorType=VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;writes[3].pImageInfo=&images[1];
    writes[4].dstBinding=64;writes[4].descriptorType=VK_DESCRIPTOR_TYPE_SAMPLER;writes[4].pImageInfo=&images[2];
    writes[5].dstBinding=96;writes[5].descriptorType=VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;writes[5].pImageInfo=&vertexImage;
    writes[6].dstBinding=97;writes[6].descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;writes[6].pTexelBufferView=&dummyUint_;
    writes[7].dstBinding=98;writes[7].descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;writes[7].pTexelBufferView=&dummyFloat_;
    // Only a shader that reads an attachment needs its descriptor.
    uint32_t count=8;
    if(snapshotInput){writes[count].dstBinding=34;writes[count].descriptorType=VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT;writes[count++].pImageInfo=&inputs[0];}
    if(targetInput){writes[count].dstBinding=35;writes[count].descriptorType=VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT;writes[count++].pImageInfo=&inputs[1];}
    vkUpdateDescriptorSets(context_.device(),count,writes,0,nullptr);
    entry->second=set;
    return set;
}
void DrawRenderer::record(VkCommandBuffer commands,const PipelineState &state,const void *vertices,size_t vertexBytes,
    size_t vertexCount,const void *constants,size_t constantBytes,const void *pixels,size_t pixelBytes,
    const Image &texture,const Image *destination,SamplerState samplerState,
    const pglr::Vu1Inst *instance,const uint32_t *indices,size_t indexCount,const Image *vertexTexture)
{
    if(!vertexCount)return;
    ++drawCalls_;
    auto alignment=context_.properties().limits.minUniformBufferOffsetAlignment;
    Upload vertexData{};if(vertexBytes){vertexData=upload(vertexBytes,4);memcpy(vertexData.data,vertices,vertexBytes);}
    // Copy handles/offsets before further uploads can grow the chunk vector.
    VkBuffer vb=vertexBytes?vertexData.buffer->buffer:VK_NULL_HANDLE;VkDeviceSize vertexOffset=vertexData.offset;
    auto vertexConstants=upload(constantBytes,alignment);memcpy(vertexConstants.data,constants,constantBytes);
    const VkBuffer vsBuffer=vertexConstants.buffer->buffer;
    struct GsPixelConstants {pglr::CbPs base;uint32_t regionU,regionV,linear,pad;} gsPixel{};
    if(state.effect==Effect::None && !state.overlay){
        memcpy(&gsPixel.base,pixels,sizeof(gsPixel.base));
        gsPixel.regionU=samplerState.regionU;gsPixel.regionV=samplerState.regionV;gsPixel.linear=samplerState.linear;
        pixels=&gsPixel;pixelBytes=sizeof(gsPixel);
    }
    auto pixelConstants=upload(pixelBytes,alignment);memcpy(pixelConstants.data,pixels,pixelBytes);
    const uint32_t offsets[]={static_cast<uint32_t>(vertexConstants.offset),static_cast<uint32_t>(pixelConstants.offset)};
    // The destination is a sampled copy, the attached snapshot (feedback) or,
    // for the snapshot copy itself, the target it reads.
    const bool snapshotCopy=state.effect==Effect::Snapshot;
    const bool sampledDestination=destination && !state.feedback && !snapshotCopy;
    VkDescriptorSet set=draw_descriptors({vsBuffer,constantBytes,pixelConstants.buffer->buffer,pixelBytes,
        texture.view,sampledDestination?destination->view:texture.view,vertexTexture?vertexTexture->view:texture.view,sampler(samplerState),
        destination && state.feedback?destination->view:VK_NULL_HANDLE,destination && snapshotCopy?destination->view:VK_NULL_HANDLE});
    vkCmdBindPipeline(commands,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline(state));
    vkCmdBindDescriptorSets(commands,VK_PIPELINE_BIND_POINT_GRAPHICS,layout_,0,1,&set,2,offsets);
    if(vertexBytes)vkCmdBindVertexBuffers(commands,0,1,&vb,&vertexOffset);
    if(instance){
        auto data=upload(sizeof(*instance)+sizeof(uint32_t),4);memcpy(data.data,instance,sizeof(*instance));
        memset((uint8_t *)data.data+sizeof(*instance),0,sizeof(uint32_t));
        auto buffer=data.buffer->buffer;auto offset=data.offset;
        vkCmdBindVertexBuffers(commands,1,1,&buffer,&offset);
    }
    if(indices){
        auto data=upload(indexCount*sizeof(uint32_t),4);memcpy(data.data,indices,indexCount*sizeof(uint32_t));
        vkCmdBindIndexBuffer(commands,data.buffer->buffer,data.offset,VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(commands,(uint32_t)indexCount,1,0,0,0);
    }else vkCmdDraw(commands,(uint32_t)vertexCount,1,0,0);
}
void DrawRenderer::shutdown()
{
    if(!context_.device())return;context_.wait_idle();auto device=context_.device();
    for(auto [key,pipeline]:pipelines_)vkDestroyPipeline(device,pipeline,nullptr);pipelines_.clear();
    for(auto &frame:frames_){
        for(auto &buffer:frame.chunks)context_.destroy_buffer(buffer);frame.chunks.clear();
        for(auto pool:frame.pools)vkDestroyDescriptorPool(device,pool,nullptr);frame.pools.clear();
        frame.pool=frame.sets=frame.chunk=0;frame.offset=0;
    }
    for(auto [key,sampler]:samplers_)vkDestroySampler(device,sampler,nullptr);samplers_.clear();
    if(dummyUint_)vkDestroyBufferView(device,dummyUint_,nullptr);dummyUint_=VK_NULL_HANDLE;
    if(dummyFloat_)vkDestroyBufferView(device,dummyFloat_,nullptr);dummyFloat_=VK_NULL_HANDLE;context_.destroy_buffer(dummy_);
    if(layout_)vkDestroyPipelineLayout(device,layout_,nullptr);layout_=VK_NULL_HANDLE;
    if(descriptors_)vkDestroyDescriptorSetLayout(device,descriptors_,nullptr);descriptors_=VK_NULL_HANDLE;
    if(vertex_)vkDestroyShaderModule(device,vertex_,nullptr);vertex_=VK_NULL_HANDLE;
    if(fragment_)vkDestroyShaderModule(device,fragment_,nullptr);fragment_=VK_NULL_HANDLE;
    for(auto shader:{vu1_,geometry_,direct_,flat_,smooth_})if(shader)vkDestroyShaderModule(device,shader,nullptr);
    vu1_=geometry_=direct_=flat_=smooth_=VK_NULL_HANDLE;
    for(auto shader:{feedback_,feedbackFlat_,feedbackSmooth_})if(shader)vkDestroyShaderModule(device,shader,nullptr);
    feedbackSmooth_=VK_NULL_HANDLE;
    feedback_=feedbackFlat_=snapshot_=VK_NULL_HANDLE; // the snapshot copy is among the effects
    if(full_)vkDestroyShaderModule(device,full_,nullptr);full_=VK_NULL_HANDLE;
    if(overlay_)vkDestroyShaderModule(device,overlay_,nullptr);overlay_=VK_NULL_HANDLE;
    if(overlayVertex_)vkDestroyShaderModule(device,overlayVertex_,nullptr);overlayVertex_=VK_NULL_HANDLE;
    if(depthCopy_)vkDestroyShaderModule(device,depthCopy_,nullptr);depthCopy_=VK_NULL_HANDLE;
    if(depthColor_)vkDestroyShaderModule(device,depthColor_,nullptr);depthColor_=VK_NULL_HANDLE;
    for(auto [effect,shader]:effects_)vkDestroyShaderModule(device,shader,nullptr);effects_.clear();
}
}
