#pragma once
#include <string>
#include <functional>
namespace linux_host {
std::string path(std::string value);
std::string utf8(const std::wstring &value);
std::wstring wide(const std::string &value);
std::string exe_folder();
int virtual_key(int scancode);
int scancode(int virtualKey);
void set_close_handler(void (*handler)());
void on_main(std::function<void()> function);
}
