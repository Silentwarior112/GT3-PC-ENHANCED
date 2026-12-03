#pragma once

extern "C" thread_local unsigned char gt3_ee_replay_math;

namespace ee {
class ReplayArithmetic {
public:
    explicit ReplayArithmetic(bool enabled) : previous(gt3_ee_replay_math) { gt3_ee_replay_math = enabled; }
    ~ReplayArithmetic() { gt3_ee_replay_math = previous; }
    ReplayArithmetic(const ReplayArithmetic &) = delete;
    ReplayArithmetic &operator=(const ReplayArithmetic &) = delete;
private:
    unsigned char previous;
};
}
