/* chd_alloc.c - libchdr's memory, from the Windows process heap
 * (chd_alloc.h).  The standard behaviours: calloc zeroes (and refuses a
 * count x size that overflows), realloc(NULL, n) allocates, realloc(p, 0)
 * frees and returns NULL, free(NULL) does nothing. */
#ifdef _WIN32
#include <windows.h>
#else
#include <stdlib.h>
#endif

void *gt3_chd_malloc(size_t size)
{
#ifdef _WIN32
    return HeapAlloc(GetProcessHeap(), 0, size);
#else
    return malloc(size);
#endif
}

void *gt3_chd_calloc(size_t count, size_t size)
{
    if (size != 0 && count > (size_t)-1 / size)
        return NULL;
#ifdef _WIN32
    return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, count * size);
#else
    return calloc(count, size);
#endif
}

void *gt3_chd_realloc(void *block, size_t size)
{
#ifdef _WIN32
    if (block == NULL)
        return HeapAlloc(GetProcessHeap(), 0, size);
    if (size == 0) {
        HeapFree(GetProcessHeap(), 0, block);
        return NULL;
    }
    return HeapReAlloc(GetProcessHeap(), 0, block, size);
#else
    return realloc(block, size);
#endif
}

void gt3_chd_free(void *block)
{
#ifdef _WIN32
    if (block != NULL)
        HeapFree(GetProcessHeap(), 0, block);
#else
    free(block);
#endif
}
