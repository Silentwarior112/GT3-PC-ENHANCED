/* progress.cpp - the progress eraser's snapshot and requests (progress.h).
 * No original: new PC code. */
#include "platform/progress.h"
#include "platform/ui_text.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <utility>

namespace progress {
namespace {

std::mutex g_lock;
Snapshot g_snap;
bool g_have;
/* the requests not yet applied: queued, then the one being applied */
std::deque<std::pair<int, int>> g_queue;
std::pair<int, int> g_applying{-1, -2};
ULONGLONG g_touched;

bool valid(int category, int item)
{
    return category >= 0 && category < kCategories && item >= kWhole && item < kMaxItems;
}

/* "1ST" .. as the menu's text: PLACE n */
void place_text(int place, char *out, size_t n)
{
    if (place == 0)
        snprintf(out, n, "%s", tr("WON"));
    else if (place > 0 && place < 8)
        snprintf(out, n, "%s", trf("PLACE %d", place + 1).c_str());
    else
        snprintf(out, n, "-");
}

} // namespace

void publish(const Snapshot &snapshot)
{
    std::lock_guard<std::mutex> l(g_lock);
    g_snap = snapshot;
    g_have = true;
}

bool wanted()
{
    std::lock_guard<std::mutex> l(g_lock);
    return g_touched != 0 && GetTickCount64() - g_touched < 500;
}

bool take(int *category, int *item)
{
    std::lock_guard<std::mutex> l(g_lock);
    if (g_queue.empty())
        return false;
    g_applying = g_queue.front();
    g_queue.pop_front();
    *category = g_applying.first;
    *item = g_applying.second;
    return true;
}

void finish(int category, int item)
{
    std::lock_guard<std::mutex> l(g_lock);
    if (g_applying.first == category && g_applying.second == item)
        g_applying = {-1, -2};
}

void touch()
{
    std::lock_guard<std::mutex> l(g_lock);
    g_touched = GetTickCount64();
}

int count(int category)
{
    std::lock_guard<std::mutex> l(g_lock);
    if (!g_have || category < 0 || category >= kCategories)
        return 0;
    return std::min(g_snap.count[category], kMaxItems);
}

void name(int category, int item, char *out, size_t n)
{
    std::lock_guard<std::mutex> l(g_lock);
    if (n == 0)
        return;
    out[0] = '\0';
    if (!g_have || !valid(category, item) || item == kWhole || item >= g_snap.count[category])
        return;
    snprintf(out, n, "%s", g_snap.items[category][item].name);
}

void state_text(int category, int item, char *out, size_t n)
{
    Item it;
    {
        std::lock_guard<std::mutex> l(g_lock);
        if (!g_have || !valid(category, item) || (item != kWhole && item >= g_snap.count[category])) {
            snprintf(out, n, "...");
            return;
        }
        it = item == kWhole ? g_snap.whole[category] : g_snap.items[category][item];
    }
    char buf[64];
    switch (it.kind) {
    case kWins:
        snprintf(out, n, "%s", trf("%d / %d WON", it.a, it.b).c_str());
        return;
    case kPlace:
        place_text(it.a, out, n);
        return;
    case kChampionship:
        place_text(it.a, buf, sizeof(buf));
        if (it.b != 0)
            snprintf(out, n, "%s", (std::string(buf) + ", " + tr("SUSPENDED")).c_str());
        else
            snprintf(out, n, "%s", buf);
        return;
    case kRecords:
        if (it.a <= 0)
            snprintf(out, n, "-");
        else
            snprintf(out, n, "%s", trf("RECORDS: %d", it.a).c_str());
        return;
    case kTests:
        if (it.a <= 0)
            snprintf(out, n, "-");
        else
            snprintf(out, n, "%s", trf("%d / %d TESTS, %d GOLD", it.a, it.b, it.c).c_str());
        return;
    case kPassed:
        snprintf(out, n, "%s", trf("%d / %d PASSED", it.a, it.b).c_str());
        return;
    case kFirsts:
        snprintf(out, n, "%s", trf("%d / %d IN 1ST PLACE", it.a, it.b).c_str());
        return;
    case kRanking:
        if (it.a < 0)
            snprintf(out, n, "-");
        else
            snprintf(out, n, "%s", trf("PLACE %d", it.a + 1).c_str());
        return;
    case kPercent:
        snprintf(buf, sizeof(buf), "%d.%d %%", it.a / 10, it.a % 10);
        snprintf(out, n, "%s", trf("%s COMPLETE", buf).c_str());
        return;
    default:
        snprintf(out, n, "-");
        return;
    }
}

void request(int category, int item)
{
    std::lock_guard<std::mutex> l(g_lock);
    if (!valid(category, item))
        return;
    for (const auto &q : g_queue)
        if (q.first == category && q.second == item)
            return;
    g_queue.push_back({category, item});
}

bool pending(int category, int item)
{
    std::lock_guard<std::mutex> l(g_lock);
    auto covers = [&](const std::pair<int, int> &q) {
        if (q.first == kEverything)
            return true;                        /* (everything covers every row) */
        if (q.first != category)
            return false;
        return q.second == item || q.second == kWhole || item == kWhole;
    };
    if (g_applying.first >= 0 && covers(g_applying))
        return true;
    for (const auto &q : g_queue)
        if (covers(q))
            return true;
    return false;
}

bool test_item(int category, int item, Item *out)
{
    std::lock_guard<std::mutex> l(g_lock);
    if (!g_have || !valid(category, item) || (item != kWhole && item >= g_snap.count[category]))
        return false;
    *out = item == kWhole ? g_snap.whole[category] : g_snap.items[category][item];
    return true;
}

} // namespace progress
