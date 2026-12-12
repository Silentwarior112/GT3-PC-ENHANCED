/* coop.cpp - PC (2026-11-30, ROADMAP 113): co-op's state between the game
 * and the settings menu (coop.h).  No original: new PC code. */
#include "platform/coop.h"

#include <mutex>

namespace coop {
namespace {

std::mutex g_lock;
Player2 g_player2;
int g_player;                                   /* (the game threads: one runs at a time) */

} // namespace

int player()
{
    return g_player;
}

void set_player(int p)
{
    g_player = p;
}

void publish_player2(const Player2 &p)
{
    std::lock_guard<std::mutex> l(g_lock);
    g_player2 = p;
}

Player2 player2()
{
    std::lock_guard<std::mutex> l(g_lock);
    return g_player2;
}

} // namespace coop
