// Mod movies use the FFmpeg frame worker on the standalone Vulkan build.
#include "engine/media/native/mp4_gpu.h"
namespace gt3media {
struct Mp4GpuFrames::Impl {};
Mp4GpuFrames::Mp4GpuFrames()=default;
Mp4GpuFrames::~Mp4GpuFrames()=default;
std::unique_ptr<Mp4GpuFrames> Mp4GpuFrames::open(const std::string &,int,bool){return {};}
bool Mp4GpuFrames::take(int,Mp4GpuFrame *){return false;}
int Mp4GpuFrames::width()const{return 0;}
int Mp4GpuFrames::height()const{return 0;}
double Mp4GpuFrames::aspect()const{return 0;}
void mp4_gpu_keep_from(uint32_t){}
}
