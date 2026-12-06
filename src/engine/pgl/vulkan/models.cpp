#include "engine/pgl/native/model_depth.h"
#include "engine/pgl/native/model_layers.h"
#include "engine/pgl/vulkan/gs.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace gt3vk {
namespace {
uint64_t hash_bytes(const void *data,size_t bytes,uint64_t hash=0x9e3779b185ebca87ull)
{
    auto source=(const uint8_t *)data;
    while(bytes>=8){uint64_t word;memcpy(&word,source,8);hash=(hash^word)*0xff51afd7ed558ccdull;hash^=hash>>31;source+=8;bytes-=8;}
    while(bytes--){hash=(hash^*source++)*0x100000001b3ull;}return hash;
}
bool model_data_hash(const gt3vif::ModelView &model, uint64_t &hash)
{
    hash = 0x2545f4914f6cdd1dull;
    for (unsigned i = 0; i < model.header().nParts; ++i) {
        auto part = model.part(i);
        const auto *data = model.packet(part);
        if (!data)
            return false;
        hash = hash_bytes(data, static_cast<size_t>(part.qwc) * 16, hash);
    }
    return true;
}
void lighting(uint32_t program,int32_t &mode,int32_t &exponent)
{
    exponent=16;
    switch(program){
    case 0x04e:mode=pglr::VU1P_DEFAULT;break;
    case 0x057:mode=pglr::VU1P_SPEC2;exponent=4;break;
    case 0x082:mode=pglr::VU1P_SPEC2;exponent=8;break;
    case 0x0af:mode=pglr::VU1P_SPEC2;break;
    case 0x0de:mode=pglr::VU1P_SPEC4;exponent=4;break;
    case 0x115:mode=pglr::VU1P_SPEC4;exponent=8;break;
    case 0x14c:mode=pglr::VU1P_SPEC4;break;
    case 0x185:mode=pglr::VU1P_DIFFUSE;break;
    case 0x1ad:mode=pglr::VU1P_LOCAL;exponent=4;break;
    case 0x1e1:mode=pglr::VU1P_LOCAL;exponent=8;break;
    case 0x21a:mode=pglr::VU1P_LOCAL;break;
    case 0x257:mode=pglr::VU1P_ENVMTX;break;
    case 0x297:mode=pglr::VU1P_ENVMAP;break;
    case 0x2db:mode=pglr::VU1P_CONST;break;
    case 0x2f7:mode=pglr::VU1P_FLARE;break;
    default:throw std::runtime_error("Unknown VU1 lighting program: "+std::to_string(program));
    }
}
void strip_indices(std::vector<uint32_t> &indices,unsigned first,unsigned count)
{
    for(unsigned i=2;i<count;i++){
        // Start with the kicking vertex: the flat-shading provoking vertex.
        indices.push_back(first+i);
        indices.push_back(first+i-((i&1)?1:2));
        indices.push_back(first+i-((i&1)?2:1));
    }
}

// DATE and destination-alpha blending sample the old target at the pixel
// being drawn. Bound that read without changing the VU1 clipper or scissor.
VkRect2D feedback_bounds(const gt3vif::Batch &batch, const pglr::CbVu1 &vs,
                         VkExtent2D target, VkRect2D scissor)
{
    if (!batch.hasBounds) return scissor;
    double lo[4]{}, hi[4]{};
    for (unsigned c : {0u,1u,3u}) {
        lo[c]=hi[c]=vs.C[3][c];
        double magnitude=std::abs(lo[c]);
        for (unsigned i=0; i<3; ++i) {
            const double m=vs.C[i][c];
            const double a=m*batch.bmin[i], b=m*batch.bmax[i];
            lo[c]+=std::min(a,b);
            hi[c]+=std::max(a,b);
            magnitude+=std::max(std::abs(a),std::abs(b));
        }
        // Allow for the float transform and the six clip-space lerps.
        if (!(magnitude<std::numeric_limits<float>::max()/4)) return scissor;
        const double error=64*std::numeric_limits<float>::epsilon()*std::max(1.0,magnitude);
        lo[c]-=error;
        hi[c]+=error;
    }
    if (!(lo[3]>0)) return scissor;
    VkRect2D result=scissor;
    auto bound=[&](unsigned axis, unsigned extent, int32_t &start, uint32_t &size) {
        const double scale=vs.ndcMap[2*axis], offset=vs.ndcMap[2*axis+1];
        double a=scale*lo[axis], b=scale*hi[axis];
        if (a>b) std::swap(a,b);
        const double low=a/(a<0?lo[3]:hi[3]), high=b/(b>0?lo[3]:hi[3]);
        if (!(std::max(std::abs(a),std::abs(b))+(1+std::abs(offset))*hi[3]<std::numeric_limits<float>::max()/2 &&
              std::isfinite(low) && std::isfinite(high))) return;
        // Include projection/viewport rounding and raster subpixel snapping.
        const double slack=2+16*std::numeric_limits<float>::epsilon()*extent*
                              (1+std::abs(offset)+std::max(std::abs(low),std::abs(high)));
        const int end=start+size;
        const double from=std::floor((low+offset)*extent*0.5-slack);
        const double to=std::ceil((high+offset)*extent*0.5+slack);
        start=static_cast<int32_t>(std::clamp(from,double(start),double(end)));
        size=static_cast<uint32_t>(std::clamp(to,double(start),double(end))-start);
    };
    bound(0,target.width,result.offset.x,result.extent.width);
    bound(1,target.height,result.offset.y,result.extent.height);
    return result;
}

// The geometry stage runs the VU1 polygon clipper on every triangle. Its own
// tests decide two cases for a whole batch from the batch's box. Inside all
// six planes, every triangle leaves that stage unchanged and the vertex stage
// can project them itself: the same arithmetic without the geometry stage.
// Entirely beyond one plane, the stage drops every triangle.
enum class Clipping {Needed, Inside, Outside};
Clipping clip_planes(const gt3vif::Batch &batch, const pglr::CbVu1 &vs)
{
    if (!batch.hasBounds) return Clipping::Needed;
    // Distances as the clipper takes them from pc = (P, 1) x C: 2w -+ x, 2w -+ y, w -+ z.
    static const double planes[6][4] = {{-1,0,0,2},{1,0,0,2},{0,-1,0,2},{0,1,0,2},{0,0,-1,1},{0,0,1,1}};
    bool inside=true;
    for (const auto &plane : planes) {
        // Each distance is one linear function of the position. z and w nearly
        // cancel at the far plane, so take its range over the box as a whole.
        double least=0, most=0, magnitude=0;
        for (unsigned i=0; i<4; ++i) {
            double coefficient=0, terms=0;
            for (unsigned c=0; c<4; ++c) {
                coefficient+=plane[c]*vs.C[i][c];
                terms+=std::abs(plane[c]*vs.C[i][c]);
            }
            if (i==3) {least+=coefficient; most+=coefficient; magnitude+=terms; continue;}
            const double a=coefficient*batch.bmin[i], b=coefficient*batch.bmax[i];
            least+=std::min(a,b);
            most+=std::max(a,b);
            // The shader forms each clip coordinate in floats before it subtracts them.
            magnitude+=terms*std::max(std::abs(double(batch.bmin[i])),std::abs(double(batch.bmax[i])));
        }
        if (!(magnitude<std::numeric_limits<float>::max()/4)) return Clipping::Needed;
        // Leave a vertex that float rounding could put on a plane to the clipper.
        const double rounding=64*std::numeric_limits<float>::epsilon()*std::max(1.0,magnitude);
        if (most< -rounding) return Clipping::Outside;
        if (!(least>rounding)) inside=false;
    }
    return inside ? Clipping::Inside : Clipping::Needed;
}
}
void GsRenderer::vu1(const PglrVu1 &vu,uint32_t prim,const gt3vif::Vertex *vertices,size_t vertexCount,
    const uint32_t *indices,size_t indexCount,const PglrModelPart *part,int format,int layer,const gt3vif::Batch *batch)
{
    if(!vu.prog || !indexCount)return;
    raw_register(0,prim);
    auto draw=prepare(prim);if(!draw)return;
    const auto &state=draw->state;
    pglr::CbVu1 vs{};memcpy(vs.C,vu.m,sizeof(vs.C));memcpy(vs.viewScale,vu.viewScale,16);
    memcpy(vs.viewCenter,vu.viewCenter,16);memcpy(vs.limits,vu.limits,16);vs.format=format;
    vs.ndcMap[0]=2.0f*vu.viewScale[0]/draw->size.width;
    vs.ndcMap[1]=2.0f*(vu.viewCenter[0]-state.offset.ofx/16.0f+0.5f/draw->scaleX)/draw->size.width;
    vs.ndcMap[2]=2.0f*vu.viewScale[1]/draw->size.height;
    vs.ndcMap[3]=2.0f*(vu.viewCenter[1]-state.offset.ofy/16.0f+0.5f/draw->scaleY)/draw->size.height;
    unsigned bits=(state.zpsm&15)==0?32:(state.zpsm&15)==1?24:16;vs.zNorm=std::ldexp(1.0f,-(int)bits);
    const Image *flare=nullptr;
    if(part){
        vs.morph=part->morphWeight;lighting(part->lightProg,vs.program,vs.specExp);memcpy(vs.L,part->light,sizeof(vs.L));
        memcpy(vs.hideC,part->hideC,12);vs.hideC[3]=part->hideOn;memcpy(vs.hideH,part->hideH,12);
        if(vs.program==pglr::VU1P_FLARE){
            if(part->flareStripH>0){
                auto strip=targets_.find(part->flareStripBlock);
                if(!strip || part->flareQ<0 || (unsigned)(part->flareQ>>6)>=strip->image.extent.height)return;
                flare=&targets_.sample(*strip);vs.flareGpu=1;vs.flareX=part->flareQ&63;vs.flareY=part->flareQ>>6;
            }else vs.flareO=part->flareResults?(float)(part->flareResults[part->flareIndex]&255):0;
        }
    }
    pglr::Vu1Inst instance{};instance.texW=draw->texW;instance.texH=draw->texH;instance.flat=state.prim.iip?0:1;
    instance.texRect[0]=draw->ps.texX0;instance.texRect[1]=draw->ps.texY0;
    instance.texRect[2]=draw->ps.texInvW;instance.texRect[3]=draw->ps.texInvH;instance.lightBase=-1;
    pglr::vu1_depth(vu,layer,instance);
    const unsigned offset=vu.prog>=0x33e?vu.prog-0x33e:vu.prog-0x320;
    unsigned cull=offset==0x0a?1:offset==0x14?2:0;
    if((vu.viewScale[0]<0)!=(vu.viewScale[1]>0))if(cull)cull=3-cull;
    VkRect2D feedback=draw->scissor;
    if (batch && !draw->depthFrame && (state.date || (draw->ps.flags&pglr::PSF_BLEND_AD)) &&
        format!=1 && format!=2 && vs.program!=pglr::VU1P_FLARE)
        feedback=feedback_bounds(*batch,vs,draw->color->image.extent,draw->scissor);
    // The box spans both morph endpoints. A hidden flare relies on the clipper to drop it.
    const bool morphs=format==1 || format==2;
    const Clipping clipping=batch && draw_.direct_ready() && vs.program!=pglr::VU1P_FLARE &&
        !(morphs && !(vs.morph>=0 && vs.morph<=1)) ? clip_planes(*batch,vs) : Clipping::Needed;
    passes(*draw,[&](PipelineState pipeline,const pglr::CbPs &constants){
        auto ps=constants;ps.flags|=pglr::PSF_INST_RECT;pipeline.flat=!state.prim.iip;
        pipeline.clip=clipping!=Clipping::Inside;
        pipeline.cull=cull==1?VK_CULL_MODE_BACK_BIT:cull==2?VK_CULL_MODE_FRONT_BIT:VK_CULL_MODE_NONE;
        draw_.draw_vu1(context_.commands(),pipeline,vertices,vertexCount,indices,indexCount,vs,instance,ps,
            *draw->image,draw->destination,draw->sampler,flare);
    },&feedback,nullptr,clipping==Clipping::Outside);
}
void GsRenderer::strip(const pglr::CmdStrip &command)
{
    if(command.n<3 || !command.xyz)return;
    std::vector<gt3vif::Vertex> vertices(command.n);
    for(int i=0;i<command.n;i++){
        auto &v=vertices[i];memcpy(v.pos,command.xyz+3*i,12);memcpy(v.pos2,v.pos,12);
        if(command.st){memcpy(v.st,command.st+2*i,8);memcpy(v.st2,v.st,8);}
        uint32_t color=command.rgba?command.rgba[i]:command.constRgba;memcpy(v.rgba,&color,4);memcpy(v.rgba2,&color,4);
    }
    std::vector<uint32_t> indices;unsigned first=0;
    for(int s=0;s<command.nStrips && s<64 && first<vertices.size();s++){
        auto count=std::min<unsigned>(command.lengths[s],vertices.size()-first);strip_indices(indices,first,count);first+=count;
    }
    vu1(command.vu,command.prim,vertices.data(),vertices.size(),indices.data(),indices.size());
}
void GsRenderer::tri16(const pglr::CmdTri16 &command)
{
    if(command.nTris<=0 || !command.xyzw)return;
    std::vector<gt3vif::Vertex> vertices((size_t)command.nTris*3);
    std::vector<uint32_t> indices;
    for(size_t i=0;i<vertices.size();i++){
        auto &v=vertices[i];for(unsigned k=0;k<3;k++)v.pos[k]=v.pos2[k]=(float)command.xyzw[4*i+k];
        if(command.st)for(unsigned k=0;k<2;k++)v.st[k]=v.st2[k]=command.st[2*i+k]/4096.0f;
        uint32_t color=command.rgba?command.rgba[i]:0x80808080;memcpy(v.rgba,&color,4);memcpy(v.rgba2,&color,4);
    }
    for(unsigned t=0;t<(unsigned)command.nTris;t++)indices.insert(indices.end(),{3*t+2,3*t,3*t+1});
    vu1(command.vu,command.prim,vertices.data(),vertices.size(),indices.data(),indices.size());
}
void GsRenderer::model_set_loaded(const void *const *packets, int count, gt3::AssetView file)
{
    for (const auto &entry : gt3vif::modelLayers(packets, count, file)) {
        const void *packet = packets[entry.packet];
        if (entry.layer)
            modelLayers_[packet] = entry.layer;
        else
            modelLayers_.erase(packet);
    }
}

void GsRenderer::model(const pglr::CmdModel &command, const pglr::CmdList &list)
{
    gt3vif::ModelView model;
    if (!model.open(command.part.model, command.file))
        return;
    gt3vif::Mesh temporary;const gt3vif::Mesh *mesh;
    if(command.positions()){
        gt3vif::DecodeOptions options;options.preXyz=command.positions();options.preXyzCount=command.part.preXyzCount;
        if(!gt3vif::decodeModel(model,temporary,options))return;mesh=&temporary;
    } else if (const auto *owner = list.fileOwner(command.file)) {
        const FileModelKey key{command.file.data - (*owner)->data(), command.file.size,
                               static_cast<const uint8_t *>(command.part.model) - command.file.data};
        auto &models = fileModels_[*owner];
        auto [it, inserted] = models.try_emplace(key);
        if (inserted && !gt3vif::decodeModel(model, it->second)) {
            models.erase(it);
            return;
        }
        mesh = &it->second;
    }else{
        auto &cached=models_[command.part.model];
        if(cached.checkedFrame!=textureFrame_){
            auto tableHash=hash_bytes(command.part.model, model.tableBytes());
            bool stale=cached.mesh.vertices.empty() || tableHash!=cached.tableHash;
            uint64_t dataHash=cached.dataHash;
            if(stale || cached.changing || ((textureFrame_+((uintptr_t)command.part.model>>4))&127)==0){
                if (!model_data_hash(model, dataHash)) return;
                if(dataHash!=cached.dataHash){if(!stale)cached.changing=true;stale=true;}
            }
            if(stale){
                if (!gt3vif::decodeModel(model, cached.mesh)) {
                    cached.mesh.clear();
                    return;
                }
                cached.tableHash=tableHash;cached.dataHash=dataHash;
            }
            cached.checkedFrame=textureFrame_;
        }
        mesh=&cached.mesh;
    }
    auto found = modelLayers_.find(command.part.model);
    int layer = found == modelLayers_.end() ? 0 : found->second;
    for(const auto &batch:mesh->batches){
        if(batch.part!=command.part.part || !batch.indexCount)continue;
        auto &indices=modelIndices_;indices.resize(batch.indexCount); // kept between draws: no allocation each
        for(unsigned i=0;i<batch.indexCount;i++)indices[i]=mesh->indices[batch.firstIndex+i]-batch.firstVertex;
        auto prim=(batch.prim&~command.part.primMask)|(command.part.primAttr&command.part.primMask);
        vu1(command.vu,prim,mesh->vertices.data()+batch.firstVertex,batch.vertexCount,indices.data(),indices.size(),
            &command.part,mesh->mode>>5,layer,&batch);
    }
}
}
