// Destructible woods and town blocks.
// Heavy high explosive (artillery, bombs, missiles) wears down the wood and the town block it lands in; napalm burns a wood at once. Where a wood is gone the ground counts as open: the game asks
// one object what kind of ground there is (at a point, or along a line of sight), and its answers are changed on the way out. A block that is gone can not be entered any more, its houses give
// no cover, and the squads inside lose half of their strength. The look (stumps, ruins) is the game's own: its map of states, which only pictures read.
// Everything is worked out from the explosions of the simulation, in whole numbers and at one place of each step, so it is the same on every computer. Nothing is burnt: one comparison per question.
#pragma once
static const DWORD ZONES_VT = 0x19dec00u, LINE_FN = 0xf6e810u, LINE2_FN = 0xf6ed80u, POINT_FN = 0xf6eb50u, DISTRICTS = 0x201eca4u, MAY_ENTER = 0xc7ca00u, LINKS_CALL = 0xbdb2edu, LINKS_FN = 0xc86fb0u, HURT_FN = 0xc9f910u;
static const DWORD ENTER_CALLS[5] = {0xc87127u, 0xc97e65u, 0xc98d29u, 0xd2738bu, 0xd2a67bu};
/* counted in half points of HE, as on the unit card */ static const int WOOD_BEARS = 2 * 50, BLOCK_BEARS = 2 * 100, NAPALM_RUNS = 1; static const float NAPALM_REACH = 0.55f, WOOD_REACH = 0.6f, BLOCK_REACH = 0.3f;
static const int SIDE_ = 1024, STRIKES = 512; static const BYTE BALD = 1, FALLEN = 2, SCORCHED = 16; /* bushes and single trees are gone, picture only */ static const int BUSH_BEARS = WOOD_BEARS < 12 ? WOOD_BEARS : 12;
static float g_map_box[4] = {-1e9f, -1e9f, 1e9f, 1e9f}; // the edges of the map
static BYTE g_gone_[SIDE_ * SIDE_], g_worn[SIDE_ * SIDE_]; static WORD g_burnt[SIDE_ * SIDE_]; /* step of the last napalm, + 1 */ static WORD g_when[SIDE_ * SIDE_]; /* step / 10 of the last blow */ static bool g_destruct, g_any_gone; static float g_cell0[2], g_cell_, g_gone_box[4]; static volatile int g_gone_n; /* grows with each change */ static DWORD g_wood_keys, g_house_keys, g_bridge_keys, g_drive_keys, g_truth;
static struct Strike { float x, y, r; int hurt; bool burns; DWORD ammo, team, owner; } g_strike[STRIKES]; static int g_strikes, g_blocks_n; static struct Block { int id, worn; bool gone; } g_block[1024];
static DWORD g_paint[SIDE_ * SIDE_ / 4]; static volatile int g_paint_from, g_paint_to;
static void Truth(bool on) { g_truth = on ? GetCurrentThreadId() : 0; } // the sight tool keeps its map of the untouched ground in a file

static BYTE GoneAt(float x, float y) { const float u = (x - g_cell0[0]) / g_cell_, v = (y - g_cell0[1]) / g_cell_; return u >= 0 && v >= 0 && u < SIDE_ && v < SIDE_ ? g_gone_[(int)v * SIDE_ + (int)u] : 0; }
static bool Opened(DWORD key, BYTE gone) { return ((key & g_wood_keys) && (gone & BALD)) || ((key & g_house_keys) && (gone & FALLEN)); }
static DWORD __fastcall PointAt(DWORD zones, void* edx, DWORD* out, const float* at, DWORD mask) {
    const DWORD r = ((DWORD (__fastcall*)(DWORD, void*, DWORD*, const float*, DWORD))POINT_FN)(zones, edx, out, at, mask); if (!g_any_gone || !(*out & (g_wood_keys | g_house_keys))) return r;
    if (Opened(*out, GoneAt(at[0], at[1])) && g_truth != GetCurrentThreadId()) *out = 1; return r;
}
// The answer along a line: pieces {end of the piece as a part of the whole, kind of ground}, and if wanted a second list with the triangle of each piece. Pieces over ground that is gone are cut.
struct Pieces { BYTE x[0x80]; DWORD room, y; DWORD* at; DWORD n; };
static DWORD* More(Pieces* p, DWORD grow) { if (p->n == (p->room ? p->room : 16)) ((void (__fastcall*)(Pieces*, void*))grow)(p, nullptr); return p->at + 2 * p->n++; }
static void Cut(Pieces* out, DWORD from, Pieces* ids, DWORD ids_from, const float* line) {
    const DWORD keys = g_wood_keys | g_house_keys; bool touched = false; for (DWORD i = from; i < out->n && !touched; ++i) touched = (out->at[2 * i + 1] & keys) != 0; if (!touched) return;
    const float len = line[5], ex = line[0] + line[2] * len, ey = line[1] + line[3] * len; if (!(len > 1)) return;
    if ((line[0] < g_gone_box[0] && ex < g_gone_box[0]) || (line[0] > g_gone_box[2] && ex > g_gone_box[2]) || (line[1] < g_gone_box[1] && ey < g_gone_box[1]) || (line[1] > g_gone_box[3] && ey > g_gone_box[3])) return;
    struct Piece { DWORD end, key, id[2]; } now[256]; int n = 0; const bool both = ids && ids->n - ids_from == out->n - from; bool changed = false; float t = 0; const float step = g_cell_ * 0.5f / len;
    auto put = [&](float end, DWORD key, const DWORD* id) { Piece p; memcpy(&p.end, &end, 4); p.key = key; p.id[0] = id ? id[0] : ~0u; p.id[1] = id ? id[1] : ~0u; if (n && now[n - 1].key == key && !both) now[n - 1].end = p.end; else if (n < 256) now[n++] = p; else n = 257; };
    for (DWORD i = from; i < out->n && n <= 256; ++i) {
        float end; memcpy(&end, out->at + 2 * i, 4); const DWORD key = out->at[2 * i + 1], *id = both ? ids->at + 2 * (ids_from + i - from) : nullptr; if (!(key & keys)) { put(end, key, id); t = end; continue; }
        bool was = false, first = true; while (t < end) {
            float to = t + step; if (!(to < end)) to = end; const float mid = (t + to) * 0.5f * len; const bool open = Opened(key, GoneAt(line[0] + line[2] * mid, line[1] + line[3] * mid));
            if (!first && open != was) put(t, was ? 1 : key, was ? nullptr : id); if (open) changed = true; was = open; first = false; t = to;
        }
        put(end, was ? 1 : key, was ? nullptr : id);
    }
    if (!changed || n > 256 || g_truth == GetCurrentThreadId()) return; Mark(0); out->n = from; if (both) ids->n = ids_from;
    for (int i = 0; i < n; ++i) { DWORD* p = More(out, 0xaf1740u); p[0] = now[i].end; p[1] = now[i].key; if (both) { p = More(ids, 0xf716a0u); p[0] = now[i].id[0]; p[1] = now[i].id[1]; } }
}
static void __fastcall LineOver(DWORD zones, void* edx, Pieces* out, const float* line, DWORD mask, Pieces* ids) {
    const DWORD a = out->n, b = ids ? ids->n : 0; ((void (__fastcall*)(DWORD, void*, Pieces*, const float*, DWORD, Pieces*))LINE_FN)(zones, edx, out, line, mask, ids); if (g_any_gone) Cut(out, a, ids, b, line);
}
static void __fastcall LineOver2(DWORD zones, void* edx, Pieces* out, const float* line, DWORD mask, Pieces* ids, DWORD normal) {
    const DWORD a = out->n, b = ids ? ids->n : 0; ((void (__fastcall*)(DWORD, void*, Pieces*, const float*, DWORD, Pieces*, DWORD))LINE2_FN)(zones, edx, out, line, mask, ids, normal); if (g_any_gone) Cut(out, a, ids, b, line);
}

static int District(float x, float y) { const DWORD w = *(DWORD*)DISTRICTS; const float at[2] = {x, y}; return w ? ((int (__fastcall*)(DWORD, void*, const float*))0xda4370u)(w, nullptr, at) : -1; }
static Block* BlockOf(int id, bool make) { for (int i = 0; i < g_blocks_n; ++i) if (g_block[i].id == id) return g_block + i; if (!make || g_blocks_n >= 1024) return nullptr; Block* b = g_block + g_blocks_n++; *b = {id, 0, false}; return b; }
static bool __fastcall MayEnter(DWORD link, void* edx, int id, DWORD once) {
    if (g_blocks_n) if (const Block* b = BlockOf(id, false); b && b->gone) return false; return ((bool (__fastcall*)(DWORD, void*, int, DWORD))MAY_ENTER)(link, edx, id, once);
}
// The picture: the game's map of states. 2: destroyed. Trees with it are not drawn, houses show their ruin.
// Only the thread that owns this map may do it: from any other one the game's read lock stays closed for ever and the next one that writes waits without end (0.69.1 stood still).
// A fallen block: when its houses have sunk, their places get the state too, the game then draws its own ruins of them, and Lowered() presses those flat: heaps of broken walls. Only a picture, no cover, no obstacle.
// So the simulation only notes the fields, and Ruins() is called from several places and works where the thread is the right one.
static DWORD StateMap() { static DWORD proxy; if (!proxy) proxy = FindObject("$/M3D/Scene/LevelBuildStateGeoDatabaseProxy"); DWORD v = 0, p = 0, q = 0, db = 0; return proxy && Rd(proxy, &v, 4) && v == 0x197c824u && Rd(proxy + 0xc, &p, 4) && p && Rd(p + 8, &q, 4) && (q &= ~3u) && Rd(q - 4 + 0x2c, &db, 4) ? db : 0; }
static void Ruin(DWORD db, float x, float y, float r, DWORD state) { // 2: destroyed, 8: hidden (not used now, see Lowered)
    const float* in = (const float*)(db + 4); if (!*(DWORD*)(db + 0x20) || !(x - r > in[0] && y - r > in[1] && x + r < in[2] && y + r < in[3])) return;
    Mark(1); const float shape[7] = {x, y, r, x - r, y - r, x + r, y + r}; alignas(16) float box[8] = {x - r, y - r, 0, 1, x + r, y + r, 0, 1};
    ((void (__fastcall*)(DWORD, void*))0x579d80u)(db + 0x64, nullptr); ((void (__fastcall*)(DWORD, void*, float*))0x8e9610u)(*(DWORD*)(db + 0x88), nullptr, box);
    ((void (__fastcall*)(DWORD, void*, DWORD, DWORD, const float*, DWORD, DWORD))0x9a0e60u)(db, nullptr, state * 0x01010101u, state * 0x01010101u, shape, *(DWORD*)(db + 0x20), db + 4); ((void (__fastcall*)(DWORD, void*))0x57ae20u)(db + 0x64, nullptr);
}
// What stands in a fallen block (houses, sheds, walls) goes down into the ground and is gone. There are several kinds of models, each with a function that puts one of them into the list of the picture:
// models, simple pictures of models for the far view, landmarks. All get the place in the world (3 rows of 4, the last of each row is the place, the height is added to that of the ground), so for some seconds
// it gets a lower one and afterwards nothing is put into the list. Plants stay. Only the picture: it runs on the clock of the computer, the simulation knows nothing of it.
static const DWORD FILE_VT = 0x19da8bcu, FAR_VT = 0x19d9f04u, FILE_LOAD = 0xf41c30u; static const float SINKS_LATE = 300, SINKS_MS = 3300, SINKS_BY = 74.286f * 30; static const BYTE BRIDGE = 4, NEAR_FALLEN = 8;
static struct Sink { float at; float box[4]; } g_sink[1024]; static volatile int g_sinks; static std::vector<std::vector<int>> g_fresh; static size_t g_fresh_from; // blocks whose ground is still to be opened for the routes
static struct Heap { int cell; float at; } g_heap[32768]; static volatile int g_heaps, g_heaps_done;
static float Exact() { /* milliseconds */ static LARGE_INTEGER f, t0; LARGE_INTEGER t; if (!f.QuadPart) { QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0); } QueryPerformanceCounter(&t); return (float)((double)(t.QuadPart - t0.QuadPart) * 1000 / (double)f.QuadPart); }
// One picture is drawn in several passes, all of them must see a house at the same height. So the time is taken once for each picture (see Over).
static volatile float g_picture; static volatile DWORD g_picture_at; static float PictureTime() { return GetTickCount() - g_picture_at < 250 ? g_picture : Exact(); }
static bool InFallen(float x, float y) { const BYTE c = GoneAt(x, y); if (!(c & (FALLEN | NEAR_FALLEN)) || c & BRIDGE) return false; const float e = g_cell_ * 0.25f; return ((c | GoneAt(x - e, y) | GoneAt(x + e, y) | GoneAt(x, y - e) | GoneAt(x, y + e)) & FALLEN) != 0; }
// Plants are known by the folder of the file they come from: "vegetation". A path is a chain of names, each with the one above it (+4) and a number (+8); all names stand in one long text, a table says where.
static bool PathHas(DWORD node, const char* what, char* first) {
    DWORD pool = 0, table = 0, all = 0, str[6]; if (!Rd(0x1fcea68u, &pool, 4) || !pool || !Rd(pool + 0x14, &table, 4) || !Rd(pool, &all, 4) || !all || !Rd(all + 0xc, str, sizeof str) || str[5] < 0x10) return false;
    for (int k = 0; k < 14; ++k) {
        DWORD v[3], at[2]; if (!Rd(node, v, sizeof v) || !Rd(table + 8 * v[2], at, sizeof at) || at[1] < at[0] || at[1] > str[4]) return false; char name[80] = {}; const DWORD n = at[1] - at[0] < 79 ? at[1] - at[0] : 79; if (n && !Rd(str[0] + at[0], name, n)) return false;
        for (char& c : name) if (c >= 'A' && c <= 'Z') c += 32; if (!k && first) strcpy(first, name); if (strstr(name, what)) return true; if (!v[1] || v[1] == node) return false; node = v[1];
    }
    return false;
}
static struct Known { DWORD m; bool plant, stump; } g_known[16384]; static Known& KnownOf(DWORD m) { DWORD i = (m >> 3) * 2654435761u >> 18; for (int k = 0; k < 32 && g_known[i].m && g_known[i].m != m; ++k) i = (i + 1) & 16383; return g_known[i]; }
static void __fastcall Loaded(DWORD m, void* edx, DWORD how) { // later the game forgets the path
    DWORD node = 0; char name[80] = {}; const bool plant = Rd(m + 0x8c, &node, 4) && node && PathHas(node, "egetation", name); if (node) { Known& k = KnownOf(m); k.m = 0; k.plant = plant; k.stump = strstr(name, "dest") || strstr(name, "herbe"); k.m = m; static int said, plants, all; ++all; plants += plant; if (++said <= 12 || all % 1000 == 0) Log("destruct: %d models, %d plants, %s\r\n", all, plants, name); }
    ((void (__fastcall*)(DWORD, void*, DWORD))FILE_LOAD)(m, edx, how);
}
static const Known* KnownModel(DWORD m) { DWORD v = 0; if (*(DWORD*)m == FAR_VT && (!Rd(m + 0x38, &v, 4) || !v || !Rd(v, &m, 4) || !m)) return nullptr; const Known& k = KnownOf(m); return k.m == m ? &k : nullptr; }
static float* Moved(const float* at) { alignas(16) static float low[4096][12]; static volatile LONG turn; float* w = low[InterlockedIncrement(&turn) & 4095]; memcpy(w, at, 48); return w; } // a place of its own for a changed copy
static bool Lowered(DWORD m, const float*& at) { // false: not to be drawn
    // A wood that is gone, or a place that was hit: the game takes away only trees that have a stump, all the bushes and small trees would stay, and the far models of the big ones too. Only stumps and grass stay
    if (!g_any_gone) return true; const float e = g_cell_ * 0.2f; /* also trees right at the edge: their crowns would close a small gap again */ if ((GoneAt(at[3], at[7]) | GoneAt(at[3] - e, at[7] - e) | GoneAt(at[3] + e, at[7] - e) | GoneAt(at[3] - e, at[7] + e) | GoneAt(at[3] + e, at[7] + e)) & (BALD | SCORCHED)) if (const Known* k = KnownModel(m); k && k->plant && !k->stump) return false;
    if (!g_sinks) return true; const float x = at[3], y = at[7]; if (!InFallen(x, y)) return true; const Known* what = KnownModel(m); if (what && what->plant) return true;
    if (what && what->stump) { // the ruin of a house: a fifth to a third of its height, each a little different and not quite level
        const DWORD h = ((DWORD)(int)x * 73856093u ^ (DWORD)(int)y * 19349663u) * 2654435761u; float* w = Moved(at); const float flat = 0.2f + (h >> 24) / 255.0f * 0.14f, a = ((h >> 16 & 255) / 255.0f - 0.5f) * 0.1f, b = ((h >> 8 & 255) / 255.0f - 0.5f) * 0.1f; w[2] *= flat; w[6] *= flat; w[10] *= flat; w[8] += a; w[9] += b; at = w; return true;
    }
    const float now = PictureTime();
    for (int i = g_sinks - 1; i >= 0; --i) {
        const Sink& s = g_sink[i]; const float age = now - s.at; if (age >= SINKS_MS) break; if (x < s.box[0] || y < s.box[1] || x > s.box[2] || y > s.box[3]) continue; if (age <= SINKS_LATE) return true;
        const float t = (age - SINKS_LATE) / (SINKS_MS - SINKS_LATE); float* w = Moved(at); w[11] -= SINKS_BY * (0.35f * t + 0.65f * t * t); at = w; return true;
    }
    return false;
}
typedef void(__fastcall* PutFn)(DWORD, void*, const float*, DWORD, DWORD, DWORD, DWORD); static const DWORD PUT_FN[3] = {0xf47930u, 0xf38060u, 0xf38140u};
template <int N> static void __fastcall Put(DWORD m, void* edx, const float* at, DWORD to, DWORD a, DWORD how, DWORD b) { if (Lowered(m, at)) ((PutFn)PUT_FN[N])(m, edx, at, to, a, how, b); }
static const struct { DWORD slot; int fn; const char* what; } PUTS[] = {{0x19da5e8u, 0, "models"}, {0x19da8bcu, 0, "models from files"}, {0x19dacfcu, 0, "models from meshes"}, {0x19d9f04u, 1, "models far away"}, {0x19da068u, 2, "landmarks"}};
// The outlines of the town blocks in the view: those of fallen ones are emptied. Asked for a block under the mouse, the interface gets none where it has fallen.
static void Outlines() {
    static DWORD at; const DWORD now = GetTickCount(); if (!g_blocks_n || now - at < 250) return; at = now; DWORD a = 0, view = 0, map[2] = {}; if (!Rd(0x2026bc0u, &a, 4) || !a || !Rd(a + 0x2c, &view, 4) || !view || !Rd(view + 0x580, map, 8)) return; const DWORD n = map[0] & 0x7ffffff; if (n > 4096 || !map[1]) return;
    for (DWORD i = 0; i < n; ++i) { const DWORD e = map[1] + 0x38 * i; DWORD v[10]; if (!Rd(e, v, sizeof v)) return; if (!v[9] || v[9] > 5000) continue; const Block* b = BlockOf((int)v[0], false); if (b && b->gone) { *(DWORD*)(e + 0x24) = 0; Mark(5); static int said; if (++said <= 40) Log("destruct: outline of town block %d is gone\r\n", (int)v[0]); } }
}
// The highlight of a town block: with every picture the game asks which block is under the mouse and works out the colour of each block (record + 0x80, 0: not coloured). Not for fallen ones.
static const DWORD OVER_CALL = 0xdb0d69u, OVER_FN = 0x95acd0u, TINT_CALL = 0xdb0e56u, TINT_FN = 0xdb0a90u;
static void Picture() { g_picture = Exact(); g_picture_at = GetTickCount(); }
static int __fastcall Over(DWORD layer, void* edx, float x, float y) { Picture(); const int id = ((int (__fastcall*)(DWORD, void*, float, float))OVER_FN)(layer, edx, x, y); if (id >= 0 && g_blocks_n) if (const Block* b = BlockOf(id, false); b && b->gone) return -1; return id; }
static void __fastcall Tint(DWORD block, void* edx, DWORD a, DWORD b) { ((void (__fastcall*)(DWORD, void*, DWORD, DWORD))TINT_FN)(block, edx, a, b); if (g_blocks_n) if (const Block* q = BlockOf(*(int*)block, false); q && q->gone) *(DWORD*)(block + 0x80) = 0; }
static const DWORD ASK_CALLS[6] = {0x10278c2u, 0x104117fu, 0x1059c07u, 0x105a24bu, 0x105e4cbu, 0x105e58bu};
static int __fastcall Asked(DWORD districts, void* edx, const float* at) { const int id = ((int (__fastcall*)(DWORD, void*, const float*))0xda4370u)(districts, edx, at); if (id >= 0 && g_blocks_n) if (const Block* b = BlockOf(id, false); b && b->gone) return -1; return id; }
// The game builds the models of a piece of the map once and draws them again and again, until the map of states says that something changed there (a box that grows, *(db + 88)). While houses go down it is told so
// many times in a second, else they would stand still and then be gone at once.
static void Stir(DWORD db) {
    static float at; static int turn; const float now = Exact(); if (now - at < 50) return; int from = g_sinks; while (from > 0 && now - g_sink[from - 1].at < SINKS_MS + 1200) --from; const int n = g_sinks - from; if (n <= 0) return; at = now; const Sink& s = g_sink[from + ++turn % n]; if (now - s.at < SINKS_LATE) return;
    alignas(16) float box[8] = {s.box[0], s.box[1], 0, 1, s.box[2], s.box[3], 0, 1}; Mark(7); ((void (__fastcall*)(DWORD, void*))0x579d80u)(db + 0x64, nullptr); ((void (__fastcall*)(DWORD, void*, float*))0x8e9610u)(*(DWORD*)(db + 0x88), nullptr, box); ((void (__fastcall*)(DWORD, void*))0x57ae20u)(db + 0x64, nullptr);
}
static void Ruins(int from) { // from: which of our places, for the log
    if (from == 2 && g_destruct) Outlines(); if (!g_destruct || (g_paint_from >= g_paint_to && !g_sinks)) return; const DWORD db = StateMap(); if (!db) return; const DWORD owner = *(DWORD*)(db + 0x68), me = GetCurrentThreadId(); static DWORD told[4]; static int tries;
    if (owner != me) { if (told[from & 3] != me && ++tries <= 12) { told[from & 3] = me; Log("destruct: place %d runs in thread %d, the map of states belongs to %d\r\n", from, me, owner); } return; }
    static bool said; if (!said) { said = true; Log("destruct: ruins are drawn from place %d\r\n", from); } if (g_sinks) Stir(db);
    for (int k = 0; k < 12 && g_heaps_done < g_heaps; ++k) { const Heap& e = g_heap[g_heaps_done]; if (Exact() - e.at < SINKS_MS - 500) break; g_heaps_done = g_heaps_done + 1; Ruin(db, g_cell0[0] + (e.cell % SIDE_ + 0.5f) * g_cell_, g_cell0[1] + (e.cell / SIDE_ + 0.5f) * g_cell_, g_cell_ * 0.55f, 2); static int told; if (++told == 1) Log("destruct: first rubble\r\n"); }
    for (int k = 0; k < 16 && g_paint_from < g_paint_to; ++k) { const int i = g_paint[g_paint_from]; g_paint_from = g_paint_from + 1; Ruin(db, g_cell0[0] + (i % SIDE_ + 0.5f) * g_cell_, g_cell0[1] + (i / SIDE_ + 0.5f) * g_cell_, g_cell_ * 0.71f, 2); }
}
static void Again() { if (!g_any_gone) return; for (int i = 0; i < SIDE_ * SIDE_; ++i) for (BYTE b = BALD; b <= FALLEN; ++b) if (g_gone_[i] & b) SightGone(g_cell0[0] + (i % SIDE_ + 0.5f) * g_cell_, g_cell0[1] + (i / SIDE_ + 0.5f) * g_cell_, g_cell_ * 0.5f, b == FALLEN); }
static void Widen(float x, float y, float h) {
    if (!g_any_gone) { g_gone_box[0] = g_gone_box[2] = x; g_gone_box[1] = g_gone_box[3] = y; } if (x - h < g_gone_box[0]) g_gone_box[0] = x - h; if (y - h < g_gone_box[1]) g_gone_box[1] = y - h; if (x + h > g_gone_box[2]) g_gone_box[2] = x + h; if (y + h > g_gone_box[3]) g_gone_box[3] = y + h;
    g_any_gone = true; g_gone_n = g_gone_n + 1;
}
static void Gone(int i, BYTE how) {
    if (g_gone_[i] & how) return; g_gone_[i] |= how; g_when[i] = (WORD)(*(int*)(*(DWORD*)CLOCK + 0xd0) / 10); const float x = g_cell0[0] + (i % SIDE_ + 0.5f) * g_cell_, y = g_cell0[1] + (i / SIDE_ + 0.5f) * g_cell_, h = g_cell_ * 0.5f;
    Widen(x, y, h); SightGone(x, y, h, how == FALLEN); if (how == BALD && g_paint_to < (int)(sizeof g_paint / sizeof *g_paint)) { g_paint[g_paint_to] = i; g_paint_to = g_paint_to + 1; }
}
static DWORD GroundKey(float x, float y) { const DWORD z = *(DWORD*)0x2026e74u; DWORD key = 0; alignas(16) const float at[4] = {x, y, 0, 0}; if (z) ((DWORD (__fastcall*)(DWORD, void*, DWORD*, const float*, DWORD))POINT_FN)(z, nullptr, &key, at, ~0u); return key; }
// The game lists whole squads (companies) in a block, not single units.
static void Dust(const std::vector<int>& down); static void Collapse(int id, float x, float y) {
    Mark(2); std::vector<int> down; int cells = 0, squads = 0; const int cx = (int)((x - g_cell0[0]) / g_cell_), cy = (int)((y - g_cell0[1]) / g_cell_), R_ = 45;
    for (int j = cy - R_; j <= cy + R_; ++j) for (int i = cx - R_; i <= cx + R_; ++i) if (i >= 0 && j >= 0 && i < SIDE_ && j < SIDE_) {
        static const float SPOT_[5][2] = {{0.5f, 0.5f}, {0.15f, 0.15f}, {0.85f, 0.15f}, {0.15f, 0.85f}, {0.85f, 0.85f}}; for (auto& e : SPOT_) if (District(g_cell0[0] + (i + e[0]) * g_cell_, g_cell0[1] + (j + e[1]) * g_cell_) == id) { if (!(g_gone_[j * SIDE_ + i] & FALLEN)) down.push_back(j * SIDE_ + i); Gone(j * SIDE_ + i, FALLEN); ++cells; break; }
    }
    if (!down.empty() && g_sinks < 1024) {
        Sink& q = g_sink[g_sinks]; q = {Exact(), {1e30f, 1e30f, -1e30f, -1e30f}}; for (int c : down) {
            const float u = g_cell0[0] + c % SIDE_ * g_cell_, v = g_cell0[1] + c / SIDE_ * g_cell_, e = g_cell_; if (u - e < q.box[0]) q.box[0] = u - e; if (v - e < q.box[1]) q.box[1] = v - e; if (u + 2 * e > q.box[2]) q.box[2] = u + 2 * e; if (v + 2 * e > q.box[3]) q.box[3] = v + 2 * e;
            for (int j = c / SIDE_ - 1; j <= c / SIDE_ + 1; ++j) for (int i = c % SIDE_ - 1; i <= c % SIDE_ + 1; ++i) if (i >= 0 && j >= 0 && i < SIDE_ && j < SIDE_) { BYTE& f = g_gone_[j * SIDE_ + i]; if (f & NEAR_FALLEN) continue; f |= NEAR_FALLEN; for (int k = 0; k < 9; ++k) if (GroundKey(g_cell0[0] + (i + 0.17f + 0.33f * (k % 3)) * g_cell_, g_cell0[1] + (j + 0.17f + 0.33f * (k / 3)) * g_cell_) & g_bridge_keys) f |= BRIDGE; }
        }
        for (int c : down) { bool house = false; for (int k = 0; k < 5; ++k) house = house || (GroundKey(g_cell0[0] + (c % SIDE_ + (k == 1 || k == 2 ? 0.2f : k ? 0.8f : 0.5f)) * g_cell_, g_cell0[1] + (c / SIDE_ + (k == 1 || k == 3 ? 0.2f : k ? 0.8f : 0.5f)) * g_cell_) & g_house_keys) != 0; if (house && g_heaps < (int)(sizeof g_heap / sizeof *g_heap)) { g_heap[g_heaps] = {c, q.at}; g_heaps = g_heaps + 1; } }
        g_sinks = g_sinks + 1; g_fresh.push_back(down); Dust(down);
    }
    const DWORD list = ((DWORD (__fastcall*)(DWORD, void*, int))0xda5d30u)(*(DWORD*)DISTRICTS, nullptr, id); DWORD who[8]; int n = 0; if (list) for (DWORD k = 0; k < *(DWORD*)(list + 0xc) && n < 8; ++k) who[n++] = (*(DWORD**)(list + 8))[k];
    int inside = 0; for (int k = 0; k < n; ++k) for (int e = 0, all = Inside(who[k], 0, nullptr); e < all; ++e, ++inside) if (DWORD u = ~0u; Inside(who[k], e, &u)) if (const DWORD m = Both(0x38, u); m && *(DWORD*)m == 0x19b5b08u) { // half of the full strength, but never the last man
        const float most = *(float*)(m + 0x194), left = most - *(float*)(m + 0x19c); float hurt = most * 0.5f; if (hurt > left - 1) hurt = left - 1; if (!(hurt > 0)) continue; alignas(16) BYTE hit[0x80] = {};
        ((float (__fastcall*)(DWORD, void*, float, DWORD, DWORD, const BYTE*, DWORD))HURT_FN)(m, nullptr, hurt, 0, 0, hit, 2); ++squads;
    }
    for (int k = 0; k < n; ++k) WalkOut(who[k], id, *(int*)(*(DWORD*)CLOCK + 0xd0));
    static int said; if (++said <= 200) Log("destruct: town block %d is down at %d %d, %d fields, %d of %d units in %d squads inside hurt\r\n", id, (int)x, (int)y, cells, squads, inside, n);
}
// While the houses go down: the mod's effect FX_ZZ_Collapse at up to four places of the block, one after the other (a few big puffs of dust), nothing else. No damage, the same on every computer.
static const Strike* g_by; static void Dust(const std::vector<int>& down) {
    const DWORD hits = *(DWORD*)HITS; if (!g_by || !hits) return; static int since, spent; const int now = *(int*)(*(DWORD*)CLOCK + 0xd0); if (now < since || now - since >= 40) { since = now; spent = 0; } // a carpet of bombs takes many blocks at once: not more than 24 clouds within 8 seconds
    std::vector<int> house; for (int c : down) { const float x = g_cell0[0] + (c % SIDE_ + 0.5f) * g_cell_, y = g_cell0[1] + (c / SIDE_ + 0.5f) * g_cell_; if (GroundKey(x, y) & g_house_keys) house.push_back(c); } const std::vector<int>& from = house.size() > 3 ? house : down; const int n = (int)from.size(), most = n < 4 ? n : 4;
    static const BYTE TURN[4] = {1, 3, 0, 2}; for (int k = 0; k < most && spent < 24; ++k, ++spent) {
        const int c = from[(2 * (most < 4 ? k : TURN[k]) + 1) * n / (2 * most)]; float at[3] = {g_cell0[0] + (c % SIDE_ + 0.5f) * g_cell_, g_cell0[1] + (c / SIDE_ + 0.5f) * g_cell_, 0}; at[2] = Ground(at) + 100; const float late = 0.05f + 0.25f * k;
        Boom(hits, g_by->ammo, g_by->team, g_by->owner, at, late, DUST | BITE, 2);
    }
}
// Called for each explosion of the simulation. Only written down here; what follows from it is worked out in Destruct().
static void Struck(DWORD ammo, const float* at, DWORD how, DWORD team, DWORD owner) {
    if (!g_destruct || !ammo || !(how & 1) || *(BYTE*)(ammo + 0xf9) || *(int*)(ammo + 0xe8) != 3 || g_strikes >= STRIKES) return; // without submunition, high explosive
    const int kind = *(int*)(ammo + 0xec); const float hurt = *(float*)(ammo + 0xac), wide = *(float*)(ammo + 0xa8); const bool burns = *(DWORD*)(ammo + 0x110) && *(float*)(ammo + 0x114) >= 1 && wide >= 3900;
    if (!burns && !(hurt >= 8 || (hurt >= 3.5f && (kind == 1 || kind == 4 || kind == 5)) || (hurt >= 1.9f && kind <= 1))) return; if (!(wide >= 1150 && wide < 60000)) return; // kind 0 and 1: guns, rockets, mortars, also those of tanks and squads. Autocannons (up to 1 HE, 600 wide), machine guns and hand grenades (kind 2) do nothing
    // A missile against the ground (Luna, ATACMS, Kh-35) is so fast that the game lets it go off up to one step before it is down, often more than 12 m high: that counts as a hit on the ground too, and its big warhead counts six times (one warhead is twice as strong against buildings as it was up to 0.98.13)
    const bool rocket = kind == 5 && *(BYTE*)(ammo + 0xf1); const float high = at[2] - Ground(at); if (rocket) { static int told; if (++told <= 60) Log("destruct: missile hits at %d %d, %d high, %d wide\r\n", (int)at[0], (int)at[1], (int)high, (int)wide); }
    if (high > (rocket ? 25000 : 2500)) return; g_strike[g_strikes++] = {at[0], at[1], wide, burns ? 12 : (int)(hurt * (rocket ? 12 : 2) + 0.5f), burns, ammo, team, owner}; // others in the air: a missile against planes
}
static DWORD GroundKind(DWORD all, DWORD key) { // as 0xab06f0, but that one crashes when the map does not know the kind
    DWORD h = (key ^ 0xdeadbeefu) + (key << 4); h ^= h >> 10; h = (h + (h >> 24)) * 0x81u; h ^= h >> 13; DWORD node = 0, v = 0; ((void (__fastcall*)(DWORD, void*, const DWORD*, DWORD, DWORD*))0x4dc2d0u)(all + 0x14, nullptr, &key, h, &node); return node && Rd(node + 4, &v, 4) ? v : 0;
}
// Tanks and squads drive through a fallen block: its ground is open anyway (PointAt), but the route network (see ways.h) leaves most houses out. The game has one network for each kind of mover: 1 swimming
// vehicles, 2 other vehicles, 3 squads. It looks for routes only inside the steps of the simulation, and the networks change at one place of a step, so all computers find the same routes.
static const DWORD NET_NEW = 0x528b90u, NET_FREE = 0x523370u, OURS_NET = 0x33524757u; static struct NetKeep { std::vector<BYTE> first; int used; } g_netkeep[4]; static struct Left { DWORD net; int step; } g_left[64]; static int g_lefts; static bool g_ways;
static int Step() { return *(int*)(*(DWORD*)CLOCK + 0xd0); }
static DWORD* NetOf(int k) { const DWORD top = *(DWORD*)0x201d31cu, all = top ? *(DWORD*)(top + 0x28) : 0; return all && *(DWORD*)all == 0x199ce58u && *(DWORD*)(all + 0x18 + 4 * k) ? (DWORD*)(all + 0x18 + 4 * k) : nullptr; }
static void NetDrop(bool all) { for (int i = 0; i < g_lefts;) if (all || Step() - g_left[i].step > 15) { ((void (__cdecl*)(DWORD))NET_FREE)(g_left[i].net); g_left[i] = g_left[--g_lefts]; } else ++i; } // the interface may still look at the old one. By steps, not by the clock of the computer: what is possible in a step must be the same everywhere
static bool NetSet(DWORD* slot, const std::vector<BYTE>& net) {
    if (g_lefts >= 64) return false; const DWORD to = ((DWORD (__cdecl*)(DWORD, DWORD, DWORD))NET_NEW)(0, (DWORD)net.size(), *(DWORD*)0x1d6b084u); if (!to) return false; memcpy((void*)to, net.data(), net.size()); *(DWORD*)(to + 0x24) = OURS_NET;
    g_left[g_lefts++] = {*slot, Step()}; *slot = to; return true;
}
static void WaysStart(DWORD all) {
    g_ways = false; g_fresh.clear(); g_fresh_from = 0; NetDrop(true); const DWORD plain = GroundKind(all, 1); float v[5] = {}; if (plain) Rd(plain + 0x24, v, sizeof v); Log("ways: open ground, speeds %d %d %d %d %d percent, kinds asked %08x\r\n", (int)(v[0] * 100), (int)(v[1] * 100), (int)(v[2] * 100), (int)(v[3] * 100), (int)(v[4] * 100), *(DWORD*)(all + 0xf4)); if (!plain) return;
    for (int k = 1; k <= 3; ++k) {
        DWORD* slot = NetOf(k); NetKeep& w = g_netkeep[k]; if (!slot) { Log("ways: no network %d\r\n", k); return; } const BYTE* net = (const BYTE*)*slot; if (*(DWORD*)(net + 0x24) != OURS_NET) { if (!ways::Sane(net)) { Log("ways: network %d looks different\r\n", k); return; } w.first.assign(net, net + *(DWORD*)(net + 0x20)); }
        if (w.first.empty()) return; const int n = *(WORD*)&w.first[0xc], room = n > 55000 ? 65000 - n : 10000; w.used = *(WORD*)&w.first[0xe] - 1; if (room < 100 || !NetSet(slot, ways::Build(w.first.data(), w.used, room, {}, {}))) return; Log("ways: network %d, %d circles, room for %d\r\n", k, w.used, room);
    }
    g_ways = true;
}
static void WaysOpen() { // one block in each step
    if (g_lefts) NetDrop(false); if (g_fresh_from >= g_fresh.size()) return; const std::vector<int> fields = std::move(g_fresh[g_fresh_from++]); if (!g_ways) return;
    int n[4] = {}; for (int k = 1; k <= 3; ++k) {
        DWORD* slot = NetOf(k); if (!slot || *(DWORD*)(*slot + 0x24) != OURS_NET) continue; const BYTE* net = (const BYTE*)*slot; NetKeep& w = g_netkeep[k]; std::vector<ways::Node> add; std::vector<std::vector<ways::U2>> links; const int left = *(WORD*)(net + 0xe) - 1 - w.used;
        n[k] = ways::Fill(net, w.used, {g_cell0[0], g_cell0[1], g_cell_, SIDE_}, fields, [](float x, float y) { const DWORD key = GroundKey(x, y); return !key || (key & (g_house_keys | g_drive_keys)) != 0; }, left < 1500 ? left : 1500, add, links); if (n[k] && NetSet(slot, ways::Build(net, w.used, 0, add, links))) w.used += n[k];
    }
    static int said; if (++said <= 300) Log("ways: %d %d %d circles over %d fallen fields, %d in use\r\n", n[1], n[2], n[3], (int)fields.size(), g_netkeep[2].used);
}
static void Destruct() {
    static int battle; static DWORD world; const DWORD w = *(DWORD*)WORLD, all = *(DWORD*)0x2026174u; if (!w || !all || !*(DWORD*)CLOCK || !*(DWORD*)(w + 0x28)) return; const int b = Battle();
    if (b != battle || w != world) {
        battle = b; world = w; memset(g_gone_, 0, sizeof g_gone_); memset(g_worn, 0, sizeof g_worn); memset(g_burnt, 0, sizeof g_burnt); g_any_gone = false; g_gone_n = g_gone_n + 1; g_strikes = g_blocks_n = 0; g_paint_from = 0; g_paint_to = 0; g_sinks = 0; g_heaps_done = 0; g_heaps = 0; g_wood_keys = g_house_keys = g_bridge_keys = 0; g_drive_keys = 1;
        const float* m = (const float*)(*(DWORD*)(w + 0x28) + 4); const float ex = m[2] - m[0], ey = m[3] - m[1], e = ex > ey ? ex : ey; g_cell0[0] = m[0]; g_cell0[1] = m[1]; memcpy(g_map_box, m, 16); g_cell_ = e / SIDE_ > 2600 ? e / SIDE_ : 2600;
        for (int k = 1; k < 32; ++k) { const DWORD o = GroundKind(all, 1u << k); BYTE t[0x70]; if (!o || !Rd(o, t, sizeof t)) continue; const int kind = *(int*)(t + 0x6c); const float high = *(float*)(t + 0x48), hides = *(float*)(t + 0xc);
            bool drive = true; for (int e = 0; e < 5; ++e) drive = drive && *(float*)(t + 0x24 + 4 * e) > 0; if (kind == 38 || kind == 82 || kind == 86 || kind == 90 || kind == 94) g_bridge_keys |= 1u << k; else if (drive) g_drive_keys |= 1u << k; Log("destruct: ground %d, kind %d, speeds %d %d %d %d %d\r\n", k, kind, (int)(*(float*)(t + 0x24) * 100), (int)(*(float*)(t + 0x28) * 100), (int)(*(float*)(t + 0x2c) * 100), (int)(*(float*)(t + 0x30) * 100), (int)(*(float*)(t + 0x34) * 100));
            if (kind == 46 || kind == 62 || kind == 66 || kind == 70 || kind == 74) g_house_keys |= 1u << k; else if (high > 215 && !t[0x56] && hides >= 4 && kind != 132 && kind != 140 && kind != 148) g_wood_keys |= 1u << k; }
        WaysStart(all); Log("destruct: field %d, woods %08x, houses %08x\r\n", (int)g_cell_, g_wood_keys, g_house_keys);
    }
    for (int s = 0; s < g_strikes; ++s) {
        const Strike& h = g_strike[s]; const float r = h.r * (h.burns ? NAPALM_REACH : WOOD_REACH); const int x0 = (int)((h.x - r - g_cell0[0]) / g_cell_), x1 = (int)((h.x + r - g_cell0[0]) / g_cell_), y0 = (int)((h.y - r - g_cell0[1]) / g_cell_), y1 = (int)((h.y + r - g_cell0[1]) / g_cell_); int bald = 0;
        for (int j = y0 < 0 ? 0 : y0; j <= y1 && j < SIDE_; ++j) for (int i = x0 < 0 ? 0 : x0; i <= x1 && i < SIDE_; ++i) {
            const int c = j * SIDE_ + i; if (g_gone_[c] & BALD) continue; const float x = g_cell0[0] + (i + 0.5f) * g_cell_, y = g_cell0[1] + (j + 0.5f) * g_cell_; float d = Root((x - h.x) * (x - h.x) + (y - h.y) * (y - h.y)) - g_cell_ * 0.5f; if (d < 0) d = 0; if (d >= r) continue;
            if (h.burns) { const WORD step = (WORD)(*(int*)(*(DWORD*)CLOCK + 0xd0) + 1); const bool same = g_burnt[c] && (WORD)(step - g_burnt[c]) < 15; g_burnt[c] = step; if (same) continue; } /* the bombs of one run count once */ const int worn = g_worn[c] + (h.burns ? (WOOD_BEARS + NAPALM_RUNS - 1) / NAPALM_RUNS : (int)(h.hurt * (1 - d / r))); g_worn[c] = (BYTE)(worn > 255 ? 255 : worn); if (worn >= BUSH_BEARS) g_when[c] = (WORD)(*(int*)(*(DWORD*)CLOCK + 0xd0) / 10); if (worn >= BUSH_BEARS && !(g_gone_[c] & SCORCHED)) { g_gone_[c] |= SCORCHED; Widen(x, y, g_cell_ * 0.5f); } if (worn < WOOD_BEARS) continue;
            bool wood = false; static const float SPOT_[5][2] = {{0, 0}, {-0.4f, -0.4f}, {0.4f, -0.4f}, {-0.4f, 0.4f}, {0.4f, 0.4f}}; for (auto& e : SPOT_) if (GroundKey(x + e[0] * g_cell_, y + e[1] * g_cell_) & g_wood_keys) { wood = true; break; }
            if (wood) { Gone(c, BALD); ++bald; }
        }
        static const float RING9[9][2] = {{0, 0}, {1, 0}, {0.7f, 0.7f}, {0, 1}, {-0.7f, 0.7f}, {-1, 0}, {-0.7f, -0.7f}, {0, -1}, {0.7f, -0.7f}}; int met[9], mets = 0; for (int k = 0; k < 9; ++k) {
            const float x = h.x + RING9[k][0] * h.r * BLOCK_REACH, y = h.y + RING9[k][1] * h.r * BLOCK_REACH; const int id = District(x, y); if (id < 0) continue; bool had = false; for (int e = 0; e < mets; ++e) had = had || met[e] == id; if (had) continue; met[mets++] = id;
            Block* q = BlockOf(id, true); if (!q || q->gone) continue; q->worn += k ? h.hurt / 2 : h.hurt; static int said; if (++said <= 300) Log("destruct: town block %d hit, HE %d of %d\r\n", id, q->worn / 2, BLOCK_BEARS / 2); if (q->worn >= BLOCK_BEARS) { q->gone = true; g_by = &h; Collapse(id, x, y); g_by = nullptr; }
        }
        static int told; if (bald && ++told <= 200) Log("destruct: %d fields of wood gone at %d %d%s\r\n", bald, (int)h.x, (int)h.y, h.burns ? ", burnt" : "");
    }
    g_strikes = 0; WaysOpen(); Ruins(0);
    const int now = *(int*)(*(DWORD*)CLOCK + 0xd0); if (g_any_gone && now % 300 == 0) { DWORD sum = 2166136261u; for (int i = 0; i < SIDE_ * SIDE_; ++i) sum = (sum ^ (g_gone_[i] | g_worn[i] << 8)) * 16777619u; for (int i = 0; i < g_blocks_n; ++i) sum = (sum ^ (DWORD)(g_block[i].id * 4096 + g_block[i].worn)) * 16777619u; Log("destruct: step %d, sum %08x\r\n", now, sum); } // the same number on every computer
}
static void __cdecl Links() { Destruct(); ((void (__cdecl*)())LINKS_FN)(); }
static void DestructStart() {
    BYTE b[5]; auto calls = [&](DWORD at, DWORD to) { return Rd(at, b, 5) && b[0] == 0xe8 && at + 5 + *(DWORD*)(b + 1) == to; }; bool ok = calls(LINKS_CALL, LINKS_FN); for (DWORD c : ENTER_CALLS) ok = ok && calls(c, MAY_ENTER); DWORD v[5] = {}; ok = ok && Rd(ZONES_VT, v, sizeof v) && v[2] == LINE_FN && v[3] == LINE2_FN && v[4] == POINT_FN;
    ok = ok && Rd(0x19b5ba0u, v, 4) && v[0] == HURT_FN; if (!ok) { Log("destruct off: unexpected game version\r\n"); return; }
    if (!Swap(ZONES_VT + 8, LINE_FN, (void*)&LineOver, "destruct, lines") || !Swap(ZONES_VT + 12, LINE2_FN, (void*)&LineOver2, "destruct, lines 2") || !Swap(ZONES_VT + 16, POINT_FN, (void*)&PointAt, "destruct, points")) return;
    for (DWORD c : ENTER_CALLS) SwapCall(c, MAY_ENTER, (void*)&MayEnter); Log("destruct: highlight of fallen blocks %s\r\n", SwapCall(OVER_CALL, OVER_FN, (void*)&Over) && SwapCall(TINT_CALL, TINT_FN, (void*)&Tint) ? "off" : "stays: unexpected game version"); int asks = 0; for (DWORD c : ASK_CALLS) asks += SwapCall(c, 0xda4370u, (void*)&Asked); Log("destruct: the mouse asks at %d places\r\n", asks); static void* const PUT[3] = {(void*)&Put<0>, (void*)&Put<1>, (void*)&Put<2>}; Swap(FILE_VT + 0x1c, FILE_LOAD, (void*)&Loaded, "destruct, plants"); for (auto& q : PUTS) Swap(q.slot + 0x58, PUT_FN[q.fn], PUT[q.fn], q.what); g_destruct = SwapCall(LINKS_CALL, LINKS_FN, (void*)&Links); Log("destructible woods and town blocks %s\r\n", g_destruct ? "on" : "off");
}
