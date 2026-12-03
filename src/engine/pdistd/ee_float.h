#pragma once

#include <cstdint>
#include <cstring>

namespace ee {

// ADD.S aligns the smaller significand with one guard bit. Host truncation
// alone can move a car by one float per tick even for a much smaller step.
// The final addition runs in the game thread's round-toward-zero mode.
inline float add_s(float lhs, float rhs)
{
    uint32_t leftBits, rightBits;
    std::memcpy(&leftBits, &lhs, sizeof(lhs));
    std::memcpy(&rightBits, &rhs, sizeof(rhs));
    const int leftExponent = (leftBits >> 23) & 0xff;
    const int rightExponent = (rightBits >> 23) & 0xff;
    const int gap = leftExponent - rightExponent;
    if (gap >= 25)
        return lhs;
    if (gap <= -25)
        return rhs;
    if (gap > 1) {
        rightBits &= UINT32_MAX << (gap - 1);
        std::memcpy(&rhs, &rightBits, sizeof(rhs));
    } else if (gap < -1) {
        leftBits &= UINT32_MAX << (-gap - 1);
        std::memcpy(&lhs, &leftBits, sizeof(lhs));
    }
    return lhs + rhs;
}

} // namespace ee
