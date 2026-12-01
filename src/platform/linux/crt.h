#pragma once
#include <strings.h>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <cwctype>
#include <x86intrin.h>
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#define _wcsicmp wcscasecmp
#define _wcsnicmp wcsncasecmp
#define _byteswap_ulong __builtin_bswap32
#define _byteswap_uint64 __builtin_bswap64
#define _strtoui64 strtoull
inline unsigned char _BitScanForward(unsigned long *index,unsigned long value)
{
    if(!value)return 0;
    *index=(unsigned long)__builtin_ctzl(value);return 1;
}
