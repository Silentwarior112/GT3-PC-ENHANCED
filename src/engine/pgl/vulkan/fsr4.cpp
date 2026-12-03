#include "engine/pgl/vulkan/fsr4.h"
#include "ffx_vk_linux.h"
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <set>
#include <stdexcept>

namespace gt3vk {
namespace {
using Clock=std::chrono::steady_clock;
bool same(VkExtent2D a,VkExtent2D b){return a.width==b.width && a.height==b.height;}
FfxApiResource resource(Image &image,bool writable=false)
{
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType=VK_IMAGE_TYPE_2D;ci.format=image.format;
    ci.extent={image.extent.width,image.extent.height,1};ci.arrayLayers=1;ci.mipLevels=1;
    ci.usage=writable?VK_IMAGE_USAGE_STORAGE_BIT:VK_IMAGE_USAGE_SAMPLED_BIT;
    return ffxApiGetResourceVK((void *)image.image,ffxApiGetImageResourceDescriptionVK(image.image,ci,0),
        writable?FFX_API_RESOURCE_STATE_UNORDERED_ACCESS:FFX_API_RESOURCE_STATE_COMPUTE_READ);
}
void require(ffxReturnCode_t result,const char *operation)
{
    if(result!=FFX_API_RETURN_OK)throw std::runtime_error(std::string(operation)+" returned "+std::to_string(result));
}
}
struct Fsr4::State {
    Context &vk;
    std::string directory;
    std::vector<uint32_t> shader;
    bool probed=false,enabled=false;
    uint64_t versionId=0,lastSequence=0;
    ffxContext provider=nullptr;
    Image output,motion,reactive,history;
    VkPipelineLayout layout{};
    VkDescriptorSetLayout set{};
    VkPipeline pipeline{};
    VkSampler sampler{};
    glm::dmat4 lastVP{1};
    FsrCamera lastCamera{};
    Clock::time_point lastTime{};
    std::filesystem::path traceDirectory;
    std::ofstream trace;
    std::set<unsigned> samples;
    unsigned traceFrame=0;
    bool debugView=false;
    State(Context &context,std::string dir,const std::vector<uint32_t> &code)
        :vk(context),directory(std::move(dir)),shader(code){
        if(const char *value=std::getenv("GT3PC_FSR_DEBUG_VIEW"))debugView=std::atoi(value)!=0;
        if(const char *path=std::getenv("GT3PC_FSR_CAMERA_TRACE");path && *path){
            traceDirectory=path;
            std::ifstream requested(traceDirectory/"samples.txt");
            unsigned frame;
            while(requested>>frame)samples.insert(frame);
            trace.open(traceDirectory/"camera.tsv");
            if(!trace)throw std::runtime_error("cannot open FSR camera trace");
            trace<<std::setprecision(12);
        }
    }
    void record_inputs(Image &color,Image &depth,const FsrCamera &camera,bool reset,uint64_t sequence){
        ++traceFrame;
        trace<<traceFrame<<' '<<sequence<<' '<<camera.cut<<' '<<reset<<' '
             <<motion.extent.width<<' '<<motion.extent.height<<' '<<camera.jitter[0]<<' '<<camera.jitter[1];
        for(float x:camera.view)trace<<' '<<x;
        for(float x:camera.projection)trace<<' '<<x;
        trace<<' '<<camera.depthViewport[0]<<' '<<camera.depthViewport[1]<<std::endl;
        if(!samples.count(traceFrame))return;
        auto save=[&](Image &image,const char *suffix){
            auto layout=image.layout;
            auto bytes=vk.read_image(image,{{0,0},image.extent});
            image_barrier(vk.commands(),image,layout);
            std::ofstream file(traceDirectory/(std::to_string(traceFrame)+suffix),std::ios::binary);
            file.write(reinterpret_cast<const char *>(bytes.data()),bytes.size());
            if(!file)throw std::runtime_error("cannot write FSR camera sample");
        };
        save(color,".rgba");save(depth,".depth");save(motion,".motion");
    }
    void release(){
        if(provider){ffxDestroyContext(&provider,nullptr);provider=nullptr;}
        for(auto *image:{&output,&motion,&reactive,&history})vk.destroy_image(*image);
        lastSequence=0;
    }
    ~State(){
        vk.wait_idle();release();
        vkDestroyPipeline(vk.device(),pipeline,nullptr);
        vkDestroyPipelineLayout(vk.device(),layout,nullptr);
        vkDestroyDescriptorSetLayout(vk.device(),set,nullptr);
        vkDestroySampler(vk.device(),sampler,nullptr);
    }
    void create_motion_pipeline(){
        std::array<VkDescriptorSetLayoutBinding,5> bindings{};
        for(unsigned i=0;i<bindings.size();++i)
            bindings[i]={i,i<3?VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
        VkDescriptorSetLayoutCreateInfo desc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        desc.flags=VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT;desc.bindingCount=bindings.size();desc.pBindings=bindings.data();
        check(vkCreateDescriptorSetLayout(vk.device(),&desc,nullptr,&set),"FSR motion descriptor layout");
        VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,92};
        VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        li.setLayoutCount=1;li.pSetLayouts=&set;li.pushConstantRangeCount=1;li.pPushConstantRanges=&range;
        check(vkCreatePipelineLayout(vk.device(),&li,nullptr,&layout),"FSR motion pipeline layout");
        VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        // Nearest is supported for the D32 input on every eligible device.
        check(vkCreateSampler(vk.device(),&si,nullptr,&sampler),"FSR motion sampler");
        VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};mi.codeSize=shader.size()*4;mi.pCode=shader.data();
        VkShaderModule module;check(vkCreateShaderModule(vk.device(),&mi,nullptr,&module),"FSR motion shader");
        VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        ci.layout=layout;ci.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        ci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;ci.stage.module=module;ci.stage.pName="main";
        auto result=vkCreateComputePipelines(vk.device(),VK_NULL_HANDLE,1,&ci,nullptr,&pipeline);
        vkDestroyShaderModule(vk.device(),module,nullptr);check(result,"FSR motion pipeline");
    }
    void resize(VkExtent2D input,VkExtent2D size){
        if(provider && same(input,motion.extent) && same(size,output.extent))return;
        if(provider){vk.submit_and_wait();release();}
        ffxCreateContextDescUpscaleVersion version{};version.header.type=FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE_VERSION;version.version=FFX_UPSCALER_VERSION;
        ffxOverrideVersion select{};select.header={FFX_API_DESC_TYPE_OVERRIDE_VERSION,&version.header};select.versionId=versionId;
        ffxCreateBackendVKDesc backend{};backend.header={FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK,&select.header};
        backend.deviceContext={vk.device(),vk.physical_device(),vkGetDeviceProcAddr};
        ffxCreateContextDescUpscale up{};up.header={FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE,&backend.header};
        up.maxRenderSize={input.width,input.height};up.maxUpscaleSize={size.width,size.height};
        up.flags=FFX_UPSCALE_ENABLE_AUTO_EXPOSURE|FFX_UPSCALE_ENABLE_DEPTH_INVERTED|FFX_UPSCALE_ENABLE_NON_LINEAR_COLORSPACE;
        if(debugView)up.flags|=FFX_UPSCALE_ENABLE_DEBUG_VISUALIZATION;
        const char *checkInputs=std::getenv("GT3PC_FSR_CHECK");
        if(debugView || !traceDirectory.empty() || (checkInputs && std::atoi(checkInputs))){
            up.flags|=FFX_UPSCALE_ENABLE_DEBUG_CHECKING;
            up.fpMessage=[](uint32_t type,const wchar_t *message){
                std::fprintf(stderr,"FSR input checker [%u]: %ls\n",type,message);
            };
            std::fprintf(stderr,"FSR input checker enabled\n");
        }
        require(ffxCreateContext(&provider,&up.header,nullptr),"create FSR context");
        ffxQueryGetProviderVersion selected{};selected.header.type=FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION;
        require(ffxQuery(&provider,&selected.header),"check FSR version");
        if(selected.versionId!=versionId)throw std::runtime_error("unexpected upscaling provider");
        const auto usage=VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
        output=vk.create_image(size,VK_FORMAT_R8G8B8A8_UNORM,usage);
        motion=vk.create_image(input,VK_FORMAT_R16G16_SFLOAT,usage|(traceDirectory.empty()?0:VK_IMAGE_USAGE_TRANSFER_SRC_BIT));
        reactive=vk.create_image(input,VK_FORMAT_R8_UNORM,usage);
        history=vk.create_image(input,VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
        fprintf(stderr,"Vulkan FSR %s: %ux%u to %ux%u\n",selected.versionName,input.width,input.height,size.width,size.height);
    }
};

Fsr4::Fsr4(Context &vk,std::string dir,const std::vector<uint32_t> &code):state_(std::make_unique<State>(vk,std::move(dir),code)){}
Fsr4::~Fsr4()=default;
void Fsr4::disable(const char *reason)
{
    if(state_->enabled)
        fprintf(stderr,"Vulkan FSR 4.1.2 disabled: %s\n",reason);
    state_->enabled=false;
}
bool Fsr4::available(){
    auto &s=*state_;
    if(s.probed)return s.enabled;
    s.probed=true;
    try{
        if(!s.vk.fsr_features())throw std::runtime_error("GPU or enabled Vulkan features unavailable");
        if(ffxvkLoad(s.directory.c_str()))throw std::runtime_error(ffxvkError());
        VkDeviceContext device{s.vk.device(),s.vk.physical_device(),vkGetDeviceProcAddr};
        ffxQueryDescGetVersions query{};query.header.type=FFX_API_QUERY_DESC_TYPE_GET_VERSIONS;
        query.createDescType=FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;query.device=&device;
        uint64_t count=0;query.outputCount=&count;
        require(ffxQuery(nullptr,&query.header),"enumerate FSR providers");
        if(count && count<=256){
            std::vector<uint64_t> ids(count);std::vector<const char *> names(count);
            query.versionIds=ids.data();query.versionNames=names.data();require(ffxQuery(nullptr,&query.header),"query FSR versions");
            for(size_t i=0;i<std::min<size_t>(count,ids.size());++i)
                if(names[i] && strcmp(names[i],"4.1.2")==0)s.versionId=ids[i];
        }
        if(!s.versionId)throw std::runtime_error("4.1.2 provider unavailable");
        s.create_motion_pipeline();s.enabled=true;
    } catch(const std::exception &e){fprintf(stderr,"Vulkan FSR 4.1.2 disabled: %s\n",e.what());}
    return s.enabled;
}

const Image *Fsr4::dispatch(Image &color,Image &depth,VkExtent2D size,const FsrCamera &camera,uint64_t sequence)
{
    auto &s=*state_;auto &vk=s.vk;const auto input=color.extent;
    if(!s.enabled)return nullptr;
    try{
        if(!same(input,depth.extent))throw std::runtime_error("scene color and depth sizes differ");
        s.resize(input,size);
        auto cmd=vk.commands();
        auto now=Clock::now();float ms=std::chrono::duration<float,std::milli>(now-s.lastTime).count();
        auto p=glm::make_mat4(camera.projection);
        glm::dmat4 vp=glm::dmat4(p)*glm::dmat4(glm::make_mat4(camera.view));
        const double determinant=glm::determinant(vp);
        if(!std::isfinite(determinant) || std::abs(determinant)<1e-12)
            throw std::runtime_error("invalid replay or race camera projection");
        bool reset=!s.lastSequence || sequence!=s.lastSequence+1 || ms>250 ||
            camera.eye!=s.lastCamera.eye || camera.cut!=s.lastCamera.cut ||
            camera.mount!=s.lastCamera.mount || camera.custom!=s.lastCamera.custom;
        struct Constants {float transform[16],jitter[2],previousJitter[2],deviceToClipZ[2];int reset;} constants{};
        static_assert(sizeof(Constants)==92);
        const double depthScale=camera.depthViewport[0],depthCenter=camera.depthViewport[1];
        if(!(depthScale<0) || !std::isfinite(depthCenter))
            throw std::runtime_error("invalid reversed GS depth viewport");
        constants.deviceToClipZ[0]=float(1/depthScale);
        constants.deviceToClipZ[1]=float(-depthCenter/depthScale);
        glm::mat4 reprojection=reset?glm::mat4(1):glm::mat4(s.lastVP*glm::inverse(vp));
        memcpy(constants.transform,glm::value_ptr(reprojection),64);
        constants.jitter[0]=camera.jitter[0]/input.width;constants.jitter[1]=camera.jitter[1]/input.height;
        constants.previousJitter[0]=s.lastCamera.jitter[0]/input.width;constants.previousJitter[1]=s.lastCamera.jitter[1]/input.height;
        constants.reset=reset;
        Image *inputs[]={&depth,&color,&s.history,&s.motion,&s.reactive};
        VkWriteDescriptorSet writes[5]{};VkDescriptorImageInfo images[5]{};
        for(unsigned i=0;i<5;++i){
            auto &img=*inputs[i];
            image_barrier(cmd,img,i<3?VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:VK_IMAGE_LAYOUT_GENERAL);
            images[i]={i<3?s.sampler:VK_NULL_HANDLE,img.view,img.layout};
            writes[i]={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};writes[i].dstBinding=i;writes[i].descriptorCount=1;
            writes[i].descriptorType=i<3?VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;writes[i].pImageInfo=&images[i];
        }
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,s.pipeline);
        vkCmdPushDescriptorSet(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,s.layout,0,5,writes);
        vkCmdPushConstants(cmd,s.layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(constants),&constants);
        vkCmdDispatch(cmd,(input.width+7)/8,(input.height+7)/8,1);
        image_barrier(cmd,s.motion,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);image_barrier(cmd,s.reactive,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        image_barrier(cmd,s.output,VK_IMAGE_LAYOUT_GENERAL);
        ffxDispatchDescUpscale dispatch{};dispatch.header.type=FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
        dispatch.commandList=cmd;dispatch.color=resource(color);dispatch.depth=resource(depth);dispatch.motionVectors=resource(s.motion);
        dispatch.reactive=resource(s.reactive);dispatch.output=resource(s.output,true);
        dispatch.flags=FFX_UPSCALE_FLAG_NON_LINEAR_COLOR_SRGB;dispatch.renderSize={input.width,input.height};dispatch.upscaleSize={size.width,size.height};
        if(s.debugView)dispatch.flags|=FFX_UPSCALE_FLAG_DRAW_DEBUG_VIEW;
        dispatch.jitterOffset={camera.jitter[0],camera.jitter[1]};dispatch.motionVectorScale={float(input.width),float(input.height)};
        dispatch.reset=reset;dispatch.preExposure=1;dispatch.frameTimeDelta=reset?16.67f:std::clamp(ms,0.1f,250.0f);
        // AMD's inverted-depth convention uses the view distances for device
        // depth 0 and 1, respectively. Account for the GS viewport packing.
        auto viewDistance=[&](double z){return float(p[3][2]/((z-depthCenter)/depthScale+p[2][2]));};
        dispatch.cameraNear=viewDistance(0);dispatch.cameraFar=viewDistance(1);
        dispatch.cameraFovAngleVertical=2*std::atan(1/std::abs(p[1][1]));dispatch.viewSpaceToMetersFactor=1;
        require(ffxDispatch(&s.provider,&dispatch.header),"dispatch FSR");
        image_barrier(cmd,s.output,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        if(!s.traceDirectory.empty())s.record_inputs(color,depth,camera,reset,sequence);
        image_barrier(cmd,color,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);image_barrier(cmd,s.history,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkImageCopy copy{};copy.srcSubresource=copy.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.extent={input.width,input.height,1};
        vkCmdCopyImage(cmd,color.image,color.layout,s.history.image,s.history.layout,1,&copy);
        s.lastTime=now;s.lastVP=vp;s.lastCamera=camera;s.lastSequence=sequence;
        return &s.output;
    }catch(const std::exception &e){disable(e.what());return nullptr;}
}
}
