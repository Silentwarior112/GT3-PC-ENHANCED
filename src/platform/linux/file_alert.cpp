#include "platform/file_alert.h"
#include "platform/settings_menu.h"
#include <mutex>
namespace file_alert {
void show(const std::vector<std::string> &files)
{
    static std::mutex mutex;static std::vector<std::string> previous;
    std::lock_guard<std::mutex> lock(mutex);
    if(files==previous)return;
    previous=files;
    if(!files.empty())settings_menu::notice(("Waiting for the file to become available: "+files.front()).c_str(),5.0);
}
void leave_fullscreen(){}
}
