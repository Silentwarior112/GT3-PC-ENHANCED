#include "engine/media/native/mp4_movie.h"
#include "platform/linux/host.h"
#include "platform/log.h"
#include "platform/fpu.h"
extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#include <libswscale/swscale.h>
#include <libswresample/swresample.h>
}
#include <algorithm>
#include <climits>
#include <memory>

namespace {
constexpr AVRational timebase{1,10000000};
struct Reader {
    AVFormatContext *format=nullptr;
    AVCodecContext *codec=nullptr;
    AVFrame *frame=av_frame_alloc();
    AVPacket *packet=av_packet_alloc();
    SwsContext *scale=nullptr;
    SwrContext *resample=nullptr;
    int stream=-1;
    bool draining=false;
    int64_t index=0;
    ~Reader(){sws_freeContext(scale);swr_free(&resample);av_packet_free(&packet);av_frame_free(&frame);
        avcodec_free_context(&codec);avformat_close_input(&format);}
    bool next()
    {
        for(;;) {
            int rc=avcodec_receive_frame(codec,frame);
            if(rc==0)return true;
            if(rc!=AVERROR(EAGAIN) || draining)return false;
            do {rc=av_read_frame(format,packet);if(rc<0)break;
                if(packet->stream_index==stream)break;av_packet_unref(packet);
            }while(true);
            if(rc<0){draining=true;rc=avcodec_send_packet(codec,nullptr);}
            else {rc=avcodec_send_packet(codec,packet);av_packet_unref(packet);}
            if(rc<0)return false;
        }
    }
    int64_t timestamp() const
    {
        auto value=frame->best_effort_timestamp;
        if(value!=AV_NOPTS_VALUE)return av_rescale_q(value,format->streams[stream]->time_base,timebase);
        auto rate=av_guess_frame_rate(format,format->streams[stream],nullptr);
        return rate.num>0?av_rescale_q(index,av_inv_q(rate),timebase):index*10000000/30;
    }
    bool seek(int64_t value)
    {
        auto target=av_rescale_q(value,timebase,format->streams[stream]->time_base);
        if(av_seek_frame(format,stream,target,AVSEEK_FLAG_BACKWARD)<0)return false;
        avcodec_flush_buffers(codec);av_packet_unref(packet);draining=false;index=0;
        if(resample){swr_close(resample);if(swr_init(resample)<0)return false;}
        return true;
    }
};
Reader *state(IMFSourceReader *r){return reinterpret_cast<Reader *>(r);}
std::unique_ptr<Reader> open_reader(const char *path,AVMediaType type)
{
    auto r=std::make_unique<Reader>();auto p=linux_host::path(path);
    int rc=avformat_open_input(&r->format,p.c_str(),nullptr,nullptr);
    if(rc>=0)rc=avformat_find_stream_info(r->format,nullptr);
    const AVCodec *decoder=nullptr;
    if(rc>=0)rc=av_find_best_stream(r->format,type,-1,-1,&decoder,0);
    if(rc<0){char message[256];av_strerror(rc,message,sizeof(message));pclog::write("media: %s: %s",path,message);return {};}
    r->stream=rc;r->codec=avcodec_alloc_context3(decoder);
    if(!r->frame || !r->packet || !r->codec)return {};
    if(avcodec_parameters_to_context(r->codec,r->format->streams[r->stream]->codecpar)<0)return {};
    r->codec->thread_count=4;r->codec->max_pixels=(512u<<20)/4;
    if(avcodec_open2(r->codec,decoder,nullptr)<0)return {};
    return r;
}
}
namespace gt3media {
MfScope::MfScope(){mf_=true;}
MfScope::~MfScope()=default;
int64_t mp4_duration(const char *path)
{
    fpu::DefaultFpuMode normal;
    AVFormatContext *f=nullptr;auto p=linux_host::path(path);
    if(avformat_open_input(&f,p.c_str(),nullptr,nullptr)<0)return -1;
    avformat_find_stream_info(f,nullptr);
    int64_t duration=f->duration==AV_NOPTS_VALUE?-1:av_rescale_q(f->duration,AV_TIME_BASE_Q,timebase);
    avformat_close_input(&f);return duration;
}
Mp4VideoReader::~Mp4VideoReader(){close();}
void Mp4VideoReader::close(){fpu::DefaultFpuMode normal;delete state(reader_);reader_=nullptr;pixels_.clear();w_=h_=0;}
bool Mp4VideoReader::open(const char *path)
{
    fpu::DefaultFpuMode normal;
    close();auto r=open_reader(path,AVMEDIA_TYPE_VIDEO);if(!r)return false;
    reader_=reinterpret_cast<IMFSourceReader *>(r.release());return read_type();
}
bool Mp4VideoReader::read_type()
{
    auto r=state(reader_);w_=r->codec->width;h_=r->codec->height;
    auto aspect=av_guess_sample_aspect_ratio(r->format,r->format->streams[r->stream],r->frame);
    par_=aspect.num>0 && aspect.den>0?av_q2d(aspect):1.0;
    return w_>0 && h_>0 && w_<=16384 && h_<=16384 && (uint64_t)w_*h_*4<=(512u<<20);
}
bool Mp4VideoReader::next(int64_t *time,const uint8_t **pixels)
{
    fpu::DefaultFpuMode normal;
    auto r=state(reader_);if(!r || !r->next() || !read_type())return false;
    w_=r->frame->width;h_=r->frame->height;
    pixels_.resize((size_t)w_*h_*4);
    r->scale=sws_getCachedContext(r->scale,w_,h_,(AVPixelFormat)r->frame->format,w_,h_,AV_PIX_FMT_BGRA,
                                SWS_BILINEAR,nullptr,nullptr,nullptr);
    if(!r->scale)return false;
    uint8_t *dst[]={pixels_.data()};int pitch[]={w_*4};
    if(sws_scale(r->scale,r->frame->data,r->frame->linesize,0,h_,dst,pitch)!=h_)return false;
    *time=r->timestamp();++r->index;*pixels=pixels_.data();return true;
}
bool Mp4VideoReader::seek(int64_t time){fpu::DefaultFpuMode normal;auto r=state(reader_);return r && r->seek(time);}
Mp4AudioReader::~Mp4AudioReader(){close();}
void Mp4AudioReader::close(){fpu::DefaultFpuMode normal;delete state(reader_);reader_=nullptr;rate_=channels_=0;skipTo_=-1;}
bool Mp4AudioReader::open(const wchar_t *p){return open(linux_host::utf8(p).c_str());}
bool Mp4AudioReader::open(const char *path)
{
    fpu::DefaultFpuMode normal;
    close();auto r=open_reader(path,AVMEDIA_TYPE_AUDIO);if(!r)return false;
    rate_=r->codec->sample_rate;channels_=std::min(2,r->codec->ch_layout.nb_channels);
    if(rate_<=0 || channels_<1)return false;
    AVChannelLayout layout;av_channel_layout_default(&layout,channels_);
    int rc=swr_alloc_set_opts2(&r->resample,&layout,AV_SAMPLE_FMT_S16,rate_,&r->codec->ch_layout,
                              r->codec->sample_fmt,rate_,0,nullptr);
    av_channel_layout_uninit(&layout);
    if(rc<0 || swr_init(r->resample)<0)return false;
    reader_=reinterpret_cast<IMFSourceReader *>(r.release());return true;
}
bool Mp4AudioReader::rewind(){return seek(0);}
bool Mp4AudioReader::seek(int64_t t)
{fpu::DefaultFpuMode normal;auto r=state(reader_);if(!r || !r->seek(t))return false;skipTo_=t>0?t:-1;return true;}
bool Mp4AudioReader::next(std::vector<int16_t> &out)
{
    fpu::DefaultFpuMode normal;
    auto r=state(reader_);if(!r)return false;
    for(;;) {
        bool have=r->next();int cap=have?swr_get_out_samples(r->resample,r->frame->nb_samples):swr_get_out_samples(r->resample,0);
        if(cap<=0)return false;
        std::vector<int16_t> pcm((size_t)cap*channels_);uint8_t *dst[]={(uint8_t *)pcm.data()};
        int n=swr_convert(r->resample,dst,cap,have?(const uint8_t **)r->frame->extended_data:nullptr,have?r->frame->nb_samples:0);
        if(n<=0)return false;
        int first=0;
        if(skipTo_>=0 && have){auto ahead=skipTo_-r->timestamp();first=(int)std::min<int64_t>(n,std::max<int64_t>(0,ahead*rate_/10000000));if(first<n)skipTo_=-1;}
        if(first<n){out.insert(out.end(),pcm.begin()+(size_t)first*channels_,pcm.begin()+(size_t)n*channels_);return true;}
    }
}
}
