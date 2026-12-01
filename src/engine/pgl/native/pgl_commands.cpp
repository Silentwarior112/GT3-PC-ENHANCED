#include "engine/pgl/native/pgl_commands.h"
namespace pglr {
void *CmdList::add(CmdType t, size_t bytes)
{
    size_t at = data_.size();
    size_t total = 16 + ((bytes + 15) & ~(size_t)15);

    data_.resize(at + total);
    data_[at] = (uint8_t)t;
    offs_.push_back((uint32_t)at);
    keys_.push_back(0);                     /* PC: (set_last_key: the resolved runs' structure keys) */
    return &data_[at + 16];
}

}
