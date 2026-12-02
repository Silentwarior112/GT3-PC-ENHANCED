#include "engine/pgl/native/model_layers.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace gt3vif {
/* A vertex lies on another within kOverlayNear (model units, per axis), a
 * triangle on another when its three corners do; a packet is an overlay
 * when kOverlayShare of its triangles do.  (Counted by vertices, a level
 * of detail lay on the one above it - most of its vertices are that one's -
 * and the levels of a car stacked up to 14 layers.) */
constexpr float kOverlayNear = 1e-5f;
constexpr float kOverlayShare = 0.5f;

std::vector<PacketLayer> modelLayers(const void *const *packets, int n, gt3::AssetView file)
{
    /* the earlier packets' corners as points (vertices within kOverlayNear
     * one point) in cells of 4 kOverlayNear - a point within kOverlayNear of
     * a vertex is in its cell or, on an axis where it is that near the cell's
     * edge, the next one over - and their triangles by their points */
    struct Point {
        float p[3];
        uint32_t next;                  /* the cell's next + 1, 0 none */
    };
    constexpr float kCell = 4.0f * kOverlayNear;
    std::vector<Point> points;
    std::unordered_map<uint64_t, uint32_t> cells;   /* cell -> its first point + 1 */
    std::unordered_map<uint64_t, uint32_t> tris;    /* three points -> the highest layer drawn there */
    auto mix = [](uint64_t a, uint64_t b, uint64_t c) {
        uint64_t h = a * 0x9E3779B97F4A7C15ull;
        h = (h ^ b) * 0xC2B2AE3D27D4EB4Full;
        h = (h ^ c) * 0x165667B19E3779F9ull;
        return h ^ (h >> 29);
    };
    auto cell_of = [&](const float *p, int64_t c[3]) {
        for (int k = 0; k < 3; k++)
            c[k] = (int64_t)std::floor(p[k] / kCell);
    };
    /* the point within kOverlayNear of p (its number + 1), 0 none */
    auto find_point = [&](const float *p) -> uint32_t {
        int64_t c[3];
        int side[3];
        cell_of(p, c);
        for (int k = 0; k < 3; k++) {
            const float in = p[k] - (float)c[k] * kCell;
            side[k] = in < kOverlayNear ? -1 : (in > kCell - kOverlayNear ? 1 : 0);
        }
        for (int corner = 0; corner < 8; corner++) {
            int64_t cc[3];
            bool skip = false;
            for (int k = 0; k < 3; k++) {
                cc[k] = c[k];
                if (corner & (1 << k)) {
                    if (side[k] == 0) {
                        skip = true;
                        break;
                    }
                    cc[k] += side[k];
                }
            }
            if (skip)
                continue;
            auto it = cells.find(mix((uint64_t)cc[0], (uint64_t)cc[1], (uint64_t)cc[2]));
            if (it == cells.end())
                continue;
            for (uint32_t s = it->second; s != 0; s = points[s - 1].next) {
                const Point &e = points[s - 1];
                if (std::fabs(e.p[0] - p[0]) <= kOverlayNear && std::fabs(e.p[1] - p[1]) <= kOverlayNear &&
                    std::fabs(e.p[2] - p[2]) <= kOverlayNear)
                    return s;
            }
        }
        return 0;
    };
    auto add_point = [&](const float *p) -> uint32_t {
        uint32_t s = find_point(p);
        if (s != 0)
            return s;
        int64_t c[3];
        cell_of(p, c);
        uint32_t &head = cells[mix((uint64_t)c[0], (uint64_t)c[1], (uint64_t)c[2])];
        points.push_back({{p[0], p[1], p[2]}, head});
        head = (uint32_t)points.size();
        return head;
    };
    /* a triangle's key (its points in order; 0: a corner without a point or
     * a degenerate triangle) */
    auto tri_key = [&](uint32_t a, uint32_t b, uint32_t c) -> uint64_t {
        if (a == 0 || b == 0 || c == 0 || a == b || b == c || a == c)
            return 0;
        if (a > b) std::swap(a, b);
        if (b > c) std::swap(b, c);
        if (a > b) std::swap(a, b);
        return mix(a, b, c) | 1;
    };
    auto finite = [](const float *p) { return std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]); };
    std::vector<PacketLayer> found;
    std::unordered_set<const void *> done;  /* (a packet listed twice is not its own overlay) */
    std::vector<uint32_t> ids;
    gt3vif::Mesh m;
    for (int i = 0; i < n; i++) {
        const void *model = packets[i];
        if (model == nullptr || !done.insert(model).second)
            continue;
        m.clear();
        uint32_t layer = 0;
        ModelView view;
        uint32_t matched = 0, total = 0;
        if (view.open(model, file) && decodeModel(view, m) && m.indices.size() >= 3) {
            ids.assign(m.vertices.size(), 0);
            for (size_t k = 0; k < m.vertices.size(); k++)
                if (finite(m.vertices[k].pos))
                    ids[k] = find_point(m.vertices[k].pos);
            uint32_t below = 0;
            for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
                const uint32_t a = m.indices[t], b = m.indices[t + 1], c = m.indices[t + 2];
                if (a >= ids.size() || b >= ids.size() || c >= ids.size())
                    continue;
                total++;
                auto it = tris.find(tri_key(ids[a], ids[b], ids[c]));
                if (it != tris.end()) {
                    matched++;
                    below = std::max(below, it->second);
                }
            }
            if (matched != 0 && (float)matched >= kOverlayShare * (float)total) {
                layer = below + 1;
            }
            for (size_t k = 0; k < m.vertices.size(); k++)
                if (ids[k] == 0 && finite(m.vertices[k].pos))
                    ids[k] = add_point(m.vertices[k].pos);
            for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
                const uint32_t a = m.indices[t], b = m.indices[t + 1], c = m.indices[t + 2];
                if (a >= ids.size() || b >= ids.size() || c >= ids.size())
                    continue;
                const uint64_t key = tri_key(ids[a], ids[b], ids[c]);
                if (key == 0)
                    continue;
                auto r = tris.emplace(key, layer);
                if (!r.second)
                    r.first->second = std::max(r.first->second, layer);
            }
        }
        found.push_back({i, layer, matched, total});
    }
    return found;
}
}
