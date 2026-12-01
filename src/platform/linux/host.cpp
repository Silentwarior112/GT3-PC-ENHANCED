#include <windows.h>
#include "platform/linux/host.h"
#include "platform/fpu.h"
#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iconv.h>
#include <execinfo.h>
#include <memory>
#include <mutex>
#include <poll.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <sys/eventfd.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <linux/futex.h>
#include <thread>
#include <time.h>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;
namespace {
thread_local DWORD error;
std::atomic<void (*)()> close_handler{nullptr};
DWORD os_error(int e)
{
    switch (e) {
    case 0: return ERROR_SUCCESS;
    case ENOENT: return ERROR_FILE_NOT_FOUND;
    case ENOTDIR: return ERROR_PATH_NOT_FOUND;
    case EACCES: case EPERM: return ERROR_ACCESS_DENIED;
    case EEXIST: return ERROR_ALREADY_EXISTS;
    default: return (DWORD)e;
    }
}
BOOL result(bool ok) { error = ok ? ERROR_SUCCESS : os_error(errno); return ok; }

struct ThreadState {
    pthread_t thread{};std::atomic<DWORD> tid{0};
    std::mutex mutex;std::condition_variable done;bool finished=false;
};
struct AddressWait {std::mutex mutex;std::condition_variable cv;};
AddressWait addressWaits[64];
AddressWait &address_wait(const void *p){return addressWaits[((uintptr_t)p>>3)%64];}
struct Handle {
    enum Kind { file, event, thread, find } kind;
    int fd = -1;
    bool manual = false;
    std::shared_ptr<ThreadState> state;
    std::vector<fs::directory_entry> entries;
    size_t next = 0;
    explicit Handle(Kind k) : kind(k) {}
};
Handle *handle(HANDLE h)
{
    return h && h != INVALID_HANDLE_VALUE && h != (HANDLE)(intptr_t)-2 ? static_cast<Handle *>(h) : nullptr;
}

constexpr int64_t filetime_epoch = 11644473600LL;
FILETIME filetime(int64_t seconds, long ns = 0)
{
    uint64_t value = (uint64_t)(seconds + filetime_epoch) * 10000000 + ns / 100;
    return {(DWORD)value, (DWORD)(value >> 32)};
}
int64_t seconds(const FILETIME &t)
{
    return (int64_t)(((uint64_t)t.dwHighDateTime << 32) | t.dwLowDateTime) / 10000000 - filetime_epoch;
}
void systemtime(const tm &t, SYSTEMTIME *out)
{
    *out = {(WORD)(t.tm_year + 1900), (WORD)(t.tm_mon + 1), (WORD)t.tm_wday,
            (WORD)t.tm_mday, (WORD)t.tm_hour, (WORD)t.tm_min, (WORD)t.tm_sec, 0};
}
tm calendar(const SYSTEMTIME &t)
{
    tm out = {};
    out.tm_year = t.wYear - 1900; out.tm_mon = t.wMonth - 1; out.tm_mday = t.wDay;
    out.tm_hour = t.wHour; out.tm_min = t.wMinute; out.tm_sec = t.wSecond;
    return out;
}

const char *codepage(UINT cp)
{
    switch (cp) {
    case CP_ACP: case CP_UTF8: return "UTF-8";
    case 20932: return "EUC-JP";
    case 932: return "CP932";
    case 1252: return "WINDOWS-1252";
    default: return nullptr;
    }
}
std::string convert(const void *input, size_t bytes, const char *from, const char *to, bool *ok)
{
    *ok = false;
    if (!from || !to)
        return {};
    iconv_t converter = iconv_open(to, from);
    if (converter == (iconv_t)-1)
        return {};
    std::string out(bytes * 4 + 32, '\0');
    char *in = (char *)input, *dst = out.data();
    size_t remaining = out.size();
    *ok = iconv(converter, &in, &bytes, &dst, &remaining) != (size_t)-1;
    iconv_close(converter);
    if (!*ok)
        return {};
    out.resize(out.size() - remaining);
    return out;
}

std::mutex ini_mutex;
std::string trim(std::string s)
{
    auto first = s.find_first_not_of(" \t\r\n");
    return first == s.npos ? std::string() : s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}
bool same(const std::string &a, const char *b) { return b && strcasecmp(a.c_str(), b) == 0; }
struct IniLine { std::string text, section, key, value; bool header = false; };
std::vector<IniLine> ini_read(const char *path)
{
    std::ifstream stream(linux_host::path(path));
    std::vector<IniLine> lines;
    std::string text, section;
    while (std::getline(stream, text)) {
        if (lines.empty() && text.compare(0, 3, "\xef\xbb\xbf") == 0)
            text.erase(0, 3);
        if (!text.empty() && text.back() == '\r') text.pop_back();
        IniLine line; line.text = text;
        auto t = trim(text);
        if (t.size() > 1 && t.front() == '[' && t.back() == ']') {
            section = trim(t.substr(1, t.size() - 2));
            line.header = true;
        } else if (!t.empty() && t.front() != ';' && t.front() != '#') {
            auto eq = t.find('=');
            if (eq != t.npos) {
                line.key = trim(t.substr(0, eq));
                line.value = trim(t.substr(eq + 1));
                if (line.value.size() >= 2 && (line.value.front() == '\'' || line.value.front() == '"')
                    && line.value.front() == line.value.back())
                    line.value = line.value.substr(1, line.value.size() - 2);
            }
        }
        line.section = section;
        lines.push_back(std::move(line));
    }
    return lines;
}
std::string ini_value(const char *section, const char *key, const char *fallback, const char *path)
{
    std::lock_guard<std::mutex> lock(ini_mutex);
    for (auto &line : ini_read(path))
        if (!line.key.empty() && same(line.section, section) && same(line.key, key))
            return line.value;
    return fallback ? fallback : "";
}
template<class C> DWORD copy_string(const std::basic_string<C> &s, C *dst, DWORD cap)
{
    if (!dst || !cap) return 0;
    size_t count = std::min(s.size(), (size_t)cap - 1);
    std::copy_n(s.data(), count, dst); dst[count] = 0;
    return (DWORD)count;
}
template<class Data> bool find_next(Handle *h, Data *out)
{
    if (!h || h->kind != Handle::find || h->next == h->entries.size()) {
        error = ERROR_NO_MORE_FILES; return false;
    }
    auto &entry = h->entries[h->next++];
    struct stat st{};
    if (stat(entry.path().c_str(), &st) != 0) st = {};
    *out = {};
    out->dwFileAttributes = S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
    std::error_code ec;
    if (entry.is_symlink(ec)) out->dwFileAttributes |= FILE_ATTRIBUTE_REPARSE_POINT;
    auto name = entry.path().filename().string();
    if (!name.empty() && name.front() == '.') out->dwFileAttributes |= FILE_ATTRIBUTE_HIDDEN;
    out->nFileSizeLow = (DWORD)st.st_size; out->nFileSizeHigh = (DWORD)((uint64_t)st.st_size >> 32);
    out->ftCreationTime = filetime(st.st_ctim.tv_sec, st.st_ctim.tv_nsec);
    out->ftLastWriteTime = filetime(st.st_mtim.tv_sec, st.st_mtim.tv_nsec);
    out->ftLastAccessTime = filetime(st.st_atim.tv_sec, st.st_atim.tv_nsec);
    using Char = std::remove_reference_t<decltype(out->cFileName[0])>;
    if constexpr (std::is_same_v<Char, char>) copy_string(name, out->cFileName, 4096);
    else copy_string(linux_host::wide(name), out->cFileName, 4096);
    error = 0; return true;
}
template<class Data> HANDLE find_first(const std::string &pattern, Data *out)
{
    fs::path p(linux_host::path(pattern));
    auto dir = p.parent_path(); if (dir.empty()) dir = ".";
    std::string match = p.filename().string(); if (match == "*.*") match = "*";
    auto h = std::make_unique<Handle>(Handle::find);
    std::error_code ec;
    fs::directory_iterator it(dir, ec);
    if (ec) { error = os_error(ec.value()); return INVALID_HANDLE_VALUE; }
    for (auto &entry : it)
        if (fnmatch(match.c_str(), entry.path().filename().c_str(), FNM_CASEFOLD) == 0)
            h->entries.push_back(entry);
    std::sort(h->entries.begin(), h->entries.end(), [](auto &a, auto &b) { return a.path() < b.path(); });
    if (!find_next(h.get(), out)) return INVALID_HANDLE_VALUE;
    return h.release();
}
}

namespace linux_host {
void set_close_handler(void (*handler)()){close_handler.store(handler);}
std::string path(std::string value)
{
    std::replace(value.begin(), value.end(), '\\', '/');
    return value;
}
std::string utf8(const std::wstring &value)
{
    bool ok; return convert(value.data(), value.size() * sizeof(wchar_t), "WCHAR_T", "UTF-8", &ok);
}
std::wstring wide(const std::string &value)
{
    bool ok;
    auto bytes = convert(value.data(), value.size(), "UTF-8", "WCHAR_T", &ok);
    std::wstring out(bytes.size() / sizeof(wchar_t), L'\0');
    if (!out.empty()) memcpy(out.data(), bytes.data(), bytes.size());
    return out;
}
std::string exe_folder()
{
    char buf[4096]; auto n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    return n > 0 ? fs::path(std::string(buf, n)).parent_path().string() + "/" : fs::current_path().string() + "/";
}
}
DWORD GetLastError() { return error; }
void SetLastError(DWORD code) { error = code; }
HANDLE CreateFileA(const char *path, DWORD access, DWORD, void *, DWORD creation, DWORD, HANDLE)
{
    int flags = (access & GENERIC_WRITE) ? ((access & GENERIC_READ) ? O_RDWR : O_WRONLY) : O_RDONLY;
    if (creation == CREATE_NEW) flags |= O_CREAT | O_EXCL;
    if (creation == CREATE_ALWAYS) flags |= O_CREAT | O_TRUNC;
    if (creation == OPEN_ALWAYS) flags |= O_CREAT;
    if (creation == TRUNCATE_EXISTING) flags |= O_TRUNC;
    int fd = ::open(linux_host::path(path).c_str(), flags | O_CLOEXEC, 0666);
    if (fd < 0) { error = os_error(errno); return INVALID_HANDLE_VALUE; }
    auto h = new Handle(Handle::file); h->fd = fd; error = 0; return h;
}
HANDLE CreateFileW(const wchar_t *p, DWORD a, DWORD s, void *sec, DWORD c, DWORD f, HANDLE t)
{ return CreateFileA(linux_host::utf8(p).c_str(), a, s, sec, c, f, t); }
BOOL CloseHandle(HANDLE value)
{
    auto h = handle(value); if (!h) return false;
    int rc = h->fd >= 0 ? ::close(h->fd) : 0;
    delete h; return result(rc == 0);
}
BOOL ReadFile(HANDLE value, void *data, DWORD size, DWORD *got, OVERLAPPED *ov)
{
    auto h = handle(value); *got = 0;
    if (!h || h->kind != Handle::file) return false;
    ssize_t n;
    do { n = ov ? pread(h->fd, data, size, ((uint64_t)ov->OffsetHigh << 32) | ov->Offset)
                : ::read(h->fd, data, size); } while (n < 0 && errno == EINTR);
    if (n >= 0) *got = (DWORD)n;
    return result(n >= 0);
}
BOOL WriteFile(HANDLE value, const void *data, DWORD size, DWORD *written, OVERLAPPED *ov)
{
    auto h = handle(value); if (written) *written = 0;
    if (!h || h->kind != Handle::file) return false;
    size_t done = 0;
    while (done < size) {
        ssize_t n = ov ? pwrite(h->fd, (const char *)data + done, size - done,
                                 (((uint64_t)ov->OffsetHigh << 32) | ov->Offset) + done)
                       : ::write(h->fd, (const char *)data + done, size - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { if (written) *written = (DWORD)done; return result(false); }
        done += (size_t)n;
    }
    if (written) *written = (DWORD)done;
    return result(true);
}
BOOL GetFileSizeEx(HANDLE value, LARGE_INTEGER *size)
{
    auto h = handle(value); struct stat st;
    if (!h || fstat(h->fd, &st) != 0) return result(false);
    size->QuadPart = st.st_size; return result(true);
}
DWORD GetFileSize(HANDLE h, DWORD *high)
{
    LARGE_INTEGER size; if (!GetFileSizeEx(h, &size)) return ~0u;
    if (high) *high = (DWORD)((uint64_t)size.QuadPart >> 32);
    return (DWORD)size.QuadPart;
}
DWORD SetFilePointer(HANDLE value, LONG low, LONG *high, DWORD how)
{
    auto h = handle(value); if (!h) return ~0u;
    int64_t offset = high ? (int64_t)(((uint64_t)(uint32_t)*high << 32) | (uint32_t)low) : low;
    off_t pos = lseek(h->fd, offset, (int)how);
    if (pos < 0) { error = os_error(errno); return ~0u; }
    if (high) *high = (LONG)((uint64_t)pos >> 32);
    error = 0; return (DWORD)pos;
}
BOOL FlushFileBuffers(HANDLE value) { auto h = handle(value); return h && result(fsync(h->fd) == 0); }
BOOL SetFileTime(HANDLE value, const FILETIME *, const FILETIME *access, const FILETIME *modified)
{
    auto h = handle(value); if (!h) return false;
    timespec ts[2] = {{0, UTIME_OMIT}, {0, UTIME_OMIT}};
    if (access) ts[0] = {(time_t)seconds(*access), 0};
    if (modified) ts[1] = {(time_t)seconds(*modified), 0};
    return result(futimens(h->fd, ts) == 0);
}
DWORD GetFileAttributesA(const char *p)
{
    struct stat st;
    if (stat(linux_host::path(p).c_str(), &st)) { error = os_error(errno); return ~0u; }
    return S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
}
DWORD GetFileAttributesW(const wchar_t *p) { return GetFileAttributesA(linux_host::utf8(p).c_str()); }
BOOL GetFileAttributesExA(const char *p,int,WIN32_FILE_ATTRIBUTE_DATA *out)
{
    struct stat st;if(stat(linux_host::path(p).c_str(),&st))return result(false);
    out->dwFileAttributes=S_ISDIR(st.st_mode)?FILE_ATTRIBUTE_DIRECTORY:FILE_ATTRIBUTE_NORMAL;
    out->ftCreationTime=filetime(st.st_ctim.tv_sec,st.st_ctim.tv_nsec);
    out->ftLastAccessTime=filetime(st.st_atim.tv_sec,st.st_atim.tv_nsec);
    out->ftLastWriteTime=filetime(st.st_mtim.tv_sec,st.st_mtim.tv_nsec);
    out->nFileSizeLow=(DWORD)st.st_size;out->nFileSizeHigh=(DWORD)((uint64_t)st.st_size>>32);return true;
}
BOOL GetFileAttributesExW(const wchar_t *p,int type,WIN32_FILE_ATTRIBUTE_DATA *out)
{return GetFileAttributesExA(linux_host::utf8(p).c_str(),type,out);}
BOOL SetFileAttributesW(const wchar_t *p,DWORD)
{return GetFileAttributesW(p)!=INVALID_FILE_ATTRIBUTES;}
BOOL GetDiskFreeSpaceExW(const wchar_t *p,ULARGE_INTEGER *available,ULARGE_INTEGER *total,ULARGE_INTEGER *free)
{
    struct statvfs s;if(statvfs(linux_host::path(linux_host::utf8(p)).c_str(),&s))return result(false);
    if(available)available->QuadPart=(uint64_t)s.f_bavail*s.f_frsize;
    if(total)total->QuadPart=(uint64_t)s.f_blocks*s.f_frsize;
    if(free)free->QuadPart=(uint64_t)s.f_bfree*s.f_frsize;
    return true;
}
BOOL CreateDirectoryA(const char *p, void *) { return result(mkdir(linux_host::path(p).c_str(), 0777) == 0); }
BOOL CreateDirectoryW(const wchar_t *p, void *s) { return CreateDirectoryA(linux_host::utf8(p).c_str(), s); }
BOOL DeleteFileA(const char *p) { return result(unlink(linux_host::path(p).c_str()) == 0); }
BOOL DeleteFileW(const wchar_t *p) { return DeleteFileA(linux_host::utf8(p).c_str()); }
BOOL RemoveDirectoryA(const char *p) { return result(rmdir(linux_host::path(p).c_str()) == 0); }
BOOL RemoveDirectoryW(const wchar_t *p) { return RemoveDirectoryA(linux_host::utf8(p).c_str()); }
BOOL MoveFileExA(const char *a, const char *b, DWORD flags)
{
    auto src = linux_host::path(a), dst = linux_host::path(b);
    if (!(flags & MOVEFILE_REPLACE_EXISTING)) {
        struct stat st; if (lstat(dst.c_str(), &st) == 0) { error = ERROR_ALREADY_EXISTS; return false; }
    }
    return result(rename(src.c_str(), dst.c_str()) == 0);
}
BOOL MoveFileExW(const wchar_t *a, const wchar_t *b, DWORD f)
{ return MoveFileExA(linux_host::utf8(a).c_str(), linux_host::utf8(b).c_str(), f); }
BOOL MoveFileA(const char *a, const char *b) { return MoveFileExA(a, b, 0); }
BOOL MoveFileW(const wchar_t *a, const wchar_t *b) { return MoveFileExW(a, b, 0); }
BOOL CopyFileW(const wchar_t *a, const wchar_t *b, BOOL fail)
{
    std::error_code ec;
    bool ok = fs::copy_file(linux_host::path(linux_host::utf8(a)), linux_host::path(linux_host::utf8(b)),
                           fail ? fs::copy_options::none : fs::copy_options::overwrite_existing, ec);
    error = os_error(ec.value()); return ok;
}
HANDLE FindFirstFileA(const char *p, WIN32_FIND_DATAA *out) { return find_first(p, out); }
HANDLE FindFirstFileW(const wchar_t *p, WIN32_FIND_DATAW *out) { return find_first(linux_host::utf8(p), out); }
HANDLE FindFirstFileExA(const char *p, int, WIN32_FIND_DATAA *o, int, void *, DWORD) { return FindFirstFileA(p,o); }
HANDLE FindFirstFileExW(const wchar_t *p, int, WIN32_FIND_DATAW *o, int, void *, DWORD) { return FindFirstFileW(p,o); }
BOOL FindNextFileA(HANDLE h, WIN32_FIND_DATAA *out) { return find_next(handle(h), out); }
BOOL FindNextFileW(HANDLE h, WIN32_FIND_DATAW *out) { return find_next(handle(h), out); }
BOOL FindClose(HANDLE h) { return CloseHandle(h); }
DWORD GetFullPathNameA(const char *p, DWORD cap, char *out, char **part)
{
    auto value = fs::absolute(linux_host::path(p)).lexically_normal().string();
    if (value.size() >= cap) return (DWORD)value.size() + 1;
    auto n = copy_string(value, out, cap);
    if (part) { *part = strrchr(out, '/'); if (*part) ++*part; }
    return n;
}
DWORD GetFullPathNameW(const wchar_t *p, DWORD cap, wchar_t *out, wchar_t **part)
{
    auto value = linux_host::wide(fs::absolute(linux_host::path(linux_host::utf8(p))).lexically_normal().string());
    if (value.size() >= cap) return (DWORD)value.size() + 1;
    auto n = copy_string(value, out, cap);
    if (part) { *part = wcsrchr(out, '/'); if (*part) ++*part; }
    return n;
}
DWORD GetModuleFileNameA(HMODULE, char *out, DWORD cap)
{
    std::vector<char> buf(4096); ssize_t n = readlink("/proc/self/exe", buf.data(), buf.size());
    return n < 0 ? 0 : copy_string(std::string(buf.data(), n), out, cap);
}
DWORD GetModuleFileNameW(HMODULE h, wchar_t *out, DWORD cap)
{ char buf[4096]; return GetModuleFileNameA(h,buf,sizeof(buf)) ? copy_string(linux_host::wide(buf),out,cap) : 0; }
int MultiByteToWideChar(UINT cp, DWORD, const char *in, int size, wchar_t *out, int cap)
{
    if (!in || size == 0 || size < -1) return 0;
    bool ok; auto bytes = convert(in, size < 0 ? strlen(in) + 1 : (size_t)size, codepage(cp), "WCHAR_T", &ok);
    if (!ok || bytes.size() / sizeof(wchar_t) > INT_MAX) return 0;
    int count = (int)(bytes.size() / sizeof(wchar_t));
    if (!out) return count;
    if (cap < count) return 0;
    memcpy(out, bytes.data(), bytes.size()); return count;
}
int WideCharToMultiByte(UINT cp, DWORD, const wchar_t *in, int size, char *out, int cap, const char *, BOOL *lossy)
{
    if (lossy) *lossy = false;
    if (!in || size == 0 || size < -1) return 0;
    bool ok; auto bytes = convert(in, (size < 0 ? wcslen(in) + 1 : (size_t)size) * sizeof(wchar_t),
                                 "WCHAR_T", codepage(cp), &ok);
    if (!ok || bytes.size() > INT_MAX) { if (lossy) *lossy = true; return 0; }
    if (!out) return (int)bytes.size();
    if ((size_t)cap < bytes.size()) return 0;
    memcpy(out, bytes.data(), bytes.size()); return (int)bytes.size();
}
DWORD GetPrivateProfileStringA(const char *s, const char *k, const char *def, char *out, DWORD n, const char *p)
{ return copy_string(ini_value(s,k,def,p),out,n); }
DWORD GetPrivateProfileStringW(const wchar_t *s, const wchar_t *k, const wchar_t *def, wchar_t *out, DWORD n, const wchar_t *p)
{
    return copy_string(linux_host::wide(ini_value(linux_host::utf8(s).c_str(),linux_host::utf8(k).c_str(),
                      def ? linux_host::utf8(def).c_str() : "",linux_host::utf8(p).c_str())),out,n);
}
UINT GetPrivateProfileIntA(const char *s, const char *k, int def, const char *p)
{ auto v=ini_value(s,k,"",p); return v.empty() ? (UINT)def : (UINT)strtol(v.c_str(),nullptr,10); }
UINT GetPrivateProfileIntW(const wchar_t *s, const wchar_t *k, int d, const wchar_t *p)
{ return GetPrivateProfileIntA(linux_host::utf8(s).c_str(),linux_host::utf8(k).c_str(),d,linux_host::utf8(p).c_str()); }
DWORD GetPrivateProfileSectionA(const char *section, char *out, DWORD cap, const char *p)
{
    if (cap < 2) return 0;
    std::lock_guard<std::mutex> lock(ini_mutex);
    size_t size=0;
    for (auto &line:ini_read(p)) if (!line.key.empty() && same(line.section,section)) {
        auto text=line.key+"="+line.value;
        if (size+text.size()+2>cap) { out[cap-2]=out[cap-1]=0; return cap-2; }
        memcpy(out+size,text.c_str(),text.size()+1); size+=text.size()+1;
    }
    out[size]=0; if (!size) out[1]=0;
    return (DWORD)size;
}
BOOL WritePrivateProfileStringA(const char *section, const char *key, const char *value, const char *p)
{
    if (!section) return true; // Windows' explicit cache flush; there is no cache.
    std::lock_guard<std::mutex> lock(ini_mutex);
    auto lines=ini_read(p); std::vector<std::string> text;
    bool found=false, in_section=false, has_section=false;
    for (auto &line:lines) {
        if (line.header) {
            if (in_section && key && value && !found) { text.push_back(std::string(key)+"="+value); found=true; }
            in_section=same(line.section,section); has_section|=in_section;
        }
        if (same(line.section,section) && !key) continue;
        if (!line.key.empty() && same(line.section,section) && same(line.key,key)) {
            if (value && !found) text.push_back(std::string(key)+"="+value);
            found=true; continue;
        }
        text.push_back(line.text);
    }
    if (key && value && !found) {
        if (!has_section) text.push_back(std::string("[")+section+"]");
        text.push_back(std::string(key)+"="+value);
    }
    auto dst=linux_host::path(p); std::string temp=dst+".tmp-XXXXXX";
    int fd=mkstemp(temp.data()); if(fd<0) return result(false);
    bool ok=true; struct stat st;
    if (stat(dst.c_str(),&st)==0) fchmod(fd,st.st_mode&0777);
    for(auto &line:text) {
        auto bytes=line+"\n"; size_t done=0;
        while(done<bytes.size()) {
            auto count=::write(fd,bytes.data()+done,bytes.size()-done);
            if(count<0 && errno==EINTR) continue;
            if(count<=0) {ok=false;break;} done+=(size_t)count;
        }
        if(!ok) break;
    }
    if(ok) ok=fsync(fd)==0;
    if(::close(fd)!=0) ok=false;
    if(ok) ok=rename(temp.c_str(),dst.c_str())==0;
    if(!ok) unlink(temp.c_str());
    return result(ok);
}
BOOL WritePrivateProfileStringW(const wchar_t *s, const wchar_t *k, const wchar_t *v, const wchar_t *p)
{
    auto sec=s?linux_host::utf8(s):"", key=k?linux_host::utf8(k):"", val=v?linux_host::utf8(v):"";
    return WritePrivateProfileStringA(s?sec.c_str():nullptr,k?key.c_str():nullptr,v?val.c_str():nullptr,linux_host::utf8(p).c_str());
}
void GetSystemTimeAsFileTime(FILETIME *out)
{ timespec t; clock_gettime(CLOCK_REALTIME,&t); *out=filetime(t.tv_sec,t.tv_nsec); }
void GetLocalTime(SYSTEMTIME *out) { time_t now=time(nullptr); tm t; localtime_r(&now,&t); systemtime(t,out); }
BOOL FileTimeToSystemTime(const FILETIME *in, SYSTEMTIME *out)
{ time_t sec=(time_t)seconds(*in); tm t; if(!gmtime_r(&sec,&t)) return false; systemtime(t,out); return true; }
BOOL SystemTimeToFileTime(const SYSTEMTIME *in, FILETIME *out)
{
    auto t=calendar(*in); auto sec=timegm(&t);
    if(t.tm_year!=in->wYear-1900 || t.tm_mon!=in->wMonth-1 || t.tm_mday!=in->wDay) return false;
    *out=filetime(sec,in->wMilliseconds*1000000L); return true;
}
BOOL SystemTimeToTzSpecificLocalTime(const void *, const SYSTEMTIME *in, SYSTEMTIME *out)
{ auto t=calendar(*in); auto sec=timegm(&t); tm local; if(!localtime_r(&sec,&local)) return false; systemtime(local,out); return true; }
ULONGLONG GetTickCount64()
{ timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return (uint64_t)t.tv_sec*1000+t.tv_nsec/1000000; }
BOOL QueryUnbiasedInterruptTime(ULONGLONG *out)
{ timespec t; if(clock_gettime(CLOCK_MONOTONIC,&t)) return false; *out=(uint64_t)t.tv_sec*10000000+t.tv_nsec/100; return true; }
BOOL QueryPerformanceCounter(LARGE_INTEGER *out)
{ timespec t; if(clock_gettime(CLOCK_MONOTONIC,&t)) return false; out->QuadPart=(int64_t)t.tv_sec*1000000000+t.tv_nsec; return true; }
BOOL QueryPerformanceFrequency(LARGE_INTEGER *out) { out->QuadPart=1000000000; return true; }
void Sleep(DWORD ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
HANDLE CreateEventA(void *, BOOL manual, BOOL initial, const char *)
{ int fd=eventfd(initial?1:0,EFD_CLOEXEC|EFD_NONBLOCK); if(fd<0) return nullptr; auto h=new Handle(Handle::event); h->fd=fd; h->manual=manual; return h; }
HANDLE CreateEventW(void *a, BOOL m, BOOL i, const wchar_t *) { return CreateEventA(a,m,i,nullptr); }
BOOL SetEvent(HANDLE value)
{ auto h=handle(value); uint64_t one=1; return h && h->kind==Handle::event && ::write(h->fd,&one,sizeof(one))==sizeof(one); }
BOOL ResetEvent(HANDLE value)
{ auto h=handle(value); if(!h || h->kind!=Handle::event) return false; uint64_t v; while(::read(h->fd,&v,sizeof(v))>0) {} return true; }
DWORD WaitForSingleObject(HANDLE value, DWORD ms)
{
    auto h=handle(value);if(!h)return WAIT_FAILED;
    if(h->kind==Handle::thread) {
        auto state=h->state;std::unique_lock<std::mutex> lock(state->mutex);
        if(ms==INFINITE){state->done.wait(lock,[&]{return state->finished;});return WAIT_OBJECT_0;}
        return state->done.wait_for(lock,std::chrono::milliseconds(ms),[&]{return state->finished;})?WAIT_OBJECT_0:WAIT_TIMEOUT;
    }
    if(h->kind!=Handle::event)return WAIT_FAILED;
    auto start=GetTickCount64();
    for(;;) {
        pollfd p{h->fd,POLLIN,0}; auto elapsed=GetTickCount64()-start;
        int timeout=ms==INFINITE?-1:(int)std::min<uint64_t>(ms>elapsed?ms-elapsed:0,INT_MAX);
        int rc=poll(&p,1,timeout);
        if(rc<0 && errno==EINTR) continue;
        if(rc<0) return WAIT_FAILED;
        if(!rc) return WAIT_TIMEOUT;
        if(h->manual) return WAIT_OBJECT_0;
        uint64_t v; if(::read(h->fd,&v,sizeof(v))==sizeof(v)) return WAIT_OBJECT_0;
        if(ms!=INFINITE && GetTickCount64()-start>=ms) return WAIT_TIMEOUT;
    }
}
HANDLE CreateThread(void *, size_t stack, LPTHREAD_START_ROUTINE fn, void *arg, DWORD, DWORD *id)
{
    auto h=std::make_unique<Handle>(Handle::thread); h->state=std::make_shared<ThreadState>();
    struct Start { LPTHREAD_START_ROUTINE fn; void *arg; std::shared_ptr<ThreadState> state; };
    auto box=new Start{fn,arg,h->state};
    pthread_attr_t attr; pthread_attr_init(&attr); pthread_attr_setdetachstate(&attr,PTHREAD_CREATE_DETACHED);
    int rc=stack?pthread_attr_setstacksize(&attr,std::max(stack,(size_t)PTHREAD_STACK_MIN)):0;
    if(!rc) rc=pthread_create(&h->state->thread,&attr,[](void *p)->void * {
        fpu::DefaultFpuMode normal;
        std::unique_ptr<Start> start(static_cast<Start *>(p));
        start->state->tid=GetCurrentThreadId();start->fn(start->arg);
        {std::lock_guard<std::mutex> lock(start->state->mutex);start->state->finished=true;}
        start->state->done.notify_all();return nullptr;
    },box);
    pthread_attr_destroy(&attr);
    if(rc) {delete box; error=os_error(rc); return nullptr;}
    if(id) *id=h->state->tid.load();
    return h.release();
}
HANDLE GetCurrentThread() { return (HANDLE)(intptr_t)-2; }
DWORD GetCurrentThreadId() { return (DWORD)syscall(SYS_gettid); }
DWORD GetThreadId(HANDLE value) { auto h=handle(value); return h && h->state?h->state->tid.load():GetCurrentThreadId(); }
BOOL SetThreadPriority(HANDLE value,int priority)
{ if(priority>=0) return true; return setpriority(PRIO_PROCESS,GetThreadId(value),5)==0; }
int GetThreadPriority(HANDLE) { return THREAD_PRIORITY_NORMAL; }
HRESULT SetThreadDescription(HANDLE value,const wchar_t *name)
{ auto h=handle(value); auto text=linux_host::utf8(name).substr(0,15); return pthread_setname_np(h&&h->state?h->state->thread:pthread_self(),text.c_str())==0?S_OK:E_FAIL; }
BOOL QueryThreadCycleTime(HANDLE value,ULONG64 *out)
{
    auto h=handle(value); clockid_t clock=CLOCK_THREAD_CPUTIME_ID;
    if(h && h->state && pthread_getcpuclockid(h->state->thread,&clock)) return false;
    timespec t; if(clock_gettime(clock,&t)) return false;
    // Callers use differences divided by the host counter frequency. Keep
    // the CPU counter in the same nanosecond units as QPC.
    *out=(uint64_t)t.tv_sec*1000000000+t.tv_nsec; return true;
}
void GetSystemInfo(SYSTEM_INFO *out) { *out={}; out->dwPageSize=(DWORD)sysconf(_SC_PAGESIZE); out->dwNumberOfProcessors=(DWORD)sysconf(_SC_NPROCESSORS_ONLN); }
void AcquireSRWLockExclusive(SRWLOCK *l) { l->lock(); }
void ReleaseSRWLockExclusive(SRWLOCK *l) { l->unlock(); }
void AcquireSRWLockShared(SRWLOCK *l) { l->lock_shared(); }
void ReleaseSRWLockShared(SRWLOCK *l) { l->unlock_shared(); }
BOOL SleepConditionVariableSRW(CONDITION_VARIABLE *cv,SRWLOCK *l,DWORD ms,ULONG)
{
    std::unique_lock<SRWLOCK> lock(*l,std::adopt_lock);
    bool ok=true;
    if(ms==INFINITE) cv->wait(lock);
    else ok=cv->wait_for(lock,std::chrono::milliseconds(ms))!=std::cv_status::timeout;
    lock.release(); return ok;
}
void WakeConditionVariable(CONDITION_VARIABLE *cv) { cv->notify_one(); }
void WakeAllConditionVariable(CONDITION_VARIABLE *cv) { cv->notify_all(); }
BOOL WaitOnAddress(volatile void *address,void *compare,size_t size,DWORD ms)
{
    if(size==8 && (uintptr_t)address%8==0) {
        uint64_t expected;memcpy(&expected,compare,8);
        auto &wait=address_wait((const void *)address);std::unique_lock<std::mutex> lock(wait.mutex);
        auto changed=[&]{return __atomic_load_n((const volatile uint64_t *)address,__ATOMIC_ACQUIRE)!=expected;};
        if(ms==INFINITE){wait.cv.wait(lock,changed);return true;}
        return wait.cv.wait_for(lock,std::chrono::milliseconds(ms),changed);
    }
    if(size!=4 || (uintptr_t)address%4) return false;
    uint32_t expected; memcpy(&expected,compare,4);
    if(__atomic_load_n((const volatile uint32_t *)address,__ATOMIC_ACQUIRE)!=expected) return true;
    timespec limit{(time_t)(ms/1000),(long)(ms%1000)*1000000};
    int rc=(int)syscall(SYS_futex,address,FUTEX_WAIT_PRIVATE,expected,ms==INFINITE?nullptr:&limit,nullptr,0);
    return rc==0 || errno==EAGAIN || errno==EINTR;
}
void WakeByAddressSingle(void *p) {
    syscall(SYS_futex,p,FUTEX_WAKE_PRIVATE,1,nullptr,nullptr,0);
    auto &wait=address_wait(p);{std::lock_guard<std::mutex> lock(wait.mutex);}wait.cv.notify_all();
}
void WakeByAddressAll(void *p) {
    syscall(SYS_futex,p,FUTEX_WAKE_PRIVATE,INT_MAX,nullptr,nullptr,0);
    auto &wait=address_wait(p);{std::lock_guard<std::mutex> lock(wait.mutex);}wait.cv.notify_all();
}
DWORD GetEnvironmentVariableA(const char *name,char *out,DWORD n)
{ auto v=getenv(name); return !v?0:strlen(v)>=n?(DWORD)strlen(v)+1:copy_string(std::string(v),out,n); }
int MessageBoxA(HWND,const char *text,const char *title,UINT)
{ fprintf(stderr,"%s: %s\n",title,text); if(SDL_IsMainThread()) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,title,text,nullptr); return 1; }
int MessageBoxW(HWND h,const wchar_t *text,const wchar_t *title,UINT flags)
{ return MessageBoxA(h,linux_host::utf8(text).c_str(),linux_host::utf8(title).c_str(),flags); }
BOOL PostMessageW(HWND,UINT message,WPARAM,LPARAM)
{
    if(message!=WM_CLOSE)return false;
    if(auto callback=close_handler.load()){callback();return true;}
    return false;
}
UINT MapVirtualKeyW(UINT key,UINT) { return key; }
int GetKeyNameTextW(LONG scan,wchar_t *out,int n)
{ auto code=(scan>>16)&255; return (int)copy_string(linux_host::wide(SDL_GetScancodeName((SDL_Scancode)linux_host::scancode(code))),out,n); }
BOOL SwitchToThread(){std::this_thread::yield();return true;}
USHORT CaptureStackBackTrace(DWORD skip,DWORD count,void **out,DWORD *)
{
    void *frames[128];int n=backtrace(frames,128);size_t first=std::min<size_t>(skip+1,n);
    size_t size=std::min<size_t>(count,n-first);std::copy_n(frames+first,size,out);return (USHORT)size;
}
