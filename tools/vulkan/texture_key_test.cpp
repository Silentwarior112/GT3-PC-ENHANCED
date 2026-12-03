#include "engine/pgl/vulkan/texture_key.h"
#include "engine/pgl/native/gs_tex_layout.h"
#include <cstdio>

static bool check_csm1_loads()
{
    // Start at the last GS block. The final bank of this palette lies
    // outside the space, so it must supply zeros even after a previous load.
    constexpr unsigned base = gstex::GS_MEM_BLOCKS - 1;
    gstex::TexSpace space(base, 3);
    gstex::ClutBuffer clut;
    for (unsigned cpsm : {gstex::PSMCT32, gstex::PSMCT24, gstex::PSMCT16, gstex::PSMCT16S}) {
        const unsigned storage = cpsm == gstex::PSMCT24 ? gstex::PSMCT32 : cpsm;
        for (unsigned y = 0; y < 16; ++y)
            for (unsigned x = 0; x < 16; ++x)
                space.write(storage, base, 1, x, y, (1 + x + y * 16) * 2654435761u);
        for (unsigned psm : {gstex::PSMT4, gstex::PSMT8}) {
            gstex::Tex0 t; t.cbp = base; t.psm = psm; t.cpsm = cpsm; t.csa = 31;
            const unsigned count = psm == gstex::PSMT4 ? 16 : 256;
            clut.load(space, t);
            for (unsigned i = 0; i < count; ++i) {
                unsigned pos = count == 256 ? gstex::clut_csm1_position(i) : i;
                unsigned width = count == 256 ? 16 : 8;
                if (clut.lookup_raw(t, i) != space.read(storage, base, 1, pos % width, pos / width))
                    return false;
            }
            const auto revision = clut.revision();
            clut.load(space, t);
            if (clut.revision() != revision)
                return false;
        }
    }
    return true;
}

int main()
{
    unsigned checks=0,failures=0;
    auto check=[&](bool success,const char *label){++checks;if(!success){++failures;std::printf("FAIL: %s\n",label);}};
    check(check_csm1_loads(), "banked palette loads match individual GS reads and preserve revisions");
    gstex::TexSpace memory(0,gstex::GS_MEM_BLOCKS),rebased(0,gstex::GS_MEM_BLOCKS);
    gstex::Tex0 texture;texture.tbp0=32;texture.tbw=2;texture.tw=5;texture.th=5;texture.psm=gstex::PSMT8;
    texture.cbp=800;texture.cld=1;
    gstex::Clamp clamp;gstex::Texa texa;gstex::ClutBuffer clut;
    for(unsigned y=0;y<32;y++)for(unsigned x=0;x<32;x++){
        memory.write(texture.psm,texture.tbp0,texture.tbw,x,y,(x+y)&255);
        rebased.write(texture.psm,100,texture.tbw,x,y,(x+y)&255);
    }
    for(unsigned y=0;y<16;y++)for(unsigned x=0;x<16;x++)memory.write(gstex::PSMCT32,texture.cbp,1,x,y,0x80402010+x+y*16);
    clut.load(memory,texture);
    auto original=gt3vk::texture_key(memory,texture,clamp,texa,clut);
    check(original==gt3vk::texture_key(memory,texture,clamp,texa,clut),"unchanged content reuses identity");
    auto moved=texture;moved.tbp0=100;moved.cbp=900;moved.cld=0;
    check(original==gt3vk::texture_key(rebased,moved,clamp,texa,clut),"VRAM rebasing and CLD do not discard identical textures");
    memory.write(texture.psm,texture.tbp0,texture.tbw,31,31,190);
    check(original!=gt3vk::texture_key(memory,texture,clamp,texa,clut),"single changed texel invalidates identity");
    memory.write(texture.psm,texture.tbp0,texture.tbw,31,31,62);
    check(original==gt3vk::texture_key(memory,texture,clamp,texa,clut),"restored pixels reuse earlier identity");
    memory.write(gstex::PSMCT32,texture.cbp,1,0,0,0x80808080);clut.load(memory,texture);
    check(original!=gt3vk::texture_key(memory,texture,clamp,texa,clut),"palette entry changes invalidate identity");
    auto changedPalette=gt3vk::texture_key(memory,texture,clamp,texa,clut);texa.ta0=100;
    check(changedPalette!=gt3vk::texture_key(memory,texture,clamp,texa,clut),"TEXA has a distinct identity");
    texture.psm=gstex::PSMT4;texture.csa=1;
    auto bank1=gt3vk::texture_key(memory,texture,clamp,texa,clut);texture.csa=2;
    check(bank1!=gt3vk::texture_key(memory,texture,clamp,texa,clut),"palette banks remain distinct");
    // Latin and kanji bind independent GS contexts that share one physical CLUT.
    gstex::Tex0 latin = texture;
    latin.cpsm = gstex::PSMCT16;
    latin.csa = 0;
    memory.write(latin.cpsm, latin.cbp, 1, 0, 0, 0xfc1f);
    clut.load(memory, latin);
    auto latinKey = gt3vk::texture_key(memory, latin, clamp, texa, clut);
    gstex::Tex0 kanji = latin;
    kanji.cpsm = gstex::PSMCT32;
    kanji.csa = 1;
    kanji.cbp = 1024;
    memory.write(kanji.cpsm, kanji.cbp, 1, 0, 0, 0x80402010);
    clut.load(memory, kanji);
    check(clut.lookup(latin, 0, texa) == gstex::expand_ct16(0xfc1f, texa) &&
          latinKey == gt3vk::texture_key(memory, latin, clamp, texa, clut),
          "loading a CT32 kanji palette preserves the CT16 Latin palette and cache identity");
    auto half = latin;
    half.csa = 1;
    check(clut.lookup_raw(half, 0) == 0x2010, "CT16 reads the low plane of a CT32 load");
    half.csa += 16;
    check(clut.lookup_raw(half, 0) == 0x8040, "CT16 reads the high plane of a CT32 load");
    clut.load(memory, half);
    check(clut.lookup_raw(kanji, 0) == 0xfc1f2010, "CT16 writes affect the overlapping half of CT32");
    gstex::TexClut line;
    line.cbw = 2;
    line.cou = 1;
    line.cov = 5;
    kanji.csm = 1;
    kanji.cpsm = gstex::PSMCT24;
    memory.write(gstex::PSMCT32, kanji.cbp, line.cbw, 17, 5, 0x87654321);
    clut.load(memory, kanji, &line);
    check(clut.lookup(kanji, 1, texa) == 0x87654321, "linear CT24 CLUT uses the full CT32 entry");
    gstex::Tex0 direct;direct.tbp0=16380;direct.tbw=1;direct.psm=gstex::PSMCT32;direct.tw=4;direct.th=4;
    memory.write(direct.psm,direct.tbp0,direct.tbw,15,15,0x80705030);
    auto wrapped=gt3vk::texture_key(memory,direct,clamp,texa,clut);
    memory.write(direct.psm,direct.tbp0,direct.tbw,15,15,0x80705031);
    check(wrapped!=gt3vk::texture_key(memory,direct,clamp,texa,clut),"wrapped GS blocks participate in identity");
    direct.tbp0=400;direct.tw=1;direct.th=0;clamp.wms=3;clamp.minu=1;clamp.maxu=2;
    auto region=gt3vk::texture_region(direct,clamp);
    check(region.x==2 && region.w==2,"region-repeat source may extend beyond TEX0 width");
    auto repeatKey=gt3vk::texture_key(memory,direct,clamp,texa,clut);
    memory.write(direct.psm,direct.tbp0,direct.tbw,3,0,0x80ffffff);
    check(repeatKey!=gt3vk::texture_key(memory,direct,clamp,texa,clut),"region-repeat source contributes to cache identity");
    gt3vk::TexelHashCache memo;
    gt3vk::PaletteHashCache palettes(clut);
    auto cached = [&](const gstex::TexSpace &space, const gstex::Tex0 &t) {
        return gt3vk::texture_key(t, clamp, texa, palettes.get(t), memo.get(space, t, clamp));
    };
    auto matches = [&](const gstex::TexSpace &space, const gstex::Tex0 &t) {
        return cached(space, t) == gt3vk::texture_key(space, t, clamp, texa, clut);
    };
    clamp = {};
    direct.tbp0 = gstex::GS_MEM_BLOCKS - 2;
    direct.tw = direct.th = 4;
    check(matches(memory, direct) && matches(memory, direct) && memo.hits() == 1,
          "unchanged VRAM skips the second texel hash");
    unsigned alias = gstex::block_number(direct.psm, direct.tbp0, direct.tbw, 8, 8)
                     & (gstex::GS_MEM_BLOCKS - 1);
    auto previous = cached(memory, direct);
    memory.write(gstex::PSMT4HH, alias, 1, 0, 0, 10);
    memo.wrote_block(alias);
    check(matches(memory, direct) && cached(memory, direct) != previous && memo.misses() == 2,
          "high-nibble upload to a wrapped alias invalidates the CT32 texel hash");
    direct.tbp0 = 400;
    previous = cached(memory, direct);
    auto misses = memo.misses();
    memory.write(gstex::PSMCT32, 4096, 1, 0, 0, 123);
    memo.wrote_block(4096);
    check(cached(memory, direct) == previous && memo.misses() == misses,
          "an upload on another page leaves the texel hash reusable");
    direct.tbw = 2; direct.th = 7;
    check(matches(memory, direct), "changed stride and height hash the new footprint");
    clamp.wms = 3; clamp.maxu = 64; clamp.minu = 3;
    check(matches(memory, direct), "a region-repeat change hashes its new footprint");
    rebased.write(direct.psm, direct.tbp0, direct.tbw, 65, 0, 0x80443210);
    memo.reset();
    check(matches(rebased, direct), "a replacement Tex1 source invalidates an identical binding");
    memo.reset();
    previous = cached(memory, latin);
    misses = memo.misses();
    memory.write(latin.cpsm, latin.cbp, 1, 0, 0, 0xfe01);
    clut.load(memory, latin);
    check(matches(memory, latin) && cached(memory, latin) != previous && memo.misses() == misses,
          "a changed palette updates the image identity without rehashing its texels");
    check(palettes.get(kanji) == gt3vk::palette_hash(kanji, clut) &&
          palettes.get(half) == gt3vk::palette_hash(half, clut),
          "mixed CLUT formats and banks return the same hashes as a fresh scan");
    std::printf("texture cache identity: %u checks, %u failures\n",checks,failures);
    return failures?1:0;
}
