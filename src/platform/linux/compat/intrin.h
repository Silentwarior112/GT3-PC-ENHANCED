#pragma once
#include <x86intrin.h>
inline long long _InterlockedCompareExchange64(volatile long long *p, long long value, long long expected)
{
    __atomic_compare_exchange_n(p, &expected, value, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return expected;
}
inline long long _InterlockedExchange64(volatile long long *p, long long value)
{
    return __atomic_exchange_n(p, value, __ATOMIC_SEQ_CST);
}
inline long long _InterlockedExchangeAdd64(volatile long long *p, long long value)
{
    return __atomic_fetch_add(p, value, __ATOMIC_SEQ_CST);
}
