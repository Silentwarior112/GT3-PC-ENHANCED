// KMS validation of the direct Vulkan backend, independent of the game/DXVK.
#include "platform/vulkan/context.h"
#include "engine/pgl/vulkan/draw.h"
#include "commands.h"
#include "models.h"
#include "effects.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>

namespace {
std::vector<uint32_t> code(const char *name)
{
    std::ifstream file(std::string(GT3PC_VULKAN_SHADER_DIR)+"/"+name,std::ios::binary|std::ios::ate);
    if(!file)throw std::runtime_error(std::string("Cannot open shader: ")+name);
    auto size=file.tellg();if(size<=0 || size%4)throw std::runtime_error("Invalid SPIR-V size");
    std::vector<uint32_t> code((size_t)size/4);file.seekg(0);file.read((char *)code.data(),size);
    return code;
}
VkShaderModule shader(VkDevice device,const char *name)
{
    auto bytes=code(name);VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};info.codeSize=bytes.size()*4;info.pCode=bytes.data();
    VkShaderModule result;gt3vk::check(vkCreateShaderModule(device,&info,nullptr,&result),"create shader module");return result;
}
std::vector<uint8_t> game_shader_test(gt3vk::Context &context,bool &correct)
{
    gt3vk::DrawRenderer renderer(context);renderer.init(code("vs_gs.spv"),code("ps_main.spv"));
    auto texture=context.create_image({2,2},VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    const uint8_t texels[]={255,0,0,128,0,255,0,128,0,0,255,128,255,255,255,128};
    auto size=context.extent();pglr::GsVtx corners[4]{};
    corners[1].x=corners[3].x=(float)size.width;corners[2].y=corners[3].y=(float)size.height;
    corners[1].u=corners[3].u=2;corners[2].v=corners[3].v=2;
    for(auto &v:corners){v.q=1;v.rgba=0x80808080;v.fog=255;}
    pglr::GsVtx vertices[]={corners[0],corners[1],corners[2],corners[2],corners[1],corners[3]};
    pglr::CbGs vs{(float)size.width,(float)size.height,0,0};pglr::CbPs ps{};
    ps.texInvW=ps.texInvH=0.5f;ps.flags=pglr::PSF_TME|(1u<<pglr::PSF_TFX_SHIFT)|pglr::PSF_TCC|pglr::PSF_CFIX;
    ps.fix=64;ps.rowScale=1;
    std::vector<uint8_t> result;
    for(unsigned frame=0;frame<8;frame++){
        SDL_PumpEvents();auto commands=context.begin_frame();renderer.begin_frame();
        if(frame==0)renderer.upload_rgba(commands,texture,texels);
        VkClearColorValue clear{{0,0,0,1}};context.begin_rendering(clear);
        VkViewport vp{0,(float)size.height,(float)size.width,-(float)size.height,0,1};VkRect2D scissor{{0,0},size};
        vkCmdSetViewport(commands,0,1,&vp);vkCmdSetScissor(commands,0,1,&scissor);
        renderer.draw_gs(commands,context.color_format(),vertices,6,vs,ps,texture,true);
        result=context.end_frame(frame==7);
    }
    correct=true;
    const int expected[4][3]={{128,0,0},{0,128,0},{0,0,128},{128,128,128}};
    for(unsigned i=0;i<4;i++){
        unsigned x=size.width*(i%2?3:1)/4,y=size.height*(i/2?3:1)/4;
        auto pixel=result.data()+((size_t)y*size.width+x)*4;
        fprintf(stderr,"Game texture/blend quadrant %u: %u,%u,%u\n",i,pixel[0],pixel[1],pixel[2]);
        for(unsigned c=0;c<3;c++)if(abs((int)pixel[c]-expected[i][c])>1)correct=false;
    }
    context.wait_idle();renderer.shutdown();context.destroy_image(texture);return result;
}
}
int main(int argc,char **argv)
{
    bool validation=true,game=false,commands=false,models=false,effects=false;const char *output="/tmp/gt3pc-vulkan14.ppm";
    const char *firstCar=nullptr, *secondCar=nullptr, *brakes=nullptr;
    for(int i=1;i<argc;i++){
        if(strcmp(argv[i],"--no-validation")==0)validation=false;
        else if(strcmp(argv[i],"--game-shaders")==0)game=true;
        else if(strcmp(argv[i],"--commands")==0)commands=true;
        else if(strcmp(argv[i],"--vu1")==0)models=true;
        else if(strcmp(argv[i],"--effects")==0)effects=true;
        else if(strcmp(argv[i],"--cars")==0 && i+2<argc){firstCar=argv[++i];secondCar=argv[++i];}
        else if(strcmp(argv[i],"--brakes")==0 && i+1<argc)brakes=argv[++i];
        else if(strcmp(argv[i],"--output")==0 && i+1<argc)output=argv[++i];
        else{fprintf(stderr,"Usage: vulkan_test [--no-validation] [--game-shaders | --commands | --vu1 | --effects | --cars FIRST SECOND [--brakes FILE]] [--output <capture.ppm>]\n");return 2;}
    }
    if(brakes && !firstCar){fprintf(stderr,"--brakes requires --cars FIRST SECOND\n");return 2;}
    auto scanout=getenv("GT3PC_KMS_SCANOUT");
    if(!scanout || strcmp(scanout,"native")!=0){auto current=getenv("MESA_VK_WSI_DEBUG");std::string value=current?current:"";if(!value.empty())value+=',';value+="buffer";setenv("MESA_VK_WSI_DEBUG",value.c_str(),1);}
    SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER,"kmsdrm",SDL_HINT_OVERRIDE);
    SDL_Window *window=nullptr;
    try{
        if(!SDL_Init(SDL_INIT_VIDEO))throw std::runtime_error(SDL_GetError());
        auto display=SDL_GetPrimaryDisplay();SDL_DisplayMode mode;
        if(!SDL_GetClosestFullscreenDisplayMode(display,1920,1080,60,false,&mode))throw std::runtime_error(SDL_GetError());
        window=SDL_CreateWindow("GT3 native Vulkan 1.4",mode.w,mode.h,SDL_WINDOW_VULKAN);
        if(!window || !SDL_SetWindowFullscreenMode(window,&mode) || !SDL_SetWindowFullscreen(window,true))throw std::runtime_error(SDL_GetError());
        SDL_HideCursor();
        gt3vk::Context context;context.init(window,validation);
        std::vector<uint8_t> capture;VkExtent2D size=context.extent();bool correct=false;
        if(firstCar)capture=car_reload_test(context,firstCar,secondCar,brakes,correct);
        else if(effects)capture=effects_test(context,correct);
        else if(models)capture=model_test(context,correct);
        else if(commands)capture=command_test(context,correct);
        else if(game)capture=game_shader_test(context,correct);
        else {
        VkDevice device=context.device();auto vertex=shader(device,"smoke.vert.spv"),fragment=shader(device,"smoke.frag.spv");
        VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};VkPipelineLayout layout;
        gt3vk::check(vkCreatePipelineLayout(device,&layoutInfo,nullptr,&layout),"create pipeline layout");
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType=stages[1].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT;stages[0].module=vertex;stages[0].pName="main";
        stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;stages[1].module=fragment;stages[1].pName="main";
        VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};assembly.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};viewport.viewportCount=viewport.scissorCount=1;
        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};raster.polygonMode=VK_POLYGON_MODE_FILL;raster.cullMode=VK_CULL_MODE_NONE;raster.lineWidth=1;
        VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};samples.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState attachment{};attachment.colorWriteMask=0xf;
        VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};blend.attachmentCount=1;blend.pAttachments=&attachment;
        VkDynamicState dynamic[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynamics{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};dynamics.dynamicStateCount=2;dynamics.pDynamicStates=dynamic;
        auto format=context.color_format();VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};rendering.colorAttachmentCount=1;rendering.pColorAttachmentFormats=&format;
        VkGraphicsPipelineCreateInfo pipelineInfo{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};pipelineInfo.pNext=&rendering;
        pipelineInfo.stageCount=2;pipelineInfo.pStages=stages;pipelineInfo.pVertexInputState=&input;pipelineInfo.pInputAssemblyState=&assembly;
        pipelineInfo.pViewportState=&viewport;pipelineInfo.pRasterizationState=&raster;pipelineInfo.pMultisampleState=&samples;
        pipelineInfo.pColorBlendState=&blend;pipelineInfo.pDynamicState=&dynamics;pipelineInfo.layout=layout;
        VkPipeline pipeline;gt3vk::check(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&pipelineInfo,nullptr,&pipeline),"create dynamic-rendering pipeline");
        vkDestroyShaderModule(device,vertex,nullptr);vkDestroyShaderModule(device,fragment,nullptr);
        for(unsigned frame=0;frame<8;frame++){
            SDL_PumpEvents();auto commands=context.begin_frame();VkClearColorValue clear{{0,0,0,1}};context.begin_rendering(clear);
            VkViewport vp{0,0,(float)size.width,(float)size.height,0,1};VkRect2D scissor{{0,0},size};
            vkCmdSetViewport(commands,0,1,&vp);vkCmdSetScissor(commands,0,1,&scissor);
            vkCmdBindPipeline(commands,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);vkCmdDraw(commands,3,1,0,0);
            capture=context.end_frame(frame==7);
        }
        context.wait_idle();vkDestroyPipeline(device,pipeline,nullptr);vkDestroyPipelineLayout(device,layout,nullptr);
        auto pixel=capture.data()+((size_t)(size.height/2)*size.width+size.width/2)*4;
        correct=abs((int)pixel[0]-128)<=2 && abs((int)pixel[1]-128)<=2 && abs((int)pixel[2]-64)<=1;
        }
        auto pixel=capture.data()+((size_t)(size.height/2)*size.width+size.width/2)*4;
        fprintf(stderr,"Direct Vulkan readback: %u,%u,%u; validation errors %u, warnings %u\n",pixel[0],pixel[1],pixel[2],context.validation_errors(),context.validation_warnings());
        FILE *file=fopen(output,"wb");if(!file)throw std::runtime_error("Cannot write capture");
        fprintf(file,"P6\n%u %u\n255\n",size.width,size.height);
        for(size_t i=0;i<capture.size();i+=4)fwrite(capture.data()+i,1,3,file);fclose(file);
        context.shutdown();auto errors=context.validation_errors();SDL_DestroyWindow(window);window=nullptr;SDL_Quit();
        return correct && errors==0?0:1;
    }catch(const std::exception &error){fprintf(stderr,"Vulkan test: %s\n",error.what());if(window)SDL_DestroyWindow(window);SDL_Quit();return 1;}
}
