// Rockets of the mod's own models disappear when they are fired and come back when the launcher is loaded again. Pictures only.
// In such a model the rockets hang on bones of their own, dkws_tip_01, dkws_tip_02 ... (up to 12), in the order in which they are fired. The simulation step writes down
// where the launchers stand that have fired, and which part of the salvo is gone (one rocket on the launcher) or of all it carries (several). The part of the picture that turns the turret looks up its own place there and folds the bones up whose rockets are gone.
// A launcher whose missile lies inside may have doors: dkws_door_01 (left) and dkws_door_02 (right) on their hinge lines, dkws_door_03 below the middle of the two. They swing open with the first degrees the missile rises.
#pragma once
static const DWORD TURRET_VT = 0x1a24640u, TURRET_INIT = 0x1497b00u, TURRET_RUN = 0x148fa50u; static const int TIPS = 12;
static struct Tip { volatile DWORD op; int n, bone[TIPS], door[3], trail[3]; float axle[2]; bool rolling; } g_tip[256]; static volatile LONG g_tips; static bool g_tips_on; static CRITICAL_SECTION g_tip_lock; static struct Empty { float x, y, gone, all; /* part of the salvo, part of everything it carries */ } g_empty_[256]; static int g_empties;
static WORD BoneName(const char* s) { DWORD w[2] = {}; ((void (__fastcall*)(DWORD*, void*, const char*))0x4e7a30u)(w, nullptr, s); return (WORD)w[0]; }
static void __fastcall TurretInit(DWORD op, void* edx, DWORD at) {
    ((void (__fastcall*)(DWORD, void*, DWORD))TURRET_INIT)(op, edx, at); const DWORD a = at ? *(DWORD*)at : 0, mesh = a ? *(DWORD*)(a + 8) : 0; if (!mesh) return;
    struct Locked { Locked() { EnterCriticalSection(&g_tip_lock); } ~Locked() { LeaveCriticalSection(&g_tip_lock); } } locked; static WORD name[TIPS], door_[3]; static volatile LONG ready; if (!ready) { for (int k = 0; k < TIPS; ++k) { char s[16] = "dkws_tip_00"; s[9] = (char)('0' + (k + 1) / 10); s[10] = (char)('0' + (k + 1) % 10); DWORD w[2] = {}; ((void (__fastcall*)(DWORD*, void*, const char*))0x4e7a30u)(w, nullptr, s); name[k] = (WORD)w[0]; } for (int k = 0; k < 3; ++k) { char s[16] = "dkws_door_01"; s[11] = (char)('1' + k); DWORD w[2] = {}; ((void (__fastcall*)(DWORD*, void*, const char*))0x4e7a30u)(w, nullptr, s); door_[k] = (WORD)w[0]; } ready = 1; }
    int bone[TIPS], n = 0; while (n < TIPS) { const int i = ((int (__fastcall*)(DWORD, void*, DWORD))0x14701a0u)(mesh, nullptr, name[n]); if (i < 0) break; bone[n++] = i; } int door[3]; for (int k = 0; k < 3; ++k) door[k] = ((int (__fastcall*)(DWORD, void*, DWORD))0x14701a0u)(mesh, nullptr, door_[k]); const bool doors = door[0] >= 0 && door[1] >= 0 && door[2] >= 0; if (!doors) door[0] = -1;
    static WORD rope[3]; if (!rope[0]) { rope[1] = BoneName("dkws_trail_02"); rope[2] = BoneName("chassis"); rope[0] = BoneName("dkws_trail_01"); } int trail[3]; for (int k = 0; k < 3; ++k) trail[k] = ((int (__fastcall*)(DWORD, void*, DWORD))0x14701a0u)(mesh, nullptr, rope[k]); const bool towed = trail[0] >= 0 && trail[1] >= 0 && trail[2] >= 0; if (!towed) trail[0] = -1;
    int free_ = -1; for (int i = 0; i < g_tips; ++i) { if (g_tip[i].op == op) { g_tip[i].op = 0; } if (!g_tip[i].op && free_ < 0) free_ = i; } if (!n && !doors && !towed) return; // this address belonged to another picture before
    if (free_ < 0) { if (g_tips >= 256) return; free_ = InterlockedIncrement(&g_tips) - 1; if (free_ >= 256) return; } g_tip[free_].n = n; memcpy(g_tip[free_].bone, bone, sizeof bone); memcpy(g_tip[free_].door, door, sizeof door); memcpy(g_tip[free_].trail, trail, sizeof trail); g_tip[free_].rolling = false; g_tip[free_].op = op;
    static int said; if (++said <= 12) Log("rockets: a picture with %d of them%s\r\n", n, doors ? " and doors" : towed ? " on a trailer" : "");
}
static void Doors(DWORD op, DWORD pose, DWORD values, DWORD how, const int* door) { // a bone is a turn and a place (last of each row) as seen from the bone above it; all three hang on the same one
    if (*(int*)(op + 0x10) == -1 || *(int*)(op + 0x14) == -1) return; float up = ((float (__fastcall*)(DWORD, void*, DWORD, DWORD))0x14950e0u)(values, nullptr, *(DWORD*)(*(DWORD*)(op + 8) + 0x18), how); if (up < 0) up = -up; // how far the missile is raised: the value the game has just used itself
    float open = (up - 0.01f) / 0.09f; if (!(open > 0)) return; if (open > 1) open = 1; open = open * open * (3 - 2 * open);
    alignas(16) float m[3][12]; for (int k = 0; k < 3; ++k) ((void (__fastcall*)(DWORD, void*, float*, DWORD))0x6a4790u)(pose, nullptr, m[k], door[k]);
    float l[3], u[3]; for (int i = 0; i < 3; ++i) { l[i] = m[1][4 * i + 3] - m[0][4 * i + 3]; u[i] = (m[0][4 * i + 3] + m[1][4 * i + 3]) / 2 - m[2][4 * i + 3]; } // from hinge to hinge, and up
    float a[3] = {l[1] * u[2] - l[2] * u[1], l[2] * u[0] - l[0] * u[2], l[0] * u[1] - l[1] * u[0]}; const float n = __builtin_sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); if (!(n > 1e-9f)) return; for (float& v : a) v /= n;
    const float turn = open * 2.0f, s = (float)__builtin_sin(turn), c = (float)__builtin_cos(turn);
    for (int k = 0; k < 2; ++k) { const float q = k ? -s : s; const float t[3][3] = {{c + a[0] * a[0] * (1 - c), a[0] * a[1] * (1 - c) - a[2] * q, a[0] * a[2] * (1 - c) + a[1] * q}, {a[1] * a[0] * (1 - c) + a[2] * q, c + a[1] * a[1] * (1 - c), a[1] * a[2] * (1 - c) - a[0] * q}, {a[2] * a[0] * (1 - c) - a[1] * q, a[2] * a[1] * (1 - c) + a[0] * q, c + a[2] * a[2] * (1 - c)}};
        alignas(16) float o[12]; memcpy(o, m[k], sizeof o); for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) o[4 * i + j] = t[i][0] * m[k][j] + t[i][1] * m[k][4 + j] + t[i][2] * m[k][8 + j]; ((void (__fastcall*)(DWORD, void*, DWORD, const float*))0x6a5580u)(pose, nullptr, door[k], o); }
}
// A trailer: dkws_trail_01 on the hitch carries everything that is towed, dkws_trail_02 marks its rear axle (both hang on the chassis). The axle is pulled along behind the hitch, as a real one is, and the trailer points from one to the other.
static void Trail(DWORD pose, DWORD values, Tip& t) {
    const float* w = (const float*)values; alignas(16) float c[12], h[12], a[12]; const auto get = (void (__fastcall*)(DWORD, void*, float*, DWORD))0x6a4790u; get(pose, nullptr, c, t.trail[2]); get(pose, nullptr, h, t.trail[0]); get(pose, nullptr, a, t.trail[1]);
    float m[3][4]; for (int i = 0; i < 3; ++i) for (int j = 0; j < 4; ++j) m[i][j] = w[4 * i] * c[j] + w[4 * i + 1] * c[4 + j] + w[4 * i + 2] * c[8 + j] + (j == 3 ? w[4 * i + 3] : 0); // from the chassis to the world
    const auto out = [&](const float* b, int i) { return m[i][0] * b[3] + m[i][1] * b[7] + m[i][2] * b[11] + m[i][3]; }; const float hx = out(h, 0), hy = out(h, 1), rx = out(a, 0) - hx, ry = out(a, 1) - hy, len = __builtin_sqrtf(rx * rx + ry * ry); if (!(len > 1)) return;
    float x = t.axle[0] - hx, y = t.axle[1] - hy, d = __builtin_sqrtf(x * x + y * y); if (!t.rolling || !(d > len * 0.3f && d < len * 2)) { x = rx; y = ry; d = len; } x *= len / d; y *= len / d;
    float turn = (float)__builtin_atan2(rx * y - ry * x, rx * x + ry * y); const float most = 1.05f; if (turn > most || turn < -most) { turn = turn > 0 ? most : -most; const float s = (float)__builtin_sin(turn), k = (float)__builtin_cos(turn); x = rx * k - ry * s; y = rx * s + ry * k; } t.axle[0] = hx + x; t.axle[1] = hy + y; t.rolling = true; if (turn < 0.002f && turn > -0.002f) return;
    float u[3] = {m[2][0], m[2][1], m[2][2]}; const float n = __builtin_sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]); if (!(n > 1e-6f)) return; for (float& v : u) v /= n; // up, as the chassis sees it
    if (m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]) < 0) turn = -turn;
    const float q = (float)__builtin_sin(turn), k = (float)__builtin_cos(turn), l = 1 - k; const float r[3][3] = {{k + u[0] * u[0] * l, u[0] * u[1] * l - u[2] * q, u[0] * u[2] * l + u[1] * q}, {u[1] * u[0] * l + u[2] * q, k + u[1] * u[1] * l, u[1] * u[2] * l - u[0] * q}, {u[2] * u[0] * l - u[1] * q, u[2] * u[1] * l + u[0] * q, k + u[2] * u[2] * l}};
    alignas(16) float o[12]; memcpy(o, h, sizeof o); for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) o[4 * i + j] = r[i][0] * h[j] + r[i][1] * h[4 + j] + r[i][2] * h[8 + j]; ((void (__fastcall*)(DWORD, void*, DWORD, const float*))0x6a5580u)(pose, nullptr, t.trail[0], o);
}
static void __fastcall TurretRun(DWORD op, void* edx, DWORD pose, DWORD values, DWORD how) {
    ((void (__fastcall*)(DWORD, void*, DWORD, DWORD, DWORD))TURRET_RUN)(op, edx, pose, values, how); const int all = g_tips < 256 ? g_tips : 256; for (int i = 0; i < all; ++i) if (Tip& t = g_tip[i]; t.op == op) {
        if (t.door[0] >= 0) Doors(op, pose, values, how, t.door); if (t.trail[0] >= 0) Trail(pose, values, t); if (!t.n) return;
        const float* m0 = (const float*)values; const float x = m0[3], y = m0[7]; float gone = 0, best = 2200.0f * 2200; EnterCriticalSection(&g_tip_lock); for (int k = 0; k < g_empties; ++k) { const float dx = g_empty_[k].x - x, dy = g_empty_[k].y - y, q = dx * dx + dy * dy; if (q < best) { best = q; gone = (t.n > 1 ? g_empty_[k].all : g_empty_[k].gone) * t.n; } }
        static int told; if (g_empties && ++told % 400 == 1 && told < 4000) Log("rockets: picture at %d %d, launcher that has fired at %d %d, %d of %d gone here\r\n", (int)x, (int)y, (int)g_empty_[0].x, (int)g_empty_[0].y, (int)(gone + 0.5f), t.n); LeaveCriticalSection(&g_tip_lock);
        if (gone > 0.5f) Mark(4); for (int k = 0; k < t.n && gone > k + 0.95f; ++k) { alignas(16) float m[12]; ((void (__fastcall*)(DWORD, void*, float*, DWORD))0x6a4790u)(pose, nullptr, m, t.bone[k]); for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) m[4 * r + c] *= 0.0001f; ((void (__fastcall*)(DWORD, void*, DWORD, const float*))0x6a5580u)(pose, nullptr, t.bone[k], m); /* the number first here, last when it is read */ }
        return;
    }
}
static void Tips(int now) { // in every step; only looks, changes nothing in the simulation
    (void)now; if (!g_tips_on || g_tips < 1) return; static Empty e_[256]; int n_ = 0; static struct { DWORD id; int gone; bool full; } T_[4096];
    const Arr guns = Active(0x208), at_ = Active(PLACE); for (DWORD i = 0; i < guns.count && i < 4096 && n_ < 256; ++i) {
        const DWORD m = guns.at[i]; if (!m || *(DWORD*)m != 0x19bf3a8u) continue; const DWORD id = *(DWORD*)(m + 8), *t = *(const DWORD**)(m + 0x20); float gone = -1, spent = 0; int s_[4] = {};
        for (DWORD e = 0, n = *(DWORD*)(m + 0x24); t && e < n && e < 4 && gone < 0; ++e) for (DWORD k = 0, at = *(DWORD*)(t[e] + 0x20), c = *(DWORD*)(t[e] + 0x24); at && k < c && k < 4; ++k, at += 0x70) {
            const DWORD d = *(DWORD*)(at + 0x14), ammo = d ? *(DWORD*)(d + 0xc) : 0; const Stock* s = (const Stock*)*(DWORD*)(at + 0x6c); if (!ammo || !s || !*(BYTE*)(ammo + 0xf1) || !s->salvo) continue; const int kind = *(int*)(ammo + 0xec);
            if (kind == 5 || (kind == 1 && *(float*)(ammo + 0x54) == 40.0f)) { gone = 1 - (float)s->magazine / (float)s->salvo; if (gone < 0) gone = 0; s_[0] = s->rest; s_[1] = s->going; s_[2] = s->magazine; s_[3] = s->total; if (s->total) spent = 1 - (float)(s->rest + s->going + s->magazine) / (float)s->total; if (spent < 0) spent = 0; break; }
        }
        if (gone < 0) continue; if (T_[i].id != id + 1) { T_[i].id = id + 1; T_[i].gone = 0; T_[i].full = false; } if (gone < 0.01f) T_[i].full = true; if (!T_[i].full) gone = 0; /* a new launcher is empty for the game until its first load is in */ const int hundred = (int)(gone * 100 + 0.5f); if (hundred != T_[i].gone) { T_[i].gone = hundred; static int said; if (++said <= 60) Log("rockets: unit %08x, %d of 100 of the salvo gone, %d of 100 of all (%d + %d + %d of %d)\r\n", id, hundred, (int)(spent * 100 + 0.5f), s_[0], s_[1], s_[2], s_[3]); }
        if (const DWORD p = gone > 0.01f || spent > 0.01f ? Of(at_, id) : 0) e_[n_++] = {*(float*)(p + 0x30), *(float*)(p + 0x34), gone, spent};
    }
    EnterCriticalSection(&g_tip_lock); memcpy(g_empty_, e_, n_ * sizeof *e_); g_empties = n_; LeaveCriticalSection(&g_tip_lock);
}
static void TipsStart() {
    DWORD v[4] = {}; if (!Rd(TURRET_VT, v, sizeof v) || v[1] != TURRET_INIT || v[3] != TURRET_RUN) { Log("rockets that disappear off: unexpected game version\r\n"); return; }
    InitializeCriticalSection(&g_tip_lock); g_tips_on = Swap(TURRET_VT + 4, TURRET_INIT, (void*)&TurretInit, "rockets that disappear") && Swap(TURRET_VT + 12, TURRET_RUN, (void*)&TurretRun, "rockets that disappear, pictures");
}
