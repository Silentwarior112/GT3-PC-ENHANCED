#include "platform/linux/metrics.h"
#include "platform/log.h"
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <string>
#include <unistd.h>

namespace metrics {
namespace {
using Clock=std::chrono::steady_clock;
std::atomic<uint64_t> executeNs{0};
const char *destination(){static const char *path=getenv("GT3PC_METRICS_FILE");return path;}
}
void executed(double seconds)
{
    if(destination())executeNs.fetch_add((uint64_t)(seconds*1e9),std::memory_order_relaxed);
}
void presented(const Frame &frame,double presentWaitSeconds)
{
    auto path=destination();if(!path || !*path)return;
    static auto started=Clock::now(),previous=started,saved=started;
    static uint64_t frames=0,samples=0;
    static double sum=0,presentSum=0;
    static std::array<uint64_t,7> buckets{};
    constexpr double bounds[]={1.0/120,1.0/60,0.020,1.0/30,0.050,0.100};
    auto now=Clock::now();
    if(frames){
        double seconds=std::chrono::duration<double>(now-previous).count();sum+=seconds;++samples;
        for(unsigned i=0;i<6;i++)if(seconds<=bounds[i])++buckets[i];++buckets[6];
    }
    previous=now;++frames;presentSum+=presentWaitSeconds;
    if(std::chrono::duration<double>(now-saved).count()<1)return;
    saved=now;std::string temporary=std::string(path)+".tmp."+std::to_string(getpid());
    bool success=false;
    {
        std::ofstream file(temporary,std::ios::trunc);file<<std::setprecision(12);
        file<<"{\"version\":1,\"pid\":"<<getpid()<<",\"uptime\":"<<std::chrono::duration<double>(now-started).count()
            <<",\"frames\":"<<frames<<",\"frame_seconds\":"<<sum<<",\"frame_samples\":"<<samples<<",\"frame_buckets\":[";
        for(unsigned i=0;i<7;i++){if(i)file<<',';file<<buckets[i];}
        file<<"],\"execute_seconds\":"<<executeNs.load(std::memory_order_relaxed)*1e-9
            <<",\"present_wait_seconds\":"<<presentSum
            <<",\"draw_calls\":"<<frame.drawCalls<<",\"texture_requests\":"<<frame.textureRequests
            <<",\"texture_hits\":"<<frame.textureHits<<",\"texture_misses\":"<<frame.textureMisses
            <<",\"texel_hash_hits\":"<<frame.texelHashHits<<",\"texel_hash_misses\":"<<frame.texelHashMisses
            <<",\"upload_bytes\":"<<frame.uploadBytes<<",\"cache_entries\":"<<frame.cacheEntries
            <<",\"cache_bytes\":"<<frame.cacheBytes<<",\"render_width\":"<<frame.width
            <<",\"render_height\":"<<frame.height<<",\"targets\":"<<frame.targets
            <<",\"validation_errors\":"<<frame.validationErrors<<",\"validation_warnings\":"<<frame.validationWarnings<<"}\n";
        file.close();success=!file.fail();
    }
    success=success && std::rename(temporary.c_str(),path)==0;
    if(!success){
        std::remove(temporary.c_str());
        static bool warned=false;if(!warned){pclog::write("metrics: cannot write snapshot %s",path);warned=true;}
    }
}
}
