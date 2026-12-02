#include <windows.h>
#include "launcher/install.h"
#include "launcher/util.h"
#include "platform/paths.h"
#include "platform/linux/host.h"
#include <cstdio>
#include <filesystem>
#include <string>
#include <unistd.h>

namespace {
struct Progress:install::Listener {
    int last=-1;
    void phase(const std::wstring &text)override{fprintf(stderr,"%s\n",util::narrow(text).c_str());last=-1;}
    void progress(uint64_t done,uint64_t total)override{
        int percent=total?(int)(done*100/total):0;
        if(percent!=last && percent%10==0){fprintf(stderr,"%d%%\n",percent);last=percent;}
    }
};
void help()
{
    puts("Open Tourist 3 Linux launcher\n"
         "  gt3launcher --install <disc.iso|disc.chd> [--data-root <folder>] [--play]\n"
         "  gt3launcher --disc <disc.iso|disc.chd> [--data-root <folder>] [--play]\n"
         "  gt3launcher --play [--data <installed data folder>]\n\n"
         "--install extracts and converts your disc. --disc prepares direct disc playback.\n"
         "Game settings and controller bindings are available in the game's F2 menu.");
}
}
int main(int argc,char **argv)
{
    std::string image,root,data;bool direct=false,play=false;
    for(int i=1;i<argc;i++) {
        std::string arg=argv[i];
        if(arg=="--help"){help();return 0;}
        if(arg=="--play"){play=true;continue;}
        if((arg=="--install" || arg=="--disc" || arg=="--data-root" || arg=="--data") && i+1<argc) {
            auto value=argv[++i];
            if(arg=="--install" || arg=="--disc"){image=value;direct=arg=="--disc";}
            else if(arg=="--data-root")root=value;else data=value;
        }else{fprintf(stderr,"Unknown or incomplete argument: %s\n",arg.c_str());return 2;}
    }
    if(argc==1){help();return 0;}
    paths::init(argc,argv);
    if(root.empty())root=paths::game_dir();
    root=std::filesystem::absolute(root).lexically_normal().string();
    if(!image.empty()) {
        std::wstring message;install::Result result;
        if(direct) {
            install::DiscFolder folder;
            result=install::prepare_disc(util::widen(image),util::widen(root),&folder,&message);
            if(result==install::Result::ok)data=(std::filesystem::path(root)/"discs"/util::narrow(folder.name)).string();
        }else {
            iso9660::Image disc;install::DiscInfo info;bool wrong=false;
            if(!disc.open(util::widen(image),&message) || !install::check_disc(disc,&info,&message,&wrong)) {
                fprintf(stderr,"%s\n",util::narrow(message).c_str());return 1;
            }
            Progress progress;
            result=install::install_from_iso(util::widen(image),util::widen(root),progress,&message);
            if(result==install::Result::ok)data=(std::filesystem::path(root)/util::narrow(info.data)).string();
        }
        fprintf(stderr,"%s\n",util::narrow(message).c_str());
        if(result!=install::Result::ok)return 1;
        WritePrivateProfileStringA("Game","Data",data.c_str(),paths::engine_ini_path().c_str());
        printf("Ready: %s\n",data.c_str());
    }
    if(play) {
        auto binary=linux_host::exe_folder()+"gt3pc_vk";
        if(data.empty())execl(binary.c_str(),binary.c_str(),(char *)nullptr);
        else execl(binary.c_str(),binary.c_str(),"--data",data.c_str(),(char *)nullptr);
        perror("Cannot start gt3pc_vk");return 1;
    }
    return 0;
}
