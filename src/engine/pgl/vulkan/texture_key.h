// Content identity for decoded textures, independent of recycled VRAM addresses.
#pragma once
#include "engine/pgl/native/gs_tex_decode.h"
#include <array>

namespace gt3vk {
using TextureKey=std::array<uint64_t,5>;
gstex::Rect texture_region(const gstex::Tex0 &texture,const gstex::Clamp &clamp);
uint64_t palette_hash(const gstex::Tex0 &texture,const gstex::ClutBuffer &clut);
TextureKey texture_key(const gstex::TexSpace &space,const gstex::Tex0 &texture,
                       const gstex::Clamp &clamp,const gstex::Texa &texa,
                       const gstex::ClutBuffer &clut);
}
