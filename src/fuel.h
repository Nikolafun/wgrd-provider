// Part of command.cpp: how far can a missile still fly that its player guides, and the ring that shows it. The simulation writes the rings, the interface draws them.
static const int SIDES = 128; struct Reach { DWORD id, name[2]; float x, y, r, part; }; static Reach g_reach[8]; static int g_reaches; static DWORD g_reach_world;
static void Reaches(int now, DWORD me) { // in every step, inside the lock
    g_reaches = 0; g_reach_world = *(DWORD*)WORLD; const Arr p = Active(PLACE), c = Active(COMPANY);
    for (const auto& a : A) if (a.id && a.live && !a.dry && now - a.seen >= 0 && now - a.seen < 5 && g_reaches < 8) {
        const DWORD at = Of(p, a.id), unit = at ? Unit(a.id) : 0; if (!unit || Player(unit) != me) continue; const DWORD k = Of(c, a.id); const float left = a.fuel - a.gone;
        g_reach[g_reaches++] = {a.id, {Named2(a.id), k ? Named2(*(DWORD*)(k + 0x10)) : 0}, *(float*)(at + 0x30), *(float*)(at + 0x34), left > 0 ? left : 0, a.fuel > 0 ? left / a.fuel : 0};
    }
}
struct Hoop { DWORD id, d[SIDES]; float x, y, r, from[3], to[3]; DWORD at; float span; }; static Hoop H_[8]; static DWORD g_hoop_manager;
static void PaintReach(DWORD manager) { // interface thread, in every picture. The pieces of a ring stay the same objects and only move, so nothing flickers
    if (g_hoop_manager != manager) { memset(H_, 0, sizeof H_); g_hoop_manager = manager; } Reach now[8]; int n = 0;
    { const Ids* l = g_view && g_view_world == *(DWORD*)WORLD ? Selected(g_view) : nullptr; EnterCriticalSection(&g_cs); if (g_reach_world == *(DWORD*)WORLD) for (int i = 0; i < g_reaches; ++i) { bool in = !g_view; if (l && l->at) for (DWORD k = 0; k < l->count && k < 64; ++k) in |= l->at[k] && (l->at[k] == g_reach[i].name[0] || l->at[k] == g_reach[i].name[1]); if (in) now[n++] = g_reach[i]; } LeaveCriticalSection(&g_cs); }
    for (auto& h : H_) if (h.id) { bool in = false; for (int i = 0; i < n; ++i) in |= now[i].id == h.id; if (!in) { for (DWORD d : h.d) if (d && Alive(manager, d)) EraseArrow(manager, d); h = {}; } }
    for (int i = 0; i < n; ++i) {
        const Reach& w = now[i]; Hoop* h = nullptr; for (auto& t : H_) if (t.id == w.id) h = &t; const bool fresh = !h; if (fresh) { for (auto& t : H_) if (!h && !t.id) h = &t; if (!h) continue; *h = {}; h->id = w.id; h->from[0] = h->to[0] = w.x; h->from[1] = h->to[1] = w.y; h->from[2] = h->to[2] = w.r; h->at = GetTickCount(); h->span = 200; }
        // The missile's place changes once in a step of the simulation: five times a second, at a high speed of the game much more often. The ring moves from the place of the last step to the new one in just the time a step takes now.
        const DWORD t = GetTickCount(); if (w.x != h->to[0] || w.y != h->to[1] || w.r != h->to[2]) { const float took = (float)(t - h->at); h->from[0] = h->x; h->from[1] = h->y; h->from[2] = h->r; h->to[0] = w.x; h->to[1] = w.y; h->to[2] = w.r; h->span += ((took < 10 ? 10 : took > 250 ? 250 : took) - h->span) * 0.4f; h->at = t; }
        float f = (t - h->at) / h->span; if (f > 1) f = 1; h->x = h->from[0] + (h->to[0] - h->from[0]) * f; h->y = h->from[1] + (h->to[1] - h->from[1]) * f; h->r = h->from[2] + (h->to[2] - h->from[2]) * f;
        const float c = 0.99879546f, s = 0.04906767f; float u = h->r, v = 0; const float w0 = g_map_box[0], q0 = g_map_box[1], w1 = g_map_box[2], q1 = g_map_box[3]; auto in_x = [&](float p) { return p < w0 ? w0 : p > w1 ? w1 : p; }; auto in_y = [&](float p) { return p < q0 ? q0 : p > q1 ? q1 : p; }; /* outside the map there is no ground: the ring follows its edge */ const float start[3] = {in_x(h->x + u), in_y(h->y), 0}; float before = Ground(start); static const BYTE COLOR[3][4] = {{255, 230, 150, 255}, {60, 190, 255, 255}, {40, 40, 255, 255}}; const BYTE* color = COLOR[w.part > 0.5f ? 0 : w.part > 0.25f ? 1 : 2]; // 360 / 128 degrees; blue, green, red, alpha: light blue, amber, red
        for (int k = 0; k < SIDES; ++k) {
            const float u2 = u * c - v * s, v2 = u * s + v * c, a[2] = {in_x(h->x + u), in_y(h->y + v)}; float b[2] = {in_x(h->x + u2), in_y(h->y + v2)}; if (fabsf(a[0] - b[0]) + fabsf(a[1] - b[1]) < 40) b[0] += a[0] > (w0 + w1) * 0.5f ? -60.0f : 60.0f; /* a piece without a length has no direction */ u = u2; v = v2; DWORD& d = h->d[k]; if (d && !Alive(manager, d)) d = 0; if (!d) d = DrawArrow(manager, a[0], a[1], b[0], b[1], color, 0.1f); const float g2[3] = {b[0], b[1], 0}, z0 = before; before = Ground(g2); if (!d) continue;
            Path q; float z[2], up = 0; z[0] = z0; z[1] = before; for (int e = 1; e < 8; ++e) { const float m = e / 8.0f, g[3] = {a[0] + (b[0] - a[0]) * m, a[1] + (b[1] - a[1]) * m, 0}, over = Ground(g) - (z[0] + (z[1] - z[0]) * m); if (over > up) up = over; }
            q.from[0] = a[0]; q.from[1] = a[1]; q.from[2] = z[0] + up + 900; q.to[0] = b[0]; q.to[1] = b[1]; q.to[2] = z[1] + up + 900; memcpy(q.color, color, 4); ((void (__fastcall*)(DWORD, void*, const Path*))*(DWORD*)(*(DWORD*)d + 0xc))(d, nullptr, &q);
        }
    }
}
