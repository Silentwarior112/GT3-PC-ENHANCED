#pragma once
#include "engine/pgl/native/vif_model.h"
#include <vector>

namespace gt3vif {
struct PacketLayer {
    int packet;
    unsigned layer, matched, total;
};

// In file order, identify packets whose triangles lie on earlier packets.
std::vector<PacketLayer> modelLayers(const void *const *packets, int count, gt3::AssetView file = {});
}
