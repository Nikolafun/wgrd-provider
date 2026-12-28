// The ground picture. It exists twice, for near ("highdef") and very far ("lowdef"). In the near one dark shapes lie under every house and wood, they stayed when those were gone. In the very far view the game shows a finished picture of the map ("lowdef") with every house and wood painted in, cut into tiles of three sizes. It loads a tile when it is needed: a worker reads the file and keeps the
// picture in memory until the graphics card has it. Here what is gone is painted over in that memory (see paint.h), so the game draws it as its own ground, below names, zones and units. When something falls, the worker is
// asked to load the tile again while the old one is still shown, then the game makes a new one from it. The files of the map are never changed, and nothing of this is seen by the simulation.
#include "common.h"
#include "paint.h"
namespace afar {
static const DWORD WORLD = 0x201d31cu, FIND_CALL = 0xf63364u, FIND_FN = 0xf746e0u, MAKE_CALL = 0xf63382u, MAKE_FN = 0xddde40u, READY_CALL = 0xf70eabu, READY_FN = 0xf6ff50u, WANT_FN = 0xde1680u, JOB_VT = 0x19c30e0u, GONE_FN = 0xddd310u, WORK_FN = 0xdde6c0u, LEVEL_FN = 0xde1780u, DROP_FN = 0x5bbf80u;
static const int SIDE = 512, MOST = 768, KEY = 32;
struct Tile { volatile DWORD job; int at[2], root[2], grid[2], level, near_; // place: tile of the coarsest net, then inside it
    float x0, y0, size; bool placed, fresh, asked; int tries; DWORD since, looked; int changes; volatile unsigned want, masked, loaded, shown; BYTE* mask; }; // the four numbers stand for what is gone in the tile; 0 is nothing
static Tile g_tile[MOST]; static volatile int g_tiles; static CRITICAL_SECTION g_lock, g_work; static volatile bool g_any; static int g_said, g_near;
static Tile* Of(DWORD job) { for (int i = 0; i < g_tiles; ++i) if (g_tile[i].job == job) return &g_tile[i]; return nullptr; }
// The game looks up the place of a tile in the file, then makes the loader for it.
static struct { DWORD thread; int at[2], root[2], grid[2], level, near_; } g_last;
static DWORD __fastcall Find(DWORD table, void* edx, DWORD base, const int* root, const int* at, int level) {
    EnterCriticalSection(&g_lock); g_last = {GetCurrentThreadId(), {at[0], at[1]}, {root[0], root[1]}, {*(int*)(table + 4), *(int*)(table + 8)}, level, 0}; LeaveCriticalSection(&g_lock); return ((DWORD (__fastcall*)(DWORD, void*, DWORD, const int*, const int*, int))FIND_FN)(table, edx, base, root, at, level);
}
static DWORD __cdecl Make(const DWORD* path, DWORD from, DWORD bytes, DWORD how) {
    const DWORD job = ((DWORD (__cdecl*)(const DWORD*, DWORD, DWORD, DWORD))MAKE_FN)(path, from, bytes, how); if (!job) return job;
    static struct { DWORD node, world; int kind; } known[4]; static int next; const DWORD node = *path, world = *(DWORD*)WORLD; EnterCriticalSection(&g_lock); int k = 0; while (k < 4 && (known[k].node != node || known[k].world != world)) ++k; if (k == 4) { k = next; next = (next + 1) & 3; known[k] = {node, world, PathNamed(node, "lowdef") ? 1 : PathNamed(node, "highdef") ? 2 : 0}; } g_last.near_ = known[k].kind == 2; if (!known[k].kind) { LeaveCriticalSection(&g_lock); return job; }
    int i = 0, old = -1; for (int q = 0; q < g_tiles; ++q) if (const Tile& t = g_tile[q]; !t.job) { const bool same = !memcmp(t.at, g_last.at, KEY); if (same || g_tiles == MOST) old = q; if (same) break; } i = old >= 0 ? old : g_tiles; // the game throws tiles away and makes them again: what was worked out for this place is kept
    if (i < MOST && g_last.thread == GetCurrentThreadId()) { Tile& t = g_tile[i]; if (memcmp(t.at, g_last.at, KEY)) { BYTE* const mask = t.mask; t = {}; t.mask = mask; memcpy(t.at, g_last.at, KEY); } t.placed = t.asked = false; t.fresh = true; t.tries = 0; t.loaded = t.shown = 0; t.changes = -1; t.looked = 0; t.job = job; if (i >= g_tiles) g_tiles = i + 1; if (++g_said <= 4 || (t.near_ && ++g_near <= 3)) Log("far picture: %s tile %d,%d of %d x %d, part %d,%d, level %d\r\n", t.near_ ? "near" : "far", t.root[0], t.root[1], t.grid[0], t.grid[1], t.at[0], t.at[1], t.level); }
    LeaveCriticalSection(&g_lock); return job;
}
static DWORD __fastcall Gone(DWORD job, void* edx, DWORD how) { EnterCriticalSection(&g_lock); if (Tile* t = Of(job)) t->job = 0; LeaveCriticalSection(&g_lock); return ((DWORD (__fastcall*)(DWORD, void*, DWORD))GONE_FN)(job, edx, how); }
// The worker has a tile in memory.
static void Paint(DWORD job) {
    EnterCriticalSection(&g_work); static BYTE mask[SIDE * SIDE]; EnterCriticalSection(&g_lock); Tile* const t = Of(job); unsigned what = 0; float fine = 1, x0 = 0, y0 = 0; if (t) { what = t->masked; if (what && t->mask) for (int i = 0; i < SIDE * SIDE / 2; ++i) { mask[2 * i] = t->mask[i] & 15; mask[2 * i + 1] = t->mask[i] >> 4; } if (what) { fine = t->size / SIDE / 320; x0 = t->x0 / 320; y0 = t->y0 / 320; } } LeaveCriticalSection(&g_lock);
    if (t && what) {
        const DWORD p = *(DWORD*)(job + 0x68) ? *(DWORD*)(job + 0x5c) : 0; DWORD v[0x15] = {}; const DWORD start = GetTickCount(); bool done = false;
        if (p && Rd(p, v, sizeof v) && v[3] == SIDE && v[4] == SIDE && v[9] && v[19] && v[19] <= 16) {
            unsigned size[16] = {}; const int copies = (int)v[19]; for (int i = 0; i < copies; ++i) size[i] = i < 8 ? v[10 + i] : *(DWORD*)(v[18] + 4 * (i - 8));
            if (size[0] == SIDE * SIDE / 2) if (BYTE* room = (BYTE*)VirtualAlloc(nullptr, SIDE * SIDE * 44 + SIDE * SIDE / 16, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)) { paint::Tile((BYTE*)v[9], size, copies, SIDE, mask, fine, x0, y0, {(paint::Rgb*)room, (float*)(room + SIDE * SIDE * 36), room + SIDE * SIDE * 44}); VirtualFree(room, 0, MEM_RELEASE); done = true; }
        }
        static int said; if (++said <= 60) Log("far picture: %s tile level %d at %d,%d %s, %d ms (%d x %d, %d copies, %d bytes)\r\n", t->near_ ? "near" : "far", t->level, (int)t->x0, (int)t->y0, done ? "painted" : "could not be painted", (int)(GetTickCount() - start), v[3], v[4], v[19], v[10]);
    }
    EnterCriticalSection(&g_lock); if (Tile* q = Of(job)) q->loaded = what; LeaveCriticalSection(&g_lock); LeaveCriticalSection(&g_work);
}
static void __fastcall Work(DWORD job, void* edx) { const DWORD before = *(DWORD*)(job + 0x70); ((void (__fastcall*)(DWORD, void*))WORK_FN)(job, edx); if (before != 2 && *(DWORD*)(job + 0x70) == 2 && !*(BYTE*)(job + 0x90)) Paint(job); }
// In every picture, for each tile that is to be shown. o: the game's texture, +8 what the graphics card has of it, +18 its state.
static void Level(DWORD job, int level, DWORD user) { ((void (__fastcall*)(DWORD, void*, int, DWORD))LEVEL_FN)(job, nullptr, level, user); }
static void Care(DWORD o, DWORD job, Tile& t) {
    const DWORD now = GetTickCount(), user = *(DWORD*)(o + 0x30); const bool there = *(DWORD*)(o + 8) && *(DWORD*)(o + 0x18) == 2; if (!there) { t.fresh = true; t.asked = false; return; } if (t.fresh) { t.fresh = false; t.shown = t.loaded; }
    if (t.masked != t.want || t.shown == t.want) return;
    if (!t.asked) { if (now - t.since < 500) return; t.since = now; t.asked = true; Level(job, 2, user); return; }
    if (*(int*)(job + 0x78) >= 2) { t.asked = false; t.since = now; if (t.loaded == t.want) { t.shown = t.want; t.tries = 0; ((void (__fastcall*)(DWORD, void*))DROP_FN)(o, nullptr); ((void (__fastcall*)(DWORD, void*, int))WANT_FN)(o, nullptr, 2); static int said; if (++said <= 60) Log("far picture: %s tile level %d at %d,%d is new\r\n", t.near_ ? "near" : "far", t.level, (int)t.x0, (int)t.y0); } else Level(job, 0, user); /* what is in memory is older */ return; }
    if (now - t.since > 6000) { t.asked = false; t.since = now; if (++t.tries > 3) { t.shown = t.want; static int said; if (++said <= 10) Log("far picture: tile level %d does not come\r\n", t.level); } }
}
// Are the tiles of this piece there? Asked for each piece that is to be shown, in every picture. A tile counts as there when the graphics card has it or when it lies in memory, so the change is not seen.
static volatile DWORD g_thread; static bool __fastcall Ready(DWORD piece, void* edx) { g_thread = GetCurrentThreadId(); if (g_any) { const DWORD n = *(DWORD*)(piece + 0x38); for (DWORD i = 0; i < n && i < 3; ++i) if (const DWORD o = *(DWORD*)(piece + 0x2c + 4 * i)) if (const DWORD job = *(DWORD*)(o + 0x3c)) if (Tile* t = Of(job)) Care(o, job, *t); } return ((bool (__fastcall*)(DWORD, void*))READY_FN)(piece, edx); }
}
using namespace afar;
DWORD LandThread() { return g_thread; } // the one that draws the landscape
// In every step of the simulation, a few milliseconds at most: what is gone in the tiles that are in view.
void AfarStep() {
    static BYTE raw[SIDE * SIDE], wide[SIDE * SIDE]; static int busy = -1, row; static unsigned what; static DWORD job; static LARGE_INTEGER every; LARGE_INTEGER a, b; const GoneMap m = WhatIsGone(); const DWORD now = GetTickCount(), w = *(DWORD*)WORLD; if (!m.any) { // nothing is gone yet: the memory of the last battle goes back
        busy = -1; for (int i = 0; i < g_tiles; ++i) if (Tile& t = g_tile[i]; t.mask) { EnterCriticalSection(&g_lock); VirtualFree(t.mask, 0, MEM_RELEASE); t.mask = nullptr; t.want = t.masked = 0; LeaveCriticalSection(&g_lock); } if (!g_any) return; }
    if (!w || !*(DWORD*)(w + 0x28)) return;
    const float* box = (const float*)(*(DWORD*)(w + 0x28) + 4); if (!every.QuadPart) QueryPerformanceFrequency(&every); QueryPerformanceCounter(&a); auto spent = [&] { QueryPerformanceCounter(&b); return (b.QuadPart - a.QuadPart) * 1000 / every.QuadPart >= 5; };
    if (busy >= 0 && g_tile[busy].job != job) busy = -1; bool any = m.any;
    static int first; for (int n = 0; n < g_tiles && busy < 0; ++n) { const int i = (first + n) % g_tiles;
        Tile& t = g_tile[i]; if (!t.job) continue; if (t.shown || t.loaded) any = true; if (t.changes == m.changes || now - t.looked < 1500) continue; if (spent()) break;
        if (!t.placed) { const float side = (box[2] - box[0]) / t.grid[0], high = (box[3] - box[1]) / t.grid[1]; if (!(side > 1000)) continue; t.size = side / (1 << t.level); t.x0 = box[0] + t.root[0] * side + t.at[0] * t.size; t.y0 = box[1] + t.root[1] * side + t.at[1] * t.size; t.placed = true; static int said; if ((high - side > side * 0.01f || side - high > side * 0.01f) && ++said <= 3) Log("far picture: tiles are %d x %d\r\n", (int)side, (int)high); }
        t.changes = m.changes; t.looked = now; unsigned h = 0; const int i0 = (int)((t.x0 - m.x0) / m.cell) - 1, i1 = (int)((t.x0 + t.size - m.x0) / m.cell) + 1, j0 = (int)((t.y0 - m.y0) / m.cell) - 1, j1 = (int)((t.y0 + t.size - m.y0) / m.cell) + 1;
        for (int y = j0 < 0 ? 0 : j0; y <= j1 && y < m.side; ++y) for (int x = i0 < 0 ? 0 : i0; x <= i1 && x < m.side; ++x) if (const BYTE f = m.field[y * m.side + x] & 27) h += ((unsigned)(y * m.side + x) * 2654435761u ^ f * 40503u) * 16777619u | 1u;
        if (h == t.want) continue; EnterCriticalSection(&g_lock); t.want = h; t.tries = 0; if (!h) t.masked = 0; LeaveCriticalSection(&g_lock); if (h) { // the other picture may have the same tile already
            Tile* q = nullptr; for (int k = 0; k < g_tiles && !q; ++k) { Tile& o = g_tile[k]; if (&o != &t && o.job && o.mask && o.masked == h && o.placed && o.size == t.size && o.x0 == t.x0 && o.y0 == t.y0) q = &o; }
            if (q) { if (!t.mask) t.mask = (BYTE*)VirtualAlloc(nullptr, SIDE * SIDE / 2, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); if (t.mask) { EnterCriticalSection(&g_lock); memcpy(t.mask, q->mask, SIDE * SIDE / 2); t.masked = h; LeaveCriticalSection(&g_lock); continue; } }
            busy = i; first = i + 1; job = t.job; what = h; row = 0; }
    }
    if (busy >= 0) { Tile& t = g_tile[busy]; const float step = t.size / SIDE; while (row < SIDE && !spent()) { const float y = t.y0 + (row + 0.5f) * step; int x = 0; while (x < SIDE) { // from field to field, most of them are whole
                const float at = t.x0 + (x + 0.5f) * step; int end = (int)((((int)((at - m.x0) / m.cell) + 1) * m.cell + m.x0 - t.x0) / step - 0.5f) + 1; if (end <= x) end = x + 1; if (end > SIDE) end = SIDE; if (!FarGone(at, y)) { memset(raw + row * SIDE + x, 0, end - x); x = end; continue; } for (; x < end; ++x) raw[row * SIDE + x] = (BYTE)FarGround(t.x0 + (x + 0.5f) * step, y); } ++row; }
        if (row >= SIDE) { paint::Wider(raw, wide, SIDE, t.size / SIDE < 400 ? 3 : t.size / SIDE < 800 ? 2 : 1); if (!t.mask) t.mask = (BYTE*)VirtualAlloc(nullptr, SIDE * SIDE / 2, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); EnterCriticalSection(&g_lock); if (t.job == job && t.mask) { for (int i = 0; i < SIDE * SIDE / 2; ++i) t.mask[i] = (BYTE)(wide[2 * i] | wide[2 * i + 1] << 4); t.masked = what; } else t.want = t.masked; LeaveCriticalSection(&g_lock); busy = -1; } }
    g_any = any || busy >= 0;
}
void AfarStart() {
    InitializeCriticalSection(&g_lock); InitializeCriticalSection(&g_work); DWORD v[2] = {}; if (!Rd(JOB_VT, v, 8) || v[0] != GONE_FN || v[1] != WORK_FN) { Log("far picture: unexpected game version\r\n"); return; }
    const bool on = Swap(JOB_VT, GONE_FN, (void*)&Gone, "far picture, end of a tile") && Swap(JOB_VT + 4, WORK_FN, (void*)&Work, "far picture, loader") && SwapCall(FIND_CALL, FIND_FN, (void*)&Find) && SwapCall(MAKE_CALL, MAKE_FN, (void*)&Make) && SwapCall(READY_CALL, READY_FN, (void*)&Ready); Log("far picture: %s\r\n", on ? "on" : "off");
}
