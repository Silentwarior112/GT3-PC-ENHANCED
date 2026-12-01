#include "platform/log.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace pclog {
namespace {
std::mutex mutex;
FILE *file = nullptr;
bool console = true;

void emit(const char *text, size_t size)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (file) {
        fwrite(text, 1, size, file);
        fflush(file);
    }
    if (console) {
        fwrite(text, 1, size, stderr);
        fflush(stderr);
    }
}
}

void open(const char *path)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (file)
        fclose(file);
    file = fopen(path, "wb");
}
void close()
{
    std::lock_guard<std::mutex> lock(mutex);
    if (file)
        fclose(file);
    file = nullptr;
}
void open_console() { console = true; }
void raw(const char *text, int size)
{
    if (size > 0)
        emit(text, (size_t)size);
}
void vwrite(const char *fmt, va_list args)
{
    char buf[4096];
    int n = vsnprintf(buf, sizeof(buf) - 1, fmt, args);
    if (n < 0)
        return;
    size_t size = (size_t)n < sizeof(buf) - 1 ? (size_t)n : sizeof(buf) - 2;
    if (!size || buf[size - 1] != '\n')
        buf[size++] = '\n';
    emit(buf, size);
}
void write(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    vwrite(fmt, args);
    va_end(args);
}
[[noreturn]] void fatal(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    vwrite(fmt, args);
    va_end(args);
    close();
    std::exit(EXIT_FAILURE);
}
}
