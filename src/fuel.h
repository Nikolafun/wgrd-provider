// Part of command.cpp: how far can a missile still fly that its player guides, and the ring that shows it. The simulation writes the rings, the interface draws them.
static const int SIDES = 128; struct Reach { DWORD id, name[2]; float x, y, r, part; }; static Reach g_reach[8]; static int g_reaches; static DWORD g_reach_world;
static void Reaches(int now, DWORD me) { // in every step, inside the lock
    g_reaches = 0; g_reach_world = *(DWORD*)WORLD; const Arr p = Active(PLACE), c = Active(COMPANY);
    for (const auto& a : A) if (a.id && a.live && !a.dry && now - a.seen >= 0 && now - a.seen < 5 && g_reaches < 8) {
        const DWORD at = Of(p, a.id), unit = at ? Unit(a.id) : 0; if (!unit || Player(unit) != me) continue; const DWORD k = Of(c, a.id); const float left = a.fuel - a.gone;
        g_reach[g_reaches++] = {a.id, {Named2(a.id), k ? Named2(*(DWORD*)(k + 0x10)) : 0}, *(float*)(at + 0x30), *(float*)(at + 0x34), left > 0 ? left : 0, a.fuel > 0 ? left / a.fuel : 0};
    }
}
struct Hoop { DWORD id, d[SIDES]; float x, y, r; DWORD at; }; static Hoop H_[8]; static DWORD g_hoop_manager;
static void PaintReach(DWORD manager) { // interface thread, in every picture. The pieces of a ring stay the same objects and only move, so nothing flickers
    if (g_hoop_manager != manager) { memset(H_, 0, sizeof H_); g_hoop_manager = manager; } Reach now[8]; int n = 0;
    { const Ids* l = g_view && g_view_world == *(DWORD*)WORLD ? Selected(g_view) : nullptr; EnterCriticalSection(&g_cs); if (g_reach_world == *(DWORD*)WORLD) for (int i = 0; i < g_reaches; ++i) { bool in = !g_view; if (l && l->at) for (DWORD k = 0; k < l->count && k < 64; ++k) in |= l->at[k] && (l->at[k] == g_reach[i].name[0] || l->at[k] == g_reach[i].name[1]); if (in) now[n++] = g_reach[i]; } LeaveCriticalSection(&g_cs); }
    for (auto& h : H_) if (h.id) { bool in = false; for (int i = 0; i < n; ++i) in |= now[i].id == h.id; if (!in) { for (DWORD d : h.d) if (d && Alive(manager, d)) EraseArrow(manager, d); h = {}; } }
    for (int i = 0; i < n; ++i) {
        const Reach& w = now[i]; Hoop* h = nullptr; for (auto& t : H_) if (t.id == w.id) h = &t; const bool fresh = !h; if (fresh) { for (auto& t : H_) if (!h && !t.id) h = &t; if (!h) continue; *h = {}; h->id = w.id; h->x = w.x; h->y = w.y; h->r = w.r; h->at = GetTickCount(); }
        const DWORD t = GetTickCount(); float f = (t - h->at) / 180.0f; if (f > 1) f = 1; h->at = t; h->x += (w.x - h->x) * f; h->y += (w.y - h->y) * f; h->r += (w.r - h->r) * f; // the missile's place changes five times a second: glide
        const float c = 0.99879546f, s = 0.04906767f; float u = h->r, v = 0; const float start[3] = {h->x + u, h->y, 0}; float before = Ground(start); static const BYTE COLOR[3][4] = {{255, 230, 150, 255}, {60, 190, 255, 255}, {40, 40, 255, 255}}; const BYTE* color = COLOR[w.part > 0.5f ? 0 : w.part > 0.25f ? 1 : 2]; // 360 / 128 degrees; blue, green, red, alpha: light blue, amber, red
        for (int k = 0; k < SIDES; ++k) {
            const float u2 = u * c - v * s, v2 = u * s + v * c, a[2] = {h->x + u, h->y + v}, b[2] = {h->x + u2, h->y + v2}; u = u2; v = v2; DWORD& d = h->d[k]; if (d && !Alive(manager, d)) d = 0; if (!d) d = DrawArrow(manager, a[0], a[1], b[0], b[1], color, 0.1f); const float g2[3] = {b[0], b[1], 0}, z0 = before; before = Ground(g2); if (!d) continue;
            Path q; float z[2], up = 0; z[0] = z0; z[1] = before; for (int e = 1; e < 4; ++e) { const float m = e / 4.0f, g[3] = {a[0] + (b[0] - a[0]) * m, a[1] + (b[1] - a[1]) * m, 0}, over = Ground(g) - (z[0] + (z[1] - z[0]) * m); if (over > up) up = over; }
            q.from[0] = a[0]; q.from[1] = a[1]; q.from[2] = z[0] + up + 900; q.to[0] = b[0]; q.to[1] = b[1]; q.to[2] = z[1] + up + 900; memcpy(q.color, color, 4); ((void (__fastcall*)(DWORD, void*, const Path*))*(DWORD*)(*(DWORD*)d + 0xc))(d, nullptr, &q);
        }
    }
}
