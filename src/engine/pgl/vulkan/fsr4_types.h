#pragma once
#include <cstdint>
namespace gt3vk {
// Recorded with the corresponding scene, before any 2D overlays are drawn.
struct FsrCamera {
    float view[16]{},projection[16]{},jitter[2]{};
    float depthViewport[2]{};
    uintptr_t eye=0;
    uint32_t cut=0;
    int mount=0,custom=0;
};
}
