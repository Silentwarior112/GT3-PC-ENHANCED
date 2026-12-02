// Host operations used by the shared Windows platform sources. These names
// are implemented by Linux syscalls/C++/SDL in host.cpp, with no Windows
// runtime. Keep ABI-sized fields independent of the native pointer width.
#pragma once
#include <pthread.h>
#include <cstddef>
#include <cstdint>
#include <cwchar>
#include <shared_mutex>
#include <condition_variable>

using BYTE = uint8_t;
using WORD = uint16_t;
using USHORT = uint16_t;
using INT = int32_t;
using UINT = uint32_t;
using LONG = int32_t;
using ULONG = uint32_t;
using DWORD = uint32_t;
using BOOL = int32_t;
using HRESULT = int32_t;
using LONGLONG = int64_t;
using ULONGLONG = uint64_t;
using HANDLE = void *;
using HWND = HANDLE;
using HMODULE = HANDLE;
using LPVOID = void *;
struct RECT { LONG left, top, right, bottom; };
union LARGE_INTEGER { struct { DWORD LowPart; LONG HighPart; }; LONGLONG QuadPart; };
#define WINAPI
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
constexpr BOOL TRUE = 1, FALSE = 0;
constexpr DWORD WAIT_OBJECT_0 = 0, WAIT_TIMEOUT = 258, WAIT_FAILED = ~0u;
constexpr HRESULT S_OK = 0, E_FAIL = (HRESULT)0x80004005u;

using LPTHREAD_START_ROUTINE = DWORD (*)(void *);
using ULONG64 = uint64_t;
using PULONGLONG = ULONGLONG *;
using UINT_PTR = uintptr_t;
using WPARAM = uintptr_t;
using LPARAM = intptr_t;
using LRESULT = intptr_t;
struct FILETIME { DWORD dwLowDateTime, dwHighDateTime; };
struct SYSTEMTIME { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; };
union ULARGE_INTEGER { struct { DWORD LowPart, HighPart; }; uint64_t QuadPart; };
struct OVERLAPPED { uintptr_t Internal{}, InternalHigh{}; DWORD Offset{}, OffsetHigh{}; HANDLE hEvent{}; };
struct WIN32_FIND_DATAA {
    DWORD dwFileAttributes{};
    FILETIME ftCreationTime{}, ftLastAccessTime{}, ftLastWriteTime{};
    DWORD nFileSizeHigh{}, nFileSizeLow{}, dwReserved0{}, dwReserved1{};
    char cFileName[4096]{}, cAlternateFileName[14]{};
};
struct WIN32_FIND_DATAW {
    DWORD dwFileAttributes{};
    FILETIME ftCreationTime{}, ftLastAccessTime{}, ftLastWriteTime{};
    DWORD nFileSizeHigh{}, nFileSizeLow{}, dwReserved0{}, dwReserved1{};
    wchar_t cFileName[4096]{}, cAlternateFileName[14]{};
};
struct WIN32_FILE_ATTRIBUTE_DATA {
    DWORD dwFileAttributes{};FILETIME ftCreationTime{},ftLastAccessTime{},ftLastWriteTime{};
    DWORD nFileSizeHigh{},nFileSizeLow{};
};
struct SYSTEM_INFO { DWORD dwPageSize{}, dwNumberOfProcessors{}; };
using SRWLOCK = std::shared_mutex;
using CONDITION_VARIABLE = std::condition_variable_any;
#define SRWLOCK_INIT {}
#define CONDITION_VARIABLE_INIT {}
constexpr DWORD MAX_PATH=4096, INVALID_FILE_ATTRIBUTES=~0u, INVALID_SET_FILE_POINTER=~0u;
constexpr DWORD INVALID_FILE_SIZE=~0u;
constexpr WORD LANG_ENGLISH=9,LANG_FRENCH=12,LANG_GERMAN=7,LANG_ITALIAN=16,
    LANG_SPANISH=10,LANG_JAPANESE=17,LANG_RUSSIAN=25,LANG_PORTUGUESE=22,LANG_POLISH=21;
constexpr DWORD GENERIC_READ=0x80000000, GENERIC_WRITE=0x40000000, FILE_WRITE_ATTRIBUTES=0x100;
constexpr DWORD FILE_SHARE_READ=1, FILE_SHARE_WRITE=2, FILE_SHARE_DELETE=4;
constexpr DWORD CREATE_NEW=1, CREATE_ALWAYS=2, OPEN_EXISTING=3, OPEN_ALWAYS=4, TRUNCATE_EXISTING=5;
constexpr DWORD FILE_ATTRIBUTE_NORMAL=0x80, FILE_ATTRIBUTE_DIRECTORY=0x10,
    FILE_ATTRIBUTE_READONLY=1, FILE_ATTRIBUTE_HIDDEN=2, FILE_ATTRIBUTE_SYSTEM=4, FILE_ATTRIBUTE_REPARSE_POINT=0x400;
constexpr DWORD FILE_FLAG_RANDOM_ACCESS=0x10000000, FILE_FLAG_SEQUENTIAL_SCAN=0x8000000,
    FILE_FLAG_BACKUP_SEMANTICS=0x2000000, FIND_FIRST_EX_LARGE_FETCH=2;
constexpr DWORD FILE_BEGIN=0, FILE_CURRENT=1, FILE_END=2;
constexpr DWORD ERROR_SUCCESS=0, ERROR_FILE_NOT_FOUND=2, ERROR_PATH_NOT_FOUND=3, ERROR_ACCESS_DENIED=5,
    ERROR_NO_MORE_FILES=18, ERROR_SHARING_VIOLATION=32, ERROR_LOCK_VIOLATION=33,
    ERROR_HANDLE_EOF=38, ERROR_ALREADY_EXISTS=183;
constexpr DWORD INFINITE=~0u;
constexpr DWORD MOVEFILE_REPLACE_EXISTING=1, MOVEFILE_WRITE_THROUGH=8;
constexpr UINT CP_ACP=0, CP_UTF8=65001, MB_ERR_INVALID_CHARS=8, WC_NO_BEST_FIT_CHARS=0x400;
constexpr int THREAD_PRIORITY_TIME_CRITICAL=15, THREAD_PRIORITY_NORMAL=0,
    THREAD_PRIORITY_ABOVE_NORMAL=1, THREAD_PRIORITY_BELOW_NORMAL=-1;
constexpr int FindExInfoBasic=1, FindExSearchNameMatch=0;
constexpr int GetFileExInfoStandard=0;
constexpr UINT MAPVK_VK_TO_VSC=0;
constexpr UINT MB_OK=0, MB_ICONERROR=0x10, MB_ICONWARNING=0x30;
constexpr UINT WM_CLOSE=0x10;
constexpr int VK_LBUTTON=1, VK_RBUTTON=2, VK_MBUTTON=4, VK_XBUTTON1=5, VK_XBUTTON2=6,
    VK_BACK=8, VK_TAB=9, VK_RETURN=13, VK_SHIFT=16, VK_CONTROL=17, VK_MENU=18,
    VK_PAUSE=19, VK_CAPITAL=20, VK_ESCAPE=27, VK_SPACE=32, VK_PRIOR=33, VK_NEXT=34,
    VK_END=35, VK_HOME=36, VK_LEFT=37, VK_UP=38, VK_RIGHT=39, VK_DOWN=40,
    VK_SNAPSHOT=44, VK_INSERT=45, VK_DELETE=46, VK_LWIN=91, VK_RWIN=92, VK_APPS=93,
    VK_NUMPAD0=96, VK_NUMPAD1=97, VK_NUMPAD2=98, VK_NUMPAD3=99, VK_NUMPAD4=100,
    VK_NUMPAD5=101, VK_NUMPAD6=102, VK_NUMPAD7=103, VK_NUMPAD8=104, VK_NUMPAD9=105,
    VK_MULTIPLY=106, VK_ADD=107, VK_SEPARATOR=108, VK_SUBTRACT=109, VK_DECIMAL=110, VK_DIVIDE=111,
    VK_F1=112, VK_F2=113, VK_F3=114, VK_F4=115, VK_F5=116, VK_F6=117, VK_F7=118,
    VK_F8=119, VK_F9=120, VK_F10=121, VK_F11=122, VK_F12=123, VK_F24=135,
    VK_NUMLOCK=144, VK_SCROLL=145, VK_LSHIFT=160, VK_RSHIFT=161, VK_LCONTROL=162,
    VK_RCONTROL=163, VK_LMENU=164, VK_RMENU=165, VK_OEM_1=186, VK_OEM_PLUS=187,
    VK_OEM_COMMA=188, VK_OEM_MINUS=189, VK_OEM_PERIOD=190, VK_OEM_2=191,
    VK_OEM_3=192, VK_OEM_4=219, VK_OEM_5=220, VK_OEM_6=221, VK_OEM_7=222, VK_OEM_102=226;
#define IS_HIGH_SURROGATE(c) ((c) >= 0xd800 && (c) <= 0xdbff)

DWORD GetLastError();
void SetLastError(DWORD);
HANDLE CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
HANDLE CreateFileW(const wchar_t *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
BOOL CloseHandle(HANDLE);
BOOL ReadFile(HANDLE, void *, DWORD, DWORD *, OVERLAPPED *);
BOOL WriteFile(HANDLE, const void *, DWORD, DWORD *, OVERLAPPED *);
BOOL GetFileSizeEx(HANDLE, LARGE_INTEGER *);
DWORD GetFileSize(HANDLE, DWORD *);
DWORD SetFilePointer(HANDLE, LONG, LONG *, DWORD);
BOOL FlushFileBuffers(HANDLE);
BOOL SetFileTime(HANDLE, const FILETIME *, const FILETIME *, const FILETIME *);
DWORD GetFileAttributesA(const char *);
DWORD GetFileAttributesW(const wchar_t *);
BOOL GetFileAttributesExA(const char *,int,WIN32_FILE_ATTRIBUTE_DATA *);
BOOL GetFileAttributesExW(const wchar_t *,int,WIN32_FILE_ATTRIBUTE_DATA *);
BOOL SetFileAttributesW(const wchar_t *,DWORD);
BOOL GetDiskFreeSpaceExW(const wchar_t *,ULARGE_INTEGER *,ULARGE_INTEGER *,ULARGE_INTEGER *);
BOOL CreateDirectoryA(const char *, void *);
BOOL CreateDirectoryW(const wchar_t *, void *);
BOOL DeleteFileA(const char *);
BOOL DeleteFileW(const wchar_t *);
BOOL RemoveDirectoryA(const char *);
BOOL RemoveDirectoryW(const wchar_t *);
BOOL MoveFileA(const char *, const char *);
BOOL MoveFileW(const wchar_t *, const wchar_t *);
BOOL MoveFileExA(const char *, const char *, DWORD);
BOOL MoveFileExW(const wchar_t *, const wchar_t *, DWORD);
BOOL CopyFileW(const wchar_t *, const wchar_t *, BOOL);
HANDLE FindFirstFileA(const char *, WIN32_FIND_DATAA *);
HANDLE FindFirstFileW(const wchar_t *, WIN32_FIND_DATAW *);
HANDLE FindFirstFileExA(const char *, int, WIN32_FIND_DATAA *, int, void *, DWORD);
HANDLE FindFirstFileExW(const wchar_t *, int, WIN32_FIND_DATAW *, int, void *, DWORD);
BOOL FindNextFileA(HANDLE, WIN32_FIND_DATAA *);
BOOL FindNextFileW(HANDLE, WIN32_FIND_DATAW *);
BOOL FindClose(HANDLE);
DWORD GetFullPathNameA(const char *, DWORD, char *, char **);
DWORD GetFullPathNameW(const wchar_t *, DWORD, wchar_t *, wchar_t **);
DWORD GetModuleFileNameA(HMODULE, char *, DWORD);
DWORD GetModuleFileNameW(HMODULE, wchar_t *, DWORD);
int MultiByteToWideChar(UINT, DWORD, const char *, int, wchar_t *, int);
int WideCharToMultiByte(UINT, DWORD, const wchar_t *, int, char *, int, const char *, BOOL *);
DWORD GetPrivateProfileStringA(const char *, const char *, const char *, char *, DWORD, const char *);
DWORD GetPrivateProfileStringW(const wchar_t *, const wchar_t *, const wchar_t *, wchar_t *, DWORD, const wchar_t *);
UINT GetPrivateProfileIntA(const char *, const char *, int, const char *);
UINT GetPrivateProfileIntW(const wchar_t *, const wchar_t *, int, const wchar_t *);
DWORD GetPrivateProfileSectionA(const char *, char *, DWORD, const char *);
BOOL WritePrivateProfileStringA(const char *, const char *, const char *, const char *);
BOOL WritePrivateProfileStringW(const wchar_t *, const wchar_t *, const wchar_t *, const wchar_t *);
void GetSystemTimeAsFileTime(FILETIME *);
void GetLocalTime(SYSTEMTIME *);
BOOL FileTimeToSystemTime(const FILETIME *, SYSTEMTIME *);
BOOL SystemTimeToFileTime(const SYSTEMTIME *, FILETIME *);
BOOL SystemTimeToTzSpecificLocalTime(const void *, const SYSTEMTIME *, SYSTEMTIME *);
ULONGLONG GetTickCount64();
inline DWORD GetTickCount(){return (DWORD)GetTickCount64();}
BOOL QueryUnbiasedInterruptTime(ULONGLONG *);
BOOL QueryPerformanceCounter(LARGE_INTEGER *);
BOOL QueryPerformanceFrequency(LARGE_INTEGER *);
void Sleep(DWORD);
HANDLE CreateEventA(void *, BOOL, BOOL, const char *);
HANDLE CreateEventW(void *, BOOL, BOOL, const wchar_t *);
BOOL SetEvent(HANDLE);
BOOL ResetEvent(HANDLE);
DWORD WaitForSingleObject(HANDLE, DWORD);
HANDLE CreateThread(void *, size_t, LPTHREAD_START_ROUTINE, void *, DWORD, DWORD *);
HANDLE GetCurrentThread();
DWORD GetCurrentThreadId();
DWORD GetThreadId(HANDLE);
BOOL SetThreadPriority(HANDLE, int);
int GetThreadPriority(HANDLE);
HRESULT SetThreadDescription(HANDLE, const wchar_t *);
BOOL QueryThreadCycleTime(HANDLE, ULONG64 *);
void GetSystemInfo(SYSTEM_INFO *);
void AcquireSRWLockExclusive(SRWLOCK *);
void ReleaseSRWLockExclusive(SRWLOCK *);
void AcquireSRWLockShared(SRWLOCK *);
void ReleaseSRWLockShared(SRWLOCK *);
BOOL SleepConditionVariableSRW(CONDITION_VARIABLE *, SRWLOCK *, DWORD, ULONG);
void WakeConditionVariable(CONDITION_VARIABLE *);
void WakeAllConditionVariable(CONDITION_VARIABLE *);
BOOL WaitOnAddress(volatile void *, void *, size_t, DWORD);
void WakeByAddressSingle(void *);
void WakeByAddressAll(void *);
DWORD GetEnvironmentVariableA(const char *, char *, DWORD);
int MessageBoxA(HWND, const char *, const char *, UINT);
int MessageBoxW(HWND, const wchar_t *, const wchar_t *, UINT);
BOOL PostMessageW(HWND, UINT, WPARAM, LPARAM);
UINT MapVirtualKeyW(UINT, UINT);
int GetKeyNameTextW(LONG, wchar_t *, int);
BOOL SwitchToThread();
USHORT CaptureStackBackTrace(DWORD,DWORD,void **,DWORD *);
