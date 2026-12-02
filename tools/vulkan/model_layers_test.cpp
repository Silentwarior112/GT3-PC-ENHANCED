#include "engine/pgl/native/model_depth.h"
#include "engine/pgl/native/model_layers.h"
#include "game/car/model/T448_strip_builder.h"
#include <array>
#include <cmath>

namespace {
const void *triangle(TStripBuilder &builder, float y, bool reversed)
{
    const float p[][3] = {{0, y, 0}, {1, y, 0}, {0, 1 + y, 0}};
    const float normal[] = {0, 0, 1};
    builder.setPrim(gt3vif::PRIM_TRISTRIP);
    builder.setShader(1);
    for (unsigned i = 0; i < 3; ++i)
        builder.addVertex(p[reversed ? 2 - i : i], normal, nullptr, nullptr);
    builder.endStrip();
    return builder.finishRelative(1, 0);
}

bool layers()
{
    alignas(16) std::array<uint8_t, 8192> bytes{};
    TStripBuilder builder;
    builder.begin(bytes.data());
    const void *lens = triangle(builder, 0, false);
    const void *glow = triangle(builder, 0, true);
    const void *body = triangle(builder, 2, false);
    const void *top = triangle(builder, 0, false);
    const void *packets[] = {lens, nullptr, lens, glow, body, top};
    const gt3::AssetView file{bytes.data(), bytes.size()};
    auto found = gt3vif::modelLayers(packets, 6, file);
    if (found.size() != 4 || found[0].layer != 0 || found[1].packet != 3 ||
        found[1].layer != 1 || found[1].matched != 1 || found[2].layer != 0 || found[3].layer != 2)
        return false;
    auto reload = gt3vif::modelLayers(packets + 3, 1, file);
    return reload.size() == 1 && reload[0].layer == 0;
}

bool depth()
{
    PglrVu1 vu{};
    pglr::Vu1Inst base{}, glow{};
    pglr::vu1_depth(vu, 2, glow);
    if (glow.zFromW[2] != 0 || glow.zFromW[3] != 8)
        return false;
    vu.m[10] = -1;
    vu.m[11] = -1;
    vu.m[14] = -4;
    vu.viewScale[2] = -65536;
    pglr::vu1_depth(vu, 0, base);
    pglr::vu1_depth(vu, 2, glow);
    return glow.zFromW[2] == 2 && glow.zFromW[0] == base.zFromW[0] &&
           std::fabs(glow.zFromW[1] / base.zFromW[1] - 1.00002f) < 1e-6f;
}
}
int main()
{
    return layers() && depth() ? 0 : 1;
}
