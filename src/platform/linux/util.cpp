#include "launcher/util.h"
#include "platform/linux/host.h"
#include <filesystem>
#include <sstream>
#include <iomanip>
#include <system_error>
namespace util {
std::wstring system_error_text(unsigned long code){return linux_host::wide(std::system_category().message((int)code));}
std::wstring format_size(uint64_t bytes)
{
    std::wostringstream out;
    if(bytes>=1ull<<30)out<<std::fixed<<std::setprecision(2)<<(double)bytes/(1ull<<30)<<L" GB";
    else if(bytes>=1ull<<20)out<<(bytes>>20)<<L" MB";
    else if(bytes>=1024)out<<(bytes>>10)<<L" KB";
    else out<<bytes<<L" bytes";
    return out.str();
}
std::wstring exe_folder(){return linux_host::wide(linux_host::exe_folder());}
std::wstring with_slash(std::wstring p){if(!p.empty() && p.back()!=L'/' && p.back()!=L'\\')p+=L'/';return p;}
bool make_folders(const std::wstring &p){std::error_code ec;auto path=linux_host::path(linux_host::utf8(p));std::filesystem::create_directories(path,ec);return !ec && std::filesystem::is_directory(path);}
std::wstring widen(const std::string &s){return linux_host::wide(s);}
std::string narrow(const std::wstring &s){return linux_host::utf8(s);}
std::string native_path(const std::wstring &path)
{
    return linux_host::path(linux_host::utf8(path));
}
std::wstring choose_folder(void *,const wchar_t *,const wchar_t *,const std::wstring &){return {};}
}
