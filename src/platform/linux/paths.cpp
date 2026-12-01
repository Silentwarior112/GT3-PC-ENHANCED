#include "platform/paths.h"
#include "platform/disc_image.h"
#include "platform/log.h"
#include "platform/save_folders.h"
#include "platform/linux/host.h"
#include <windows.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <vector>

namespace fs=std::filesystem;
namespace paths {
namespace {
std::string game, data, parent, ini, engine_ini, saves, screenshots, initError;
std::map<std::string,std::string> marker;
fs::path xdg(const char *name,const char *fallback)
{
    if(auto v=getenv(name);v && *v && fs::path(v).is_absolute())return v;
    auto home=getenv("HOME");return fs::path(home?home:".")/fallback;
}
std::string folder(const fs::path &p){return fs::absolute(p).lexically_normal().string()+"/";}
}
bool init(int argc,char **argv)
{
    marker.clear();initError.clear();
    fs::path user=xdg("XDG_DATA_HOME",".local/share")/"gt3pc";
    fs::path config=xdg("XDG_CONFIG_HOME",".config")/"gt3pc";
    for(int i=1;i+1<argc;i++)if(strcmp(argv[i],"--shared")==0)config=argv[++i];
    std::error_code ec;fs::create_directories(user,ec);
    if(ec){initError="Cannot create the game directory: "+ec.message();return false;}
    fs::create_directories(config,ec);
    if(ec){initError="Cannot create the settings directory: "+ec.message();return false;}
    game=folder(user);ini=(config/"gt3pc.ini").string();engine_ini=(config/kEngineIni).string();
    if(!fs::exists(engine_ini))engine_ini=ini;
    saves=game+"saves/";screenshots=game+"screenshots/";
    fs::create_directories(saves,ec);
    if(ec){initError="Cannot create the saves directory: "+ec.message();return false;}
    save_folders::make_defaults(linux_host::wide(saves),linux_host::wide(engine_ini));
    std::vector<fs::path> candidates;
    for(int i=1;i+1<argc;i++)if(strcmp(argv[i],"--data")==0) {
        fs::path p=argv[++i];candidates.push_back(p);
        for(auto suffix:{"data_US","data_EU","data_JP","data"})candidates.push_back(p/suffix);
    }
    char selected[256];
    char selectedPath[4096];
    GetPrivateProfileStringA("Game","Data","",selectedPath,sizeof(selectedPath),engine_ini.c_str());
    if(*selectedPath)candidates.push_back(selectedPath);
    GetPrivateProfileStringA("Game","Disc","",selected,sizeof(selected),engine_ini.c_str());
    if(*selected && !strpbrk(selected,"/\\:"))candidates.push_back(user/kDiscsFolder/selected);
    GetPrivateProfileStringA("Game","Version","",selected,sizeof(selected),engine_ini.c_str());
    if(*selected && !strpbrk(selected,"/\\:"))candidates.push_back(user/(std::string("data_")+selected));
    for(auto base:{user,fs::path(linux_host::exe_folder())})
        for(auto suffix:{"data_US","data_EU","data_JP","data"})candidates.push_back(base/suffix);
    candidates.push_back(fs::path(linux_host::exe_folder())/"../../gt3_disc/files/data");
    for(auto &candidate:candidates) {
        std::ifstream stream(candidate/kInstallMarker);if(!stream)continue;
        data=folder(candidate);parent=folder(fs::absolute(candidate).lexically_normal().parent_path());
        std::string line;
        while(std::getline(stream,line)) {
            if(!line.empty() && line.back()=='\r')line.pop_back();
            auto split=line.find(' ');if(split!=line.npos)marker[line.substr(0,split)]=line.substr(split+1);
        }
        pclog::write("data: %s",data.c_str());
        auto image=install_info("image");
        if(!image.empty() && !disc_image::mount(image,install_info("volume"),install_info("language"),&initError))
            return false;
        return true;
    }
    data.clear();parent.clear();
    initError="Game data was not found. Install your disc with gt3launcher --install <disc.iso>, or use --data <installed data folder>.";
    return false;
}
const std::string &init_error(){return initError;}
const std::string &ini_path(){return ini;}
const std::string &engine_ini_path(){return engine_ini;}
const std::string &game_dir(){return game;}
const std::string &data_folder(){return data;}
const std::string &data_dir(){return parent;}
const std::string &saves_dir(){return saves;}
const std::string &screenshots_dir(){return screenshots;}
std::string install_info(const char *key){auto it=marker.find(key);return it==marker.end()?"":it->second;}
}
