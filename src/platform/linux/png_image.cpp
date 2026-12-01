#include "platform/png_image.h"
#include "platform/fpu.h"
#include "platform/linux/host.h"
extern "C" {
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
}
#include <cmath>
#include <cstring>
#include <climits>
#include <fcntl.h>
#include <unistd.h>

namespace png_image {
bool decode(const void *data,size_t size,std::vector<uint8_t> *rgba,int *w,int *h,double *aspect)
{
    fpu::DefaultFpuMode normal;
    if(!data || size<8 || size>INT_MAX)return false;
    auto bytes=(const uint8_t *)data;
    AVCodecID id=memcmp(bytes,"\x89PNG\r\n\x1a\n",8)==0?AV_CODEC_ID_PNG:
        bytes[0]==0xff && bytes[1]==0xd8?AV_CODEC_ID_MJPEG:AV_CODEC_ID_NONE;
    auto decoder=avcodec_find_decoder(id);if(!decoder)return false;
    auto ctx=avcodec_alloc_context3(decoder);auto frame=av_frame_alloc();auto packet=av_packet_alloc();
    bool ok=ctx && frame && packet;
    if(ok){ctx->max_pixels=kMaxBytes/4;ok=avcodec_open2(ctx,decoder,nullptr)>=0 && av_new_packet(packet,(int)size)>=0;}
    if(ok){memcpy(packet->data,data,size);ok=avcodec_send_packet(ctx,packet)>=0 && avcodec_receive_frame(ctx,frame)>=0;}
    if(ok)ok=frame->width>0 && frame->height>0 && frame->width<=kMaxSide && frame->height<=kMaxSide
        && (uint64_t)frame->width*frame->height*4<=kMaxBytes;
    if(ok){
        *w=frame->width;*h=frame->height;rgba->resize((size_t)*w * *h *4);
        auto scale=sws_getContext(*w,*h,(AVPixelFormat)frame->format,*w,*h,AV_PIX_FMT_RGBA,SWS_POINT,nullptr,nullptr,nullptr);
        uint8_t *dst[]={rgba->data()};int pitch[]={*w*4};
        ok=scale && sws_scale(scale,frame->data,frame->linesize,0,*h,dst,pitch)==*h;
        sws_freeContext(scale);
        if(aspect)*aspect=frame->sample_aspect_ratio.num>0 && frame->sample_aspect_ratio.den>0?av_q2d(frame->sample_aspect_ratio):1.0;
    }
    av_packet_free(&packet);av_frame_free(&frame);avcodec_free_context(&ctx);return ok;
}
bool encode_file(const std::wstring &path,const uint8_t *rgba,int w,int h,double aspect,bool alpha)
{
    fpu::DefaultFpuMode normal;
    if(!rgba || w<=0 || h<=0 || w>kMaxSide || h>kMaxSide || (uint64_t)w*h*4>kMaxBytes || !std::isfinite(aspect) || aspect<=0)return false;
    auto encoder=avcodec_find_encoder(AV_CODEC_ID_PNG);if(!encoder)return false;
    auto ctx=avcodec_alloc_context3(encoder);auto frame=av_frame_alloc();auto packet=av_packet_alloc();
    bool ok=ctx && frame && packet;
    if(ok){ctx->width=w;ctx->height=h;ctx->pix_fmt=alpha?AV_PIX_FMT_RGBA:AV_PIX_FMT_RGB24;
        ctx->time_base={1,1};ctx->sample_aspect_ratio=av_d2q(aspect,1000000);
        ok=avcodec_open2(ctx,encoder,nullptr)>=0;
    }
    if(ok){frame->width=w;frame->height=h;frame->format=ctx->pix_fmt;frame->sample_aspect_ratio=ctx->sample_aspect_ratio;ok=av_frame_get_buffer(frame,1)>=0;}
    if(ok){
        for(int y=0;y<h;y++)for(int x=0;x<w;x++)
            memcpy(frame->data[0]+y*frame->linesize[0]+x*(alpha?4:3),rgba+((size_t)y*w+x)*4,alpha?4:3);
        ok=avcodec_send_frame(ctx,frame)>=0 && avcodec_receive_packet(ctx,packet)>=0;
    }
    if(ok){
        auto dst=linux_host::path(linux_host::utf8(path)),tmp=dst+".tmp-XXXXXX";int fd=mkstemp(tmp.data());ok=fd>=0;
        size_t done=0;
        while(ok && done<(size_t)packet->size){auto n=write(fd,packet->data+done,packet->size-done);
            if(n<0 && errno==EINTR)continue;if(n<=0)ok=false;else done+=(size_t)n;}
        if(fd>=0){if(ok)ok=fsync(fd)==0;if(close(fd)!=0)ok=false;}
        if(ok)ok=rename(tmp.c_str(),dst.c_str())==0;
        if(!ok)unlink(tmp.c_str());
    }
    av_packet_free(&packet);av_frame_free(&frame);avcodec_free_context(&ctx);return ok;
}
Session::Session():com_(false),wic_(nullptr){}
Session::~Session()=default;
bool Session::decode(const void *d,size_t n,std::vector<uint8_t> *p,int *w,int *h,double *a){return png_image::decode(d,n,p,w,h,a);}
bool Session::encode_file(const std::wstring &p,const uint8_t *d,int w,int h,double a,bool alpha){return png_image::encode_file(p,d,w,h,a,alpha);}
}
