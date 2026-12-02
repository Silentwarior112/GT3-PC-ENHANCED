#pragma once
#include <cstdlib>
#include <cstring>
#include <string>

namespace linux_host {
// Mesa's tiled KMS framebuffer can be rejected by the 32-bit AMD driver.
inline void configure_kms_scanout()
{
    const char *scanout = std::getenv("GT3PC_KMS_SCANOUT");
    if (scanout && std::strcmp(scanout, "native") == 0)
        return;
    const char *current = std::getenv("MESA_VK_WSI_DEBUG");
    std::string options = current ? current : "";
    if (!options.empty())
        options += ',';
    options += "buffer";
    setenv("MESA_VK_WSI_DEBUG", options.c_str(), 1);
}
}
