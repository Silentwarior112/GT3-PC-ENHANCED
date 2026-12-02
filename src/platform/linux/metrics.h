#pragma once
#include <cstdint>

namespace metrics {
struct Frame {
    uint64_t drawCalls=0,textureRequests=0,textureHits=0,textureMisses=0,uploadBytes=0;
    uint64_t cacheEntries=0,cacheBytes=0,texelHashHits=0,texelHashMisses=0;
    unsigned width=0,height=0,targets=0,validationErrors=0,validationWarnings=0;
};
// Publish an atomic snapshot for the external metrics exporter at most once a second.
void executed(double seconds);
void presented(const Frame &frame,double presentWaitSeconds);
}
