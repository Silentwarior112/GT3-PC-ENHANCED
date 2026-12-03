#include "engine/pgl/vulkan/targets.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace gt3vk {
TargetStore::~TargetStore(){shutdown();}
void TargetStore::begin_frame()
{
    color_=depth_=nullptr;
    auto &retired=retired_[context_.frame_index()];
    for(auto &image:retired)context_.destroy_image(image);
    retired.clear();
    ++frame_;
    std::vector<uint32_t> expired;
    for(auto &[key,target]:targets_)if(target->freedAt && frame_-target->freedAt>=4)expired.push_back(target->base);
    for(auto base:expired)erase(base);
    for(auto entry=variants_.begin();entry!=variants_.end();){
        auto &target=*entry->second;
        if((target.freedAt && frame_-target.freedAt>=4) || frame_-target.lastUse>=120){
            defer(target.image);defer(target.copy);entry=variants_.erase(entry);++retiredCount_;
        }else ++entry;
    }
}
void TargetStore::defer(Image &image)
{
    if(image.image)retired_[context_.frame_index()].push_back(std::exchange(image,{}));
}
RenderTarget *TargetStore::find(uint32_t base,bool depth)
{
    auto found=targets_.find((base&0x3fff)|(depth?0x4000:0));
    if(found==targets_.end())return nullptr;
    found->second->freedAt=0;return found->second.get();
}
RenderTarget *TargetStore::peek(uint32_t base,bool depth)const
{
    auto found=targets_.find((base&0x3fff)|(depth?0x4000:0));return found==targets_.end()?nullptr:found->second.get();
}
RenderTarget &TargetStore::depth_texture_view(RenderTarget &active,uint32_t fbw,VkExtent2D textureSize)
{
    // TEX0 declares the GS pitch and rounds the logical dimensions up to powers
    // of two. The last attachment at this address may be a much smaller effect
    // buffer. Sample the matching scene without changing the bound variant.
    auto matches=[&](const RenderTarget &target){
        auto size=target.gsExtent;
        return target.gsFbw==fbw &&
               size.width<=textureSize.width && size.width*2>textureSize.width &&
               size.height<=textureSize.height && size.height*2>textureSize.height;
    };
    if(matches(active))return active;
    const uint32_t key=active.base|0x4000;
    RenderTarget *newest=nullptr;
    for(auto it=variants_.lower_bound({key,0,0});it!=variants_.end() && std::get<0>(it->first)==key;++it){
        auto &candidate=*it->second;
        if(!candidate.freedAt && matches(candidate) && (!newest || candidate.generation>newest->generation))
            newest=&candidate;
    }
    if(!newest)return active;
    newest->lastUse=frame_;
    return *newest;
}
RenderTarget &TargetStore::get(uint32_t base,VkExtent2D logical,bool depth,float detailX,float detailY)
{
    return acquire(base,logical,extent_for(logical,detailX,detailY),depth);
}
VkExtent2D TargetStore::extent_for(VkExtent2D logical,float detailX,float detailY)const
{
    unsigned fieldRows=scaled_ && logical.width>=512 && logical.height<=256?2:1;
    auto limit=context_.properties().limits.maxImageDimension2D;
    return {
        (uint32_t)std::clamp(std::ceil(logical.width*scaleX_*detailX-0.01f),1.0f,(float)limit),
        (uint32_t)std::clamp(std::ceil(logical.height*fieldRows*scaleY_*detailY-0.01f),1.0f,(float)limit)};
}
RenderTarget &TargetStore::get_native(uint32_t base,VkExtent2D extent,bool depth)
{
    return acquire(base,extent,extent,depth);
}
RenderTarget &TargetStore::acquire(uint32_t base,VkExtent2D logical,VkExtent2D extent,bool depth)
{
    if(!extent.width || !extent.height)throw std::runtime_error("A GS target must have a nonzero size");
    auto &target=targets_[(base&0x3fff)|(depth?0x4000:0)];
    if(target && (depth || target->retainSizes) && target->image.image &&
        (target->image.extent.width!=extent.width || target->image.extent.height!=extent.height)){
        end_rendering();
        DepthKey previous{(base&0x3fff)|(depth?0x4000:0),target->image.extent.width,target->image.extent.height};
        DepthKey requested{(base&0x3fff)|(depth?0x4000:0),extent.width,extent.height};
        variants_.emplace(previous,std::move(target));
        auto found=variants_.find(requested);
        if(found!=variants_.end()){
            target=std::move(found->second);variants_.erase(found);target->ownershipDirty=3;
        }
    }
    if(!target){target=std::make_unique<RenderTarget>();target->base=base&0x3fff;target->gsPsm=depth?0x30:0;}
    target->freedAt=0;
    target->lastUse=frame_;
    target->gsExtent=logical;
    target->gsFbw=(logical.width+63)/64;
    if(target->image.extent.width!=extent.width || target->image.extent.height!=extent.height){
        // End a scope before replacing any of its attachments.
        end_rendering();
        Image replacement=context_.create_image(extent,depth?VK_FORMAT_D32_SFLOAT:VK_FORMAT_R8G8B8A8_UNORM,
            VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|
            (depth?VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT:VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT),
            depth?VK_IMAGE_ASPECT_DEPTH_BIT:VK_IMAGE_ASPECT_COLOR_BIT);
        if(target->image.image)++retiredCount_;
        defer(target->image);defer(target->copy);target->image=replacement;++created_;
        target->initialized=false;target->dirty={};target->copyGeneration=0;written(*target);
        target->ownershipDirty=3;
    }
    return *target;
}
RenderTarget &TargetStore::promote(RenderTarget &source)
{
    auto &low=read(source);
    bool depth=low.aspect==VK_IMAGE_ASPECT_DEPTH_BIT;
    source.retainSizes=true;
    image_barrier(context_.commands(),low,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    auto &target=get(source.base,source.gsExtent,depth);
    if(&target==&source)return source;
    target.retainSizes=true;target.gsPsm=source.gsPsm;target.gsFbw=source.gsFbw;
    image_barrier(context_.commands(),target.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageBlit copy{};
    copy.srcSubresource=copy.dstSubresource={low.aspect,0,0,1};
    copy.srcOffsets[1]={(int)low.extent.width,(int)low.extent.height,1};
    copy.dstOffsets[1]={(int)target.image.extent.width,(int)target.image.extent.height,1};
    vkCmdBlitImage(context_.commands(),low.image,low.layout,target.image.image,target.image.layout,1,&copy,VK_FILTER_NEAREST);
    target.initialized=true;written(target);
    return target;
}
void TargetStore::erase(uint32_t base)
{
    for(bool depth:{false,true}){
        auto key=(base&0x3fff)|(depth?0x4000:0);
        auto found=targets_.find(key);if(found==targets_.end())continue;
        end_rendering();defer(found->second->image);defer(found->second->copy);targets_.erase(found);++retiredCount_;
    }
    for(auto entry=variants_.begin();entry!=variants_.end();){
        if(entry->second->base==(base&0x3fff)){
            end_rendering();defer(entry->second->image);defer(entry->second->copy);
            entry=variants_.erase(entry);++retiredCount_;
        }else ++entry;
    }
}
void TargetStore::mark_freed(uint32_t base)
{
    for(bool depth:{false,true}){auto found=targets_.find((base&0x3fff)|(depth?0x4000:0));if(found!=targets_.end())found->second->freedAt=frame_;}
    for(auto &[key,target]:variants_)if(target->base==(base&0x3fff))target->freedAt=frame_;
}
void TargetStore::stats(int *alive,unsigned *created,unsigned *retired)const
{
    if(alive)*alive=(int)(targets_.size()+variants_.size());if(created)*created=created_;if(retired)*retired=retiredCount_;
}
void TargetStore::initialize(RenderTarget &target)
{
    if(target.initialized)return;
    auto &image=target.image;auto commands=context_.commands();
    image_barrier(commands,image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageSubresourceRange range{image.aspect,0,1,0,1};
    if(image.aspect&VK_IMAGE_ASPECT_DEPTH_BIT){
        // GS depth grows towards the camera; zero is the far plane.
        VkClearDepthStencilValue clear{0,0};
        vkCmdClearDepthStencilImage(commands,image.image,image.layout,&clear,1,&range);
    }else{
        VkClearColorValue clear{};vkCmdClearColorImage(commands,image.image,image.layout,&clear,1,&range);
    }
    target.initialized=true;
}
void TargetStore::bind(RenderTarget &color,RenderTarget *depth)
{
    if(color_==&color && depth_==depth)return;
    end_rendering();
    if(depth && (depth->image.extent.width!=color.image.extent.width || depth->image.extent.height!=color.image.extent.height))
        throw std::runtime_error("GS color and depth attachments must have the same size");
    initialize(color);if(depth)initialize(*depth);
    image_barrier(context_.commands(),color.image,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    if(depth)image_barrier(context_.commands(),depth->image,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
    VkRenderingAttachmentInfo colorInfo{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    colorInfo.imageView=color.image.view;colorInfo.imageLayout=color.image.layout;
    colorInfo.loadOp=VK_ATTACHMENT_LOAD_OP_LOAD;colorInfo.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingAttachmentInfo depthInfo{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    if(depth){depthInfo.imageView=depth->image.view;depthInfo.imageLayout=depth->image.layout;
        depthInfo.loadOp=VK_ATTACHMENT_LOAD_OP_LOAD;depthInfo.storeOp=VK_ATTACHMENT_STORE_OP_STORE;}
    VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};info.renderArea.extent=color.image.extent;info.layerCount=1;
    info.colorAttachmentCount=1;info.pColorAttachments=&colorInfo;if(depth)info.pDepthAttachment=&depthInfo;
    vkCmdBeginRendering(context_.commands(),&info);color_=&color;depth_=depth;
}
void TargetStore::end_rendering()
{
    if(color_ || depth_){vkCmdEndRendering(context_.commands());color_=depth_=nullptr;}
}
void TargetStore::bind_depth(RenderTarget &depth)
{
    if(!color_ && depth_==&depth)return;
    end_rendering();initialize(depth);
    image_barrier(context_.commands(),depth.image,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
    VkRenderingAttachmentInfo attachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    attachment.imageView=depth.image.view;attachment.imageLayout=depth.image.layout;
    attachment.loadOp=VK_ATTACHMENT_LOAD_OP_LOAD;attachment.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};info.renderArea.extent=depth.image.extent;info.layerCount=1;info.pDepthAttachment=&attachment;
    vkCmdBeginRendering(context_.commands(),&info);depth_=&depth;
}
const Image &TargetStore::sample_direct(RenderTarget &target)
{
    if(target.image.layout!=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL){
        end_rendering();
        initialize(target);
        image_barrier(context_.commands(),target.image,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    return target.image;
}
namespace {
int right(VkRect2D r){return r.offset.x+(int)r.extent.width;}
int bottom(VkRect2D r){return r.offset.y+(int)r.extent.height;}
VkRect2D rectangle(int x,int y,int r,int b){
    return {{x,y},{(unsigned)std::max(0,r-x),(unsigned)std::max(0,b-y)}};
}
}
void TargetStore::written(RenderTarget &target,uint8_t channels,const VkRect2D *area)
{
    VkRect2D r=area?*area:VkRect2D{{0,0},target.image.extent};
    if(!r.extent.width || !r.extent.height)return;
    target.generation=++generation_;
    if(channels&8)target.alphaGeneration=target.generation;
    auto d=target.dirty;
    target.dirty=d.extent.width?rectangle(std::min(d.offset.x,r.offset.x),std::min(d.offset.y,r.offset.y),
                             std::max(right(d),right(r)),std::max(bottom(d),bottom(r))):r;
}
const Image &TargetStore::sample(RenderTarget &target,bool alphaOnly,const VkRect2D *area)
{
    if(target.copyGeneration==target.generation || (alphaOnly && target.copyAlphaGeneration==target.alphaGeneration))return target.copy;
    auto dirty=target.dirty,copy=dirty;
    // Allocate and populate the first snapshot in full. Later reads need
    // only pixels touched by both an intervening write and the current draw.
    if(!target.copy.image)copy=dirty={{0,0},target.image.extent};
    else if(area)copy=rectangle(std::max(dirty.offset.x,area->offset.x),std::max(dirty.offset.y,area->offset.y),
                                std::min(right(dirty),right(*area)),std::min(bottom(dirty),bottom(*area)));
    if(copy.extent.width && copy.extent.height){
        copy_into(target,target.copy,copy);
        if(copy.extent.width==dirty.extent.width && copy.extent.height==dirty.extent.height){
            target.copyGeneration=target.generation;target.copyAlphaGeneration=target.alphaGeneration;target.dirty={};
        }
    }
    return target.copy;
}
Image TargetStore::snapshot(RenderTarget &target)
{
    Image result;
    try{copy_into(target,result,{{0,0},target.image.extent});}catch(...){defer(result);throw;}
    return result;
}
void TargetStore::copy_into(RenderTarget &target,Image &copy,VkRect2D area)
{
    end_rendering();initialize(target);
    if(!copy.image)copy=context_.create_image(target.image.extent,target.image.format,
        VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,target.image.aspect);
    auto commands=context_.commands();
    image_barrier(commands,target.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    image_barrier(commands,copy,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageCopy region{};region.srcSubresource=region.dstSubresource={target.image.aspect,0,0,1};
    region.srcOffset=region.dstOffset={area.offset.x,area.offset.y,0};
    region.extent={area.extent.width,area.extent.height,1};
    vkCmdCopyImage(commands,target.image.image,target.image.layout,copy.image,copy.layout,1,&region);
    image_barrier(commands,copy,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}
void TargetStore::shutdown()
{
    if(!context_.device())return;
    context_.wait_idle();
    for(auto &[key,target]:targets_){context_.destroy_image(target->copy);context_.destroy_image(target->image);}
    targets_.clear();
    for(auto &[key,target]:variants_){context_.destroy_image(target->copy);context_.destroy_image(target->image);}
    variants_.clear();
    for(auto &slot:retired_){for(auto &image:slot)context_.destroy_image(image);slot.clear();}
    color_=depth_=nullptr;
}
}
