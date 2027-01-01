#include "common.h"
#include <stdlib.h>
// Looks at the installed files while the game starts and writes the result into the main menu: whether they are the ones of this version, and a code that is
// the same for all players who have the same files. files\check.ps1 of the installer works out the same code. Nothing is changed and nothing is sent.
namespace check {
static const char VERSION[] = "0.98.23"; static volatile LONG g_state; static int g_wrong; static char g_code[16]; // state 0: not there, 1: at work, 2: done
struct Sha { DWORD h[8]; BYTE part[64]; unsigned long long bytes; };
static const DWORD K[64] = {0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
static DWORD R(DWORD v, int n) { return v >> n | v << (32 - n); }
static void Block(Sha& s, const BYTE* p) {
    DWORD w[64], v[8]; for (int i = 0; i < 16; ++i) w[i] = p[4 * i] << 24 | p[4 * i + 1] << 16 | p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; ++i) w[i] = w[i - 16] + (R(w[i - 15], 7) ^ R(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (R(w[i - 2], 17) ^ R(w[i - 2], 19) ^ w[i - 2] >> 10);
    memcpy(v, s.h, 32); for (int i = 0; i < 64; ++i) {
        const DWORD a = v[7] + (R(v[4], 6) ^ R(v[4], 11) ^ R(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i], b = (R(v[0], 2) ^ R(v[0], 13) ^ R(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
        for (int k = 7; k > 0; --k) v[k] = v[k - 1]; v[4] += a; v[0] = a + b;
    }
    for (int i = 0; i < 8; ++i) s.h[i] += v[i];
}
static void Begin(Sha& s) { static const DWORD H[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19}; memcpy(s.h, H, 32); s.bytes = 0; }
static void Add(Sha& s, const BYTE* p, DWORD n) {
    DWORD at = (DWORD)(s.bytes & 63); s.bytes += n; if (at) { const DWORD k = n < 64 - at ? n : 64 - at; memcpy(s.part + at, p, k); p += k; n -= k; if (at + k < 64) return; Block(s, s.part); }
    for (; n >= 64; p += 64, n -= 64) Block(s, p); memcpy(s.part, p, n);
}
static void End(Sha& s, BYTE* out) {
    const unsigned long long bits = s.bytes * 8; BYTE e[72] = {0x80}; const DWORD at = (DWORD)(s.bytes & 63), pad = at < 56 ? 56 - at : 120 - at; for (int i = 0; i < 8; ++i) e[pad + i] = (BYTE)(bits >> (56 - 8 * i));
    Add(s, e, pad + 8); for (int i = 0; i < 32; ++i) out[i] = (BYTE)(s.h[i / 4] >> (24 - 8 * (i % 4)));
}
static void Text(const BYTE* b, int n, char* out, const char* digits) { for (int i = 0; i < n; ++i) { *out++ = digits[b[i] >> 4]; *out++ = digits[b[i] & 15]; } *out = 0; }
static BYTE* g_room; static const DWORD ROOM = 1 << 20;
static void Sum(const wchar_t* path, char* out) { // 64 letters, or nothing if the file is not there
    *out = 0; HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr); if (f == INVALID_HANDLE_VALUE) return;
    Sha s; Begin(s); DWORD n = 0; bool ok; while ((ok = ReadFile(f, g_room, ROOM, &n, nullptr) != 0) && n) Add(s, g_room, n); CloseHandle(f); if (!ok) return; BYTE h[32]; End(s, h); Text(h, 32, out, "0123456789abcdef");
}
struct Line { wchar_t text[330]; }; static Line* g_line; static int g_lines; static const int MOST = 4096;
static void Put(const wchar_t* name, const char* sum) { if (g_lines >= MOST) return; wchar_t* t = g_line[g_lines++].text; int n = 0; for (; name[n] && n < 260; ++n) t[n] = name[n]; t[n++] = ' '; while (*sum) t[n++] = (wchar_t)*sum++; t[n] = 0; }
static void Folder(wchar_t* path, int root, int depth) { // path ends without a backslash
    const int n = lstrlenW(path); if (n > MAX_PATH - 20 || depth > 12) return; WIN32_FIND_DATAW d; lstrcpyW(path + n, L"\\*"); HANDLE h = FindFirstFileW(path, &d); path[n] = 0; if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!lstrcmpW(d.cFileName, L".") || !lstrcmpW(d.cFileName, L"..") || (d.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) || n + 1 + lstrlenW(d.cFileName) >= MAX_PATH - 4) continue;
        path[n] = L'\\'; lstrcpyW(path + n + 1, d.cFileName);
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) Folder(path, root, depth + 1);
        else { char sum[65]; Sum(path, sum); wchar_t name[MAX_PATH]; lstrcpyW(name, path + root); CharLowerW(name); for (wchar_t* c = name; *c; ++c) if (*c == L'\\') *c = L'/'; Put(name, sum); }
        path[n] = 0;
    } while (FindNextFileW(h, &d)); FindClose(h);
}
static int Order(const void* a, const void* b) { const wchar_t *x = (const wchar_t*)a, *y = (const wchar_t*)b; while (*x && *x == *y) { ++x; ++y; } return (int)*x - (int)*y; }
static DWORD WINAPI Work(LPVOID) {
    Sleep(15000); SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN); /* reads 4 GB: the game's own reading goes first, also on a hard disk */ wchar_t p[MAX_PATH]; char sum[65]; static char list[8192]; const DWORD began = GetTickCount();
    if (ReadData(L"wgrd_data\\checksums.txt", list, sizeof list)) {
        char* at = list; while (*at) { char* e = at; while (*e && *e != '\n' && *e != '\r') ++e; const bool last = !*e; *e = 0;
            if (e - at > 66 && at[64] == ' ') { wchar_t name[200]; int i = 0; for (const char* c = at + 66; *c && i < 199; ++c) name[i++] = (wchar_t)(BYTE)*c; name[i] = 0; at[64] = 0; if (!Beside(name, p)) ++g_wrong; else { Sum(p, sum); if (strcmp(sum, at)) { ++g_wrong; Log("check: %s file %s\r\n", *sum ? "wrong" : "missing", at + 66); } } }
            if (last) break; at = e + 1; }
    } else { g_wrong = 1; Log("check: the list of files is missing\r\n"); }
    if (Beside(L"mods\\Actual Wargame", p)) Folder(p, lstrlenW(p) + 1, 0);
    static const wchar_t* const OWN[] = {L"version.dll", L"wgrd_provider.dll", L"wgrd_data\\cargo.txt", L"wgrd_data\\weather.txt"}; static const wchar_t* const NAME[] = {L"game/version.dll", L"game/wgrd_provider.dll", L"game/wgrd_data/cargo.txt", L"game/wgrd_data/weather.txt"};
    for (int i = 0; i < 4; ++i) { *sum = 0; if (Beside(OWN[i], p)) Sum(p, sum); Put(NAME[i], sum); }
    qsort(g_line, g_lines, sizeof(Line), Order); Sha s; Begin(s); for (int i = 0; i < g_lines; ++i) { char u[1000]; const int n = WideCharToMultiByte(CP_UTF8, 0, g_line[i].text, -1, u, sizeof u, nullptr, nullptr); if (i) Add(s, (const BYTE*)"\n", 1); if (n > 1) Add(s, (const BYTE*)u, n - 1); }
    BYTE h[32]; End(s, h); char t[13]; Text(h, 6, t, "0123456789ABCDEF"); wsprintfA(g_code, "%.4s-%.4s-%.4s", t, t + 4, t + 8); Log("check: %d files wrong, code %s, %d files in %d ms\r\n", g_wrong, g_code, g_lines, GetTickCount() - began);
    VirtualFree(g_line, 0, MEM_RELEASE); VirtualFree(g_room, 0, MEM_RELEASE); InterlockedExchange(&g_state, 2); return 0;
}
// ---- letters: five by seven points, drawn with the game's own filled rectangles
static const char ABC[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-:/()+";
static const BYTE FONT[43][7] = {{14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},{30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},{7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},{17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},{30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},{17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},{17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
    {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,6,8,16,31},{31,2,4,2,1,17,14},{2,6,10,18,31,2,2},{31,16,30,1,1,17,14},{6,8,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},{14,17,17,15,1,2,12},{0,0,0,0,0,6,6},{0,0,0,14,0,0,0},{0,6,6,0,6,6,0},{1,1,2,4,8,16,16},{2,4,8,8,8,4,2},{8,4,2,2,2,4,8},{0,4,4,31,4,4,0}};
static DWORD g_painter;
static void Fill(DWORD to, float x0, float y0, float x1, float y1, DWORD color) { const float at[4] = {x0, y0, x1, y1}; const BYTE c[4] = {(BYTE)color, (BYTE)(color >> 8), (BYTE)(color >> 16), (BYTE)(color >> 24)}; ((void (__fastcall*)(DWORD, void*, DWORD, const float*, float, const BYTE*, int))0x10df5b0u)(g_painter, nullptr, to, at, 0.5f, c, -1); }
static void Write(DWORD to, float x, float y, float dot, const char* t, DWORD color) {
    for (; *t; ++t, x += 6 * dot) if (const char* a = *t == ' ' ? nullptr : strchr(ABC, *t)) for (int r = 0; r < 7; ++r) for (int c = 0, b = FONT[a - ABC][r]; c < 5; ++c) if (b >> (4 - c) & 1) { int e = c; while (e < 5 && (b >> (4 - e) & 1)) ++e; Fill(to, x + c * dot, y + r * dot, x + e * dot, y + (r + 1) * dot, color); c = e; }
}
static bool Painter() { // the tool that fills rectangles, found once
    static bool bad; if (g_painter || bad) return g_painter != 0; DWORD name[16], all = *(DWORD*)0x2003af4u; if (!all) return false; ((void* (__fastcall*)(void*, void*, const char*))0x54ec60u)(name, nullptr, "$/UserInterface/UIUniformAntiAliasedDrawer");
    g_painter = ((DWORD (__fastcall*)(DWORD, void*, void*))0x55e4c0u)(all, nullptr, name); ((void (__fastcall*)(void*))0x54fff0u)(name); if (g_painter && *(DWORD*)g_painter == 0x19eae7cu) return true;
    Log("check: no drawing tool (%x)\r\n", g_painter ? *(DWORD*)g_painter : 0); g_painter = 0; bad = true; return false;
}
}
using namespace check;
void Words(DWORD to, float x, float y, float dot, const char* text, DWORD color) { if (!Painter()) return; Write(to, x + dot * 0.5f, y + dot * 0.5f, dot, text, 0xb0000000); Write(to, x, y, dot, text, color); } // our own letters in the window
void Bar(DWORD to, float x0, float y0, float x1, float y1, DWORD color) { if (Painter()) Fill(to, x0, y0, x1, y1, color); }
void CheckDraw(DWORD to, const float* button) { // button: the place of the left menu button in the window
    if (!g_state) return; const float unit = (button[3] - button[1]) / 54, dot = unit * 2 < 1 ? 1 : unit * 2; if (!(unit > 0.2f && unit < 6)) return;
    if (!Painter()) return;
    const DWORD GREEN = 0xff9ccf8a, RED = 0xffff5a46, WHITE = 0xffe6ecdf; char a[48], b[48], c[48]; wsprintfA(a, "ACTUAL WARGAME %s", VERSION); c[0] = 0;
    if (g_state == 1) lstrcpyA(b, "CHECKING FILES..."); else { if (g_wrong) wsprintfA(b, "%d WRONG FILES - RUN INSTALL.BAT", g_wrong); else lstrcpyA(b, "ALL FILES OK"); wsprintfA(c, "CODE %s", g_code); }
    const float x = button[0], line = 10 * dot, y = button[1] - 14 * unit - (c[0] ? 27 : 17) * dot, off = dot * 0.5f; // above the button, nothing behind it but the letters' own shadow
    const struct { const char* t; DWORD color; } row[3] = {{a, GREEN}, {b, g_state == 2 && g_wrong ? RED : WHITE}, {c, GREEN}};
    for (int k = 0; k < 3; ++k) if (row[k].t[0]) { Write(to, x + off, y + k * line + off, dot, row[k].t, 0xb0000000); Write(to, x, y + k * line, dot, row[k].t, row[k].color); }
}
void CheckStart() {
    g_line = (Line*)VirtualAlloc(nullptr, MOST * sizeof(Line), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); g_room = (BYTE*)VirtualAlloc(nullptr, ROOM, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); if (!g_line || !g_room) return;
    g_state = 1; HANDLE h = CreateThread(nullptr, 0, Work, nullptr, 0, nullptr); if (h) CloseHandle(h); else g_state = 0;
}
