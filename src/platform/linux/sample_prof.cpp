#include "platform/sample_prof.h"
#include "platform/log.h"
#include <pthread.h>
#include <atomic>
#include <cstdlib>
#include <string>
namespace sample_prof {
void register_thread(const char *name)
{
    pthread_setname_np(pthread_self(),std::string(name).substr(0,15).c_str());
    static std::atomic<bool> announced{false};
    if(getenv("GT3PC_SAMPLE") && !announced.exchange(true))
        pclog::write("sampling: Linux thread names registered; use perf record -g to sample the process");
}
}
