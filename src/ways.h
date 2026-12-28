// The route network of a map, and how it grows where a town block has fallen. No game calls in here, so it can be tested by itself.
// The game's vehicles and squads find their way over circles in which they may drive, with links between circles that overlap, and over road points. One block of memory for each kind of mover:
// +8 size of the map, +c number of nodes and number of circles + 1 (16 bits each), +10 nodes, +14 links, +18 road points of the circles, +1c search tree, +20 length (places from the start).
// Node: x, y, radius, first link, first road point (a road point: its circle), marks. First the circles, one empty node, the road points, one empty node. Marks: bit 0 on a bridge.
// Houses are mostly not covered, so tanks do not drive there. When a block falls, circles are put into the free ground and joined to the old ones. The units keep numbers of nodes in their routes, so no
// number may change: at the start of the battle room for more circles is made once, later only this room is filled.
#pragma once
#include <algorithm>
#include <vector>
#include <string.h>
#include <math.h>
namespace ways {
typedef unsigned int U4; typedef unsigned short U2; typedef unsigned char U1;
struct Node { float x, y, r; U4 link, road, marks; };
static U4 At(const U1* b, int at) { U4 v; memcpy(&v, b + at, 4); return v; }
static bool Sane(const U1* b) {
    const U4 n = At(b, 0xc) & 0xffff, d = At(b, 0xc) >> 16, a = At(b, 0x10), l = At(b, 0x14), r = At(b, 0x18), t = At(b, 0x1c), e = At(b, 0x20);
    return n > 2 && d > 1 && d < n && a >= 0x28 && a < 0x100 && l - a == 24 * n && l < r && r <= t && t < e && e < 0x4000000;
}
// The search tree: split at the middle, the axis changes with each level. Few circles: a list.
static void Tree(const Node* c, U2* id, int n, int axis, std::vector<U2>& out) {
    if (n <= 6) { out.push_back((U2)(2 * n)); for (int i = 0; i < n; ++i) out.push_back(id[i]); if (!(n & 1)) out.push_back(0); return; }
    auto place = [&](U2 a) { return axis ? c[a].y : c[a].x; }; const int h = n / 2; std::nth_element(id, id + h, id + n, [&](U2 a, U2 b) { const float u = place(a), v = place(b); return u < v || (u == v && a < b); });
    float low = -1e30f, high = 1e30f; for (int i = 0; i < h; ++i) low = std::max(low, place(id[i]) + c[id[i]].r); for (int i = h; i < n; ++i) high = std::min(high, place(id[i]) - c[id[i]].r);
    const size_t at = out.size(); out.resize(at + 6); memcpy(&out[at + 2], &low, 4); memcpy(&out[at + 4], &high, 4); Tree(c, id, h, axis ^ 1, out); const U4 words = (U4)(out.size() - at - 6), half = words / 2; // in pairs of words
    out[at] = (U2)(1 | (half >> 15) << 1); out[at + 1] = (U2)((half & 0x7fff) << 1 | 1); Tree(c, id + h, n - h, axis ^ 1, out);
}
// The new block of memory: "room" free circles more, and the circles "add" (their links in "links", numbers of circles) in the first free places from "used" on.
static std::vector<U1> Build(const U1* old, int used, int room, const std::vector<Node>& add, const std::vector<std::vector<U2>>& links) {
    const int n = At(old, 0xc) & 0xffff, d = At(old, 0xc) >> 16, was = d - 1, now = was + room, all = n + room; const Node* on = (const Node*)(old + At(old, 0x10)); const U2 *ol = (const U2*)(old + At(old, 0x14)), *orr = (const U2*)(old + At(old, 0x18));
    std::vector<Node> node(all); std::vector<U2> l, r, tree; l.reserve((At(old, 0x18) - At(old, 0x14)) / 2 + 4096); auto moved = [&](U2 k) { return (U2)(k >= was && k != 0xffff ? k + room : k); };
    std::vector<std::vector<U2>> back(used); for (size_t i = 0; i < add.size(); ++i) for (U2 k : links[i]) if (k < used) back[k].push_back((U2)(used + i));
    for (int k = 0; k < all; ++k) {
        const bool fresh = k >= used && k < used + (int)add.size(), free = !fresh && k >= used && k < now; const int o = k < used ? k : k >= now ? k - room : -1; Node& q = node[k];
        if (fresh) q = add[k - used]; else if (free) q = {0, 0, -1, 0, 0, 16}; else q = on[o]; q.link = (U4)l.size(); if (k < now) q.road = (U4)r.size();
        if (fresh) l.insert(l.end(), links[k - used].begin(), links[k - used].end());
        else if (o >= 0 && o + 1 < n && o != d - 1) { for (U4 i = on[o].link; i < on[o + 1].link; ++i) l.push_back(moved(ol[i])); if (k < used) l.insert(l.end(), back[k].begin(), back[k].end()); }
        if (k < used) for (U4 i = on[o].road; i < on[o + 1].road; ++i) r.push_back(moved(orr[i])); else if (k == now) q.road = (U4)r.size();
    }
    if (l.size() & 1) l.push_back(0); if (r.size() & 1) r.push_back(0);
    std::vector<U2> id; for (int k = 0; k < used + (int)add.size(); ++k) if (node[k].r >= 0) id.push_back((U2)k); tree.reserve(id.size() * 3); Tree(node.data(), id.data(), (int)id.size(), 0, tree);
    const U4 head = At(old, 0x10), a = head + 24 * all, b = a + 2 * (U4)l.size(), c = b + 2 * (U4)r.size(), e = c + 2 * (U4)tree.size(); std::vector<U1> out(e); memcpy(out.data(), old, head); const U4 h[6] = {(U4)all | (U4)(now + 1) << 16, head, a, b, c, e}; memcpy(&out[0xc], h, sizeof h);
    memcpy(&out[head], node.data(), 24 * all); memcpy(&out[a], l.data(), 2 * l.size()); memcpy(&out[b], r.data(), 2 * r.size()); memcpy(&out[c], tree.data(), 2 * tree.size()); return out;
}
// Circles for free ground. The fields (side "cell", from x0, y0) named in "fields" have fallen; open(x, y): can one drive there now that the houses are gone. First large circles all over the block, so that
// the ways are straight, then smaller ones for what neither they nor the old circles cover.
struct Grid { float x0, y0, cell; int side; };
template <class Open> static int Fill(const U1* old, int used, const Grid& g, const std::vector<int>& fields, Open open, int most, std::vector<Node>& add, std::vector<std::vector<U2>>& links) {
    static const int PER = 7, FAR_ = 24; static const float LEAST = 315, LARGE = 1100, JOINT = 180; add.clear(); links.clear(); if (fields.empty()) return 0; const float h = g.cell / PER;
    int i0 = 1 << 30, i1 = -1, j0 = 1 << 30, j1 = -1; for (int f : fields) { i0 = std::min(i0, f % g.side); i1 = std::max(i1, f % g.side); j0 = std::min(j0, f / g.side); j1 = std::max(j1, f / g.side); } --i0, --j0, ++i1, ++j1;
    const int W = (i1 - i0 + 1) * PER, H = (j1 - j0 + 1) * PER; if ((long long)W * H > 2000000) return 0; const float ox = g.x0 + i0 * g.cell + h * 0.5f, oy = g.y0 + j0 * g.cell + h * 0.5f; std::vector<U1> s(W * H); // bits: 1 free, 2 in the block, 4 under an old circle, 8 under a new one
    const Node* c = (const Node*)(old + At(old, 0x10)); std::vector<int> near_; for (int k = 0; k < used; ++k) {
        const Node& q = c[k]; if (q.marks & 1 || q.r > 1e5f || q.r <= 0) continue; const float x = (q.x - ox) / h, y = (q.y - oy) / h, r = q.r / h; if (x + r < -FAR_ || y + r < -FAR_ || x - r > W + FAR_ || y - r > H + FAR_) continue; near_.push_back(k);
        for (int j = std::max(0, (int)ceilf(y - r)); j < H && j <= y + r; ++j) { const float d = r * r - (j - y) * (j - y); if (d < 0) continue; const float w = sqrtf(d); for (int i = std::max(0, (int)ceilf(x - w)); i < W && i <= x + w; ++i) s[j * W + i] |= 5; }
    }
    for (int f : fields) { const int a = (f % g.side - i0) * PER, b = (f / g.side - j0) * PER; for (int j = b; j < b + PER; ++j) for (int i = a; i < a + PER; ++i) if (open(ox + i * h, oy + j * h)) s[j * W + i] |= 3; }
    // how far it is to the next spot that is not free: first along the columns, then along the rows, in whole numbers
    std::vector<int> up(W * H), far_(W * H, 0); for (int i = 0; i < W; ++i) { int d = 0; for (int j = 0; j < H; ++j) { d = s[j * W + i] & 1 ? std::min(d + 1, FAR_) : 0; up[j * W + i] = d; } d = 0; for (int j = H - 1; j >= 0; --j) { d = s[j * W + i] & 1 ? std::min(d + 1, FAR_) : 0; up[j * W + i] = std::min(up[j * W + i], d); } }
    struct Spot { int d, at; }; std::vector<Spot> spot;
    for (int j = 0; j < H; ++j) for (int i = 0; i < W; ++i) if (s[j * W + i] & 2) { int d = FAR_ * FAR_; for (int e = -FAR_; e <= FAR_; ++e) if (e * e < d) { const int x = i + e, u = x < 0 || x >= W ? 0 : up[j * W + x]; d = std::min(d, e * e + u * u); } if ((sqrtf((float)d) - 0.5f) * h >= LEAST) spot.push_back({d, j * W + i}); }
    std::sort(spot.begin(), spot.end(), [](const Spot& a, const Spot& b) { return a.d != b.d ? a.d > b.d : a.at < b.at; });
    for (const Spot& p : spot) {
        const float r = sqrtf((float)p.d) - 0.5f; if (s[p.at] & 8 || (s[p.at] & 4 && r * h < LARGE)) continue; if ((int)add.size() >= most) break; const int pi = p.at % W, pj = p.at / W; add.push_back({ox + pi * h, oy + pj * h, r * h, 0, 0, 16}); const float q = r * h < LARGE ? r : r * 0.8f;
        for (int j = std::max(0, pj - (int)q); j < H && j <= pj + q; ++j) for (int i = std::max(0, pi - (int)q); i < W && i <= pi + q; ++i) if ((i - pi) * (i - pi) + (j - pj) * (j - pj) <= q * q) s[j * W + i] |= 8;
    }
    // links: where two circles overlap wide enough to pass; then only what hangs together with the old network stays
    const int n = (int)add.size(); std::vector<std::vector<U2>> l(n); auto joint = [&](const Node& a, const Node& b) { const float x = a.x - b.x, y = a.y - b.y, d = sqrtf(x * x + y * y); if (d >= a.r + b.r) return false; float w = std::min(a.r, b.r); if (d > fabsf(a.r - b.r)) { const float u = (d * d + a.r * a.r - b.r * b.r) / (2 * d), v = a.r * a.r - u * u; w = v > 0 ? sqrtf(v) : 0; } return w >= JOINT; };
    std::vector<U1> held(n); std::vector<int> go; for (int a = 0; a < n; ++a) for (int k : near_) if (joint(add[a], c[k])) { l[a].push_back((U2)k); if (!held[a]) { held[a] = 1; go.push_back(a); add[a].marks = c[k].marks & ~3u; } }
    std::vector<std::vector<int>> own(n); for (int a = 0; a < n; ++a) for (int b = a + 1; b < n; ++b) if (joint(add[a], add[b])) { own[a].push_back(b); own[b].push_back(a); }
    for (size_t i = 0; i < go.size(); ++i) for (int b : own[go[i]]) if (!held[b]) { held[b] = 1; add[b].marks = add[go[i]].marks; go.push_back(b); }
    std::vector<int> number(n, -1); int m = 0; for (int a = 0; a < n; ++a) if (held[a]) number[a] = m++; std::vector<Node> kept; for (int a = 0; a < n; ++a) if (held[a]) { for (int b : own[a]) l[a].push_back((U2)(used + number[b])); kept.push_back(add[a]); links.push_back(l[a]); } add.swap(kept); return m;
}
}
