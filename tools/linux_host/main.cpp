#include <windows.h>
#include "platform/fpu.h"
#include "platform/linux/host.h"
#include "platform/pc_time.h"
#include "platform/png_image.h"
#include "platform/sqlite_file.h"
#include "platform/ui_text.h"
#include "engine/media/native/mp4_movie.h"
#include "launcher/databases.h"
#include "types.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>

static_assert(sizeof(void * EE_PTR)==4 && sizeof(u64)==8 && alignof(u64)==8,"EE data layout");
static int failures;
void check(bool ok,const char *what){printf("%s %s\n",ok?"ok  ":"FAIL",what);if(!ok)++failures;}

// Run the launcher's write, verify and rename steps across the Win32 and SQLite file APIs.
bool convert_text_database(const std::filesystem::path &root)
{
    auto data = root / "Garáge";
    auto text = data / "text";
    std::filesystem::create_directories(text);
    auto source = text / "realtime.dat";
    const char mltx[] = {
        'M','L','T','X', 2,0,0,0, 30,0,0,0, 1,0,0,0, 2,0,0,0,
        28,0,0,0, 0,0,0,0, 'K',0, 'a',0,'b',0,'c',0,'d',0,'e',0,'f',0,'g',0
    };
    if (!std::ofstream(source, std::ios::binary).write(mltx, sizeof(mltx)))
        return false;
    std::wstring message;
    const auto wide = linux_host::wide(data.string());
    const auto database = wide + L"\\text\\realtime.sqlite3";
    std::string pages, error;
    return databases::convert(wide, &message) && !std::filesystem::exists(source) &&
           sqlite_file::read(database.c_str(), &pages, &error) == sqlite_file::Result::ok;
}

int main(int argc,char **argv)
{
    char temporary[]="/tmp/gt3pc-host-XXXXXX";auto dir=mkdtemp(temporary);
    if(!dir)return 1;
    std::string root=std::string(dir)+"/";
    check(convert_text_database(root), "launcher converts the realtime database in its Unicode data directory");
    auto filename=root+"Garáge-日本語.bin";
    auto wide=linux_host::wide(filename);
    check(linux_host::utf8(wide)==filename,"UTF-8 paths round-trip through wide host interfaces");
    HANDLE file=CreateFileW(wide.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_ALWAYS,0,nullptr);
    check(file!=INVALID_HANDLE_VALUE,"Unicode file created");
    if(file!=INVALID_HANDLE_VALUE) {
        const uint64_t offset=(1ull<<32)+17;OVERLAPPED at{};at.Offset=(DWORD)offset;at.OffsetHigh=(DWORD)(offset>>32);
        DWORD done=0;char written='G',read=0;
        check(WriteFile(file,&written,1,&done,&at) && done==1,"positioned write beyond 4 GB");
        check(ReadFile(file,&read,1,&done,&at) && done==1 && read=='G',"positioned read beyond 4 GB");
        LARGE_INTEGER size{};check(GetFileSizeEx(file,&size) && (uint64_t)size.QuadPart==offset+1,"64-bit file size");
        CloseHandle(file);
    }
    auto ini=root+"settings.ini";
    {std::ofstream f(ini);f<<"; keep this comment\n[Display]\nWidth=640\n[Other]\nUntouched=yes\n";}
    char value[128];
    check(WritePrivateProfileStringA("display","Width","1280",ini.c_str()),"INI key updated without losing other sections");
    GetPrivateProfileStringA("DISPLAY","width","",value,sizeof(value),ini.c_str());
    check(strcmp(value,"1280")==0,"INI lookup is case insensitive");
    WritePrivateProfileStringA("Display","Height","960",ini.c_str());
    GetPrivateProfileStringA("Other","Untouched","",value,sizeof(value),ini.c_str());
    check(strcmp(value,"yes")==0,"INI insert preserves following sections");
    WritePrivateProfileStringA("Display","Width",nullptr,ini.c_str());
    GetPrivateProfileStringA("Display","Width","missing",value,sizeof(value),ini.c_str());
    check(strcmp(value,"missing")==0,"INI key deletion restores the default");
    auto original=fpu::mode();fpu::set_game_mode();auto game=fpu::mode();
    check((game&0xc00)==0xc00 && ((game>>16)&0xe040)==0xe040,"game threads truncate and flush denormals");
    {fpu::DefaultFpuMode normal;auto mode=fpu::mode();check((mode&0xc00)==0 && ((mode>>16)&0xe040)==0,"native calls restore normal floating-point controls");
        {fpu::ScopedFpuMode callback(game);check((fpu::mode()&0xc00)==0xc00,"callback temporarily restores game rounding");}}
    check((fpu::mode()&0xc00)==0xc00,"floating-point guards restore their caller");fpu::set_mode(original);
    auto event=CreateEventA(nullptr,false,false,nullptr);
    std::thread signal([&]{Sleep(15);SetEvent(event);});
    check(WaitForSingleObject(event,1000)==WAIT_OBJECT_0,"event wakes a waiting thread");signal.join();
    check(WaitForSingleObject(event,0)==WAIT_TIMEOUT,"automatic event resets after its waiter");CloseHandle(event);
    alignas(8) std::atomic<uint64_t> counter{0};
    std::thread publish([&]{Sleep(15);counter.store(1ull<<32);WakeByAddressAll(&counter);});
    uint64_t expected=0;
    check(WaitOnAddress(&counter,&expected,sizeof(expected),1000) && counter.load()==(1ull<<32),"64-bit address wait observes changes in the high word");publish.join();
    auto thread=CreateThread(nullptr,0,[](void *)->DWORD{Sleep(15);return 0;},nullptr,0,nullptr);
    check(thread && WaitForSingleObject(thread,1000)==WAIT_OBJECT_0,"native thread completion can be joined through its handle");CloseHandle(thread);
    std::vector<uint8_t> image={255,0,0,255,0,255,0,128,0,0,255,0,12,34,56,78,98,76,54,32,1,2,3,4},decoded;
    auto png=linux_host::wide(root+"picture.png");
    check(png_image::encode_file(png,image.data(),3,2,1.25,true),"PNG screenshot encoded atomically");
    std::ifstream pngFile(root+"picture.png",std::ios::binary);std::vector<char> bytes((std::istreambuf_iterator<char>(pngFile)),{});
    int w=0,h=0;double aspect=0;
    check(png_image::decode(bytes.data(),bytes.size(),&decoded,&w,&h,&aspect) && w==3 && h==2 && decoded==image
          && std::fabs(aspect-1.25)<0.0001,"PNG pixels, alpha and pixel aspect round-trip");
    check(trf(L"%s %d",L"日本語",7)==L"日本語 7","wide translated format strings retain Windows-compatible string semantics");
    setenv("TZ","Europe/Zurich",1);tzset();uint8_t clock[]={0,0,0x30,0x10,0,0x31,0x03,0x24};
    pctime::bcd_jst_to_local(clock);check(clock[3]==3 && clock[2]==0x30 && clock[5]==0x31,"PS2 RTC conversion applies local daylight saving time");
    if(argc>1) {
        gt3media::MfScope scope;gt3media::Mp4VideoReader video;
        check(video.open(argv[1]),"MP4 video opened by native FFmpeg");
        int64_t stamp=-1,previous=-1;const uint8_t *pixels=nullptr;int frames=0;
        while(video.next(&stamp,&pixels)){if(stamp<previous)++failures;previous=stamp;++frames;}
        check(frames==30,"H.264 video frames decoded with ordered timestamps");
        check(video.seek(0) && video.next(&stamp,&pixels) && stamp==0,"video decoder seeks after EOF");
        gt3media::Mp4AudioReader audio;check(audio.open(argv[1]),"AAC audio opened by native FFmpeg");
        std::vector<int16_t> pcm;while(audio.next(pcm)){}
        check(audio.rate()==48000 && audio.channels()==2 && pcm.size()>=96000 && pcm.size()<100000,"AAC decoded to interleaved stereo PCM");
        pcm.clear();check(audio.seek(5000000) && audio.next(pcm) && !pcm.empty(),"audio seeks to a sample after EOF");
    }
    std::filesystem::remove_all(root);
    return failures?1:0;
}
