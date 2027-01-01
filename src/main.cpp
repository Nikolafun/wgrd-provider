// WGRD provider for Wargame: Red Dragon, game revision 131545. Seven independent features; each one starts only when its
// own data file is present in the wgrd_data folder next to the game.
#include "common.h"
#include <tlhelp32.h>
#define PROVIDER "0.98.24-test"
static HMODULE g_self; static HANDLE g_log = INVALID_HANDLE_VALUE, g_crash_file = INVALID_HANDLE_VALUE; static volatile DWORD g_crash; // the thread that writes about a crash
void Log(const char* f, ...) {
    char b[1024]; va_list a; va_start(a, f); int n = wvsprintfA(b, f, a); va_end(a); DWORD w;
    static DWORD seen[16]; static int at; // the game loads the mod data many times over: say the same thing about it only once in a while
    if (!memcmp(b, "api: ", 5) || !memcmp(b, "command: NDF", 12) || !memcmp(b, "route: ", 7)) { DWORD h = 5381; for (int i = 0; i < n; ++i) h = h * 33 + (BYTE)b[i]; if (memcmp(b, "route: m", 8)) { for (DWORD s : seen) if (s == h) return; seen[at++ & 15] = h; } }
    static LONG size; const LONG had = InterlockedExchangeAdd(&size, n); static const LONG MOST = 10 << 20; // 10 MB, then only crashes
    if (g_log != INVALID_HANDLE_VALUE && (had < MOST || g_crash)) { WriteFile(g_log, b, n, &w, nullptr); if (had < MOST && had + n >= MOST) WriteFile(g_log, "the log is full\r\n", 17, &w, nullptr); }
    if (g_crash && g_crash_file != INVALID_HANDLE_VALUE) WriteFile(g_crash_file, b, n, &w, nullptr);
}
// Which battle is this? Nothing that was remembered in an earlier one may count, or a computer that has played before comes to other results than one that was just started. Every part of the DLL
// that remembers something for the simulation compares this number with the one it saw last and forgets everything when it is another one. It is asked in every step, so the steps never go back unnoticed.
int Battle() {
    static int last, count = 1; static DWORD was; const DWORD world = *(DWORD*)0x201d31cu, clock = *(DWORD*)0x201d318u; if (!world || !clock) return count;
    const int now = *(int*)(clock + 0xd0); if (now < last || world != was) { ++count; extern volatile DWORD g_menu_at; MEMORYSTATUSEX m; m.dwLength = sizeof m; GlobalMemoryStatusEx(&m); Log("battle %d begins, step %d, %d ms after the last picture of the menu; %d MB of memory free in the computer, %d MB of addresses in the game\r\n", count, now, g_menu_at ? (int)(GetTickCount() - g_menu_at) : -1, (int)(m.ullAvailPhys >> 20), (int)(m.ullAvailVirtual >> 20)); } last = now; was = world; return count;
}
bool Rd(DWORD a, void* o, SIZE_T n) { SIZE_T g = 0; return a > 0xFFFF && ReadProcessMemory(GetCurrentProcess(), (void*)a, o, n, &g) && g == n; }
bool Swap(DWORD slot, DWORD want, void* hook, const char* what) {
    DWORD cur = 0, old; if (!Rd(slot, &cur, 4) || cur != want) { Log("%s off: unexpected game version\r\n", what); return false; }
    if (!VirtualProtect((void*)slot, 4, PAGE_READWRITE, &old)) return false;
    *(volatile DWORD*)slot = (DWORD)hook; VirtualProtect((void*)slot, 4, old, &old); Log("%s on\r\n", what); return true;
}
bool Beside(const wchar_t* name, wchar_t* path) { // full path of a file next to the game
    DWORD n = GetModuleFileNameW(g_self, path, MAX_PATH); wchar_t* s = n && n < MAX_PATH ? wcsrchr(path, L'\\') : nullptr;
    if (!s || (s - path) + 1 + lstrlenW(name) >= MAX_PATH) return false;
    lstrcpyW(s + 1, name); return true;
}
int ReadData(const wchar_t* name, char* text, int size) {
    wchar_t p[MAX_PATH]; if (!Beside(name, p)) return 0;
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD n = 0; BOOL ok = ReadFile(f, text, size - 1, &n, nullptr); CloseHandle(f); if (!ok || n >= (DWORD)size - 1) return 0; // too long: refuse
    text[n] = 0; return (int)n;
}
int NextLine(char*& at, char** word, int most) {
    while (*at) {
        int n = 0; bool comment = false, inside = false;
        for (; *at && *at != '\n'; ++at) {
            if (*at == '#') comment = true;
            bool space = comment || *at == ' ' || *at == '\t' || *at == '\r';
            if (space) { *at = 0; inside = false; } else if (!inside) { inside = true; if (n < most) word[n] = at; ++n; }
        }
        if (*at) *at++ = 0;
        if (n) return n;
    }
    return -1;
}
bool Number(const char* w, int& v) {
    bool neg = *w == '-'; if (neg) ++w; if (!*w) return false; long long x = 0;
    for (; *w; ++w) { if (*w < '0' || *w > '9') return false; x = x * 10 + (*w - '0'); if (x > 2147483647) return false; }
    v = (int)(neg ? -x : x); return true;
}
bool Hex(const char* w, BYTE* out, int bytes) {
    for (int i = 0; i < 2 * bytes; ++i) {
        char c = w[i]; int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; if (d < 0) return false;
        out[i / 2] = (BYTE)(i & 1 ? out[i / 2] | d : d << 4);
    }
    return !w[2 * bytes];
}
static void Callers(const DWORD* s, int words, int most) { // return addresses of the game and of this file
    const DWORD low = (DWORD)g_self; int n = 0; for (int i = 0; i < words && n < most; ++i) { const DWORD v = s[i]; const bool own = v > low && v < low + 0x60000; BYTE b[6];
        if (((v > 0x401000 && v < 0x1880000) || own) && Rd(v - 6, b, 6) && (b[1] == 0xe8 || (b[4] == 0xff && (b[5] & 0x38) == 0x10) || (b[3] == 0xff && (b[4] & 0x38) == 0x10) || (b[0] == 0xff && (b[1] & 0x38) == 0x10))) { Log(own ? " dll+%x" : " %x", own ? v - low : v); ++n; } }
}
// When the game stands still for ten seconds, the log gets what every thread is doing and who holds our locks. It only looks: each thread is stopped for the moment of the copy.
static struct { CRITICAL_SECTION* lock; const char* name; } g_watched[8]; static int g_watching; static volatile DWORD g_beat[2], g_who[2];
void Watched(CRITICAL_SECTION* lock, const char* name) { if (g_watching < 8) g_watched[g_watching++] = {lock, name}; }
// Small stutters in the menus: a picture that comes more than 70 ms after the one before gets a line, with the time that our own parts took of it and how long ago the mouse was pressed.
static long long g_spent[4]; static DWORD g_pressed; static double Ms(long long t) { static long long f; if (!f) QueryPerformanceFrequency((LARGE_INTEGER*)&f); return t * 1000.0 / f; }
Spent::Spent(int w) : what(w) { QueryPerformanceCounter((LARGE_INTEGER*)&from); }
Spent::~Spent() { long long now; QueryPerformanceCounter((LARGE_INTEGER*)&now); g_spent[what] += now - from; }
volatile DWORD g_menu_at; // when the menu was drawn last
void Frame(const char* where) { // on the thread that draws the menu
    g_menu_at = GetTickCount();
    static long long last; static bool down; static int said; long long now; QueryPerformanceCounter((LARGE_INTEGER*)&now); const double gap = Ms(now - last); if (gap < 2) return; const bool d = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    if (last && gap > 70 && gap < 5000 && said < 150) { ++said; Log("stutter: %d ms in the %s, click %d ms ago; of this films %d, boxes %d, list %d, cards %d ms\r\n", (int)gap, where, g_pressed ? GetTickCount() - g_pressed : -1, (int)Ms(g_spent[0]), (int)Ms(g_spent[1]), (int)Ms(g_spent[2]), (int)Ms(g_spent[3])); }
    // How many pictures a second, and how much of each is ours: one line a minute, with the slowest one in a hundred.
    { static double sum, own; static int n, slow[26]; static const char* at; if (at != where) { at = where; sum = own = 0; n = 0; memset(slow, 0, sizeof slow); }
      if (last && gap < 500) { sum += gap; for (auto& s : g_spent) own += Ms(s); ++n; ++slow[gap >= 100 ? 25 : (int)(gap / 4)]; if (sum > 60000) { int k = 25, over = 0; while (k > 0 && (over += slow[k]) * 100 < n) --k; Log("pictures in the %s: %d a second, slowest hundredth %d ms, our part %d of %d hundredths of a ms\r\n", where, (int)(n * 1000 / sum + .5), (k + 1) * 4, (int)(own * 100 / n), (int)(sum * 100 / n)); sum = own = 0; n = 0; memset(slow, 0, sizeof slow); } } }
    if (d && !down) g_pressed = GetTickCount(); down = d; last = now; for (auto& s : g_spent) s = 0;
}
void Beat(int who) { g_beat[who] = GetTickCount(); g_who[who] = GetCurrentThreadId(); }
static BOOL CALLBACK Mine(HWND w, LPARAM to) { DWORD pid = 0; GetWindowThreadProcessId(w, &pid); if (pid != GetCurrentProcessId() || !IsWindowVisible(w)) return TRUE; *(HWND*)to = w; return FALSE; }
static void Report(DWORD still) {
    const DWORD now = GetTickCount(); Log("FREEZE: the game has not answered for %d s, last simulation step %d ms ago (thread %d), last picture %d ms ago (thread %d)\r\n", still / 1000, g_beat[0] ? now - g_beat[0] : 0, g_who[0], g_beat[1] ? now - g_beat[1] : 0, g_who[1]);
    for (int i = 0; i < g_watching; ++i) if (const DWORD t = (DWORD)g_watched[i].lock->OwningThread) Log("  lock %s is held by thread %d\r\n", g_watched[i].name, t);
    const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); if (all == INVALID_HANDLE_VALUE) return; THREADENTRY32 e; e.dwSize = sizeof e; static DWORD stack[0x600]; int shown = 0;
    for (BOOL ok = Thread32First(all, &e); ok && shown < 80; ok = Thread32Next(all, &e)) {
        if (e.th32OwnerProcessID != GetCurrentProcessId() || e.th32ThreadID == GetCurrentThreadId()) continue; const HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, e.th32ThreadID); if (!t) continue;
        CONTEXT c = {}; c.ContextFlags = CONTEXT_CONTROL; SIZE_T got = 0; bool have = false; if (SuspendThread(t) != (DWORD)-1) { have = GetThreadContext(t, &c); for (SIZE_T n = sizeof stack; have && n >= 256 && !got; n /= 2) if (Rd(c.Esp, stack, n)) got = n; ResumeThread(t); } CloseHandle(t);
        if (have) { ++shown; Log("  thread %d at %x:", e.th32ThreadID, c.Eip); Callers(stack, (int)(got / 4), 24); Log("\r\n"); }
    }
    CloseHandle(all);
}
// Is the memory of the game still sound? Damage shows only when a damaged piece is used, often minutes later. So all heaps are looked through every half minute, and the parts of the extension that touch
// the game's memory count themselves: when a check fails, the log names those that ran since the last good one.
static const char* const MARK[8] = {"lines of sight", "ruins", "town block", "weapon name", "rockets", "outline", "fires", "models"}; static volatile LONG g_mark[8];
void Mark(int what) { InterlockedIncrement(&g_mark[what & 7]); }
// The game gives up when it gets no memory. How much was asked for, and what was left then? (0x528b20 is the game's own "no memory", it does not come back.)
static void Room(const char* what, DWORD size) {
    MEMORYSTATUSEX m; m.dwLength = sizeof m; GlobalMemoryStatusEx(&m); DWORD largest = 0; MEMORY_BASIC_INFORMATION b; for (DWORD at = 0x10000; VirtualQuery((void*)at, &b, sizeof b) == sizeof b; ) { if (b.State == MEM_FREE && b.RegionSize > largest) largest = (DWORD)b.RegionSize; const DWORD next = (DWORD)b.BaseAddress + (DWORD)b.RegionSize; if (next <= at) break; at = next; }
    Log("%s%u: address space %d MB free of %d, largest piece %d MB; whole computer: %d MB of memory free, %d MB may still be promised (page file)\r\n", what, size, (int)(m.ullAvailVirtual >> 20), (int)(m.ullTotalVirtual >> 20), largest >> 20, (int)(m.ullAvailPhys >> 20), (int)(m.ullAvailPageFile >> 20));
}
static void __cdecl NoRoom(DWORD size) { Room("NO MEMORY for bytes: ", size); ((void (__cdecl*)(DWORD))0x528b20u)(size); }
static DWORD WINAPI Memory(LPVOID) { // only counts. No HeapValidate here: a heap can be given back while it is looked at, that crashed (0.69.10), and the whole game waits for memory as long as it looks
    int times = 0; for (Sleep(20000);; Sleep(120000)) { const DWORD clock = *(DWORD*)0x201d318u; int step = -1; if (!clock || !Rd(clock + 0xd0, &step, 4)) continue; if (++times <= 40) Room("memory at step ", step); }
}
static DWORD WINAPI Watch(LPVOID) {
    DWORD since = 0, stood = 0; int said = 0, stands = 0; bool told = false;
    for (;; Sleep(1000)) { HWND w = nullptr;
        // The window can answer while the battle stands still: 0.82.0 stopped in step 16 of a battle and nothing was in the log. A break of the player looks the same from here, so this is only told a few times.
        const DWORD beat = g_beat[0]; if (beat && beat != stood && GetTickCount() - beat > 8000 && *(DWORD*)0x201d318u && stands < 8) { stood = beat; ++stands; Log("STANDS: no simulation step for 8 s (a break, or it hangs)\r\n"); Report(GetTickCount() - beat); }
        EnumWindows(Mine, (LPARAM)&w); const bool hung = w && IsHungAppWindow(w); const DWORD now = GetTickCount();
        if (!hung) { if (told) Log("FREEZE: over after %d s\r\n", (now - since) / 1000); since = now; told = false; } else if (!told && now - since > 5000 && said < 6) { told = true; ++said; Report(now - since); Sleep(3000); Report(GetTickCount() - since); } } // twice: a thread that runs in a circle is at another place then
}
// Short standstills: when the window does not answer for 0.6 s, the log gets where its thread is, every 0.4 s until it answers again.
static void Where(DWORD thread) {
    static DWORD stack[0x400]; const HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, thread); if (!t) return; CONTEXT c = {}; c.ContextFlags = CONTEXT_CONTROL; SIZE_T got = 0; bool have = false;
    if (SuspendThread(t) != (DWORD)-1) { have = GetThreadContext(t, &c); for (SIZE_T n = sizeof stack; have && n >= 256 && !got; n /= 2) if (Rd(c.Esp, stack, n)) got = n; ResumeThread(t); } CloseHandle(t);
    if (have) { Log("  at %x:", c.Eip); Callers(stack, (int)(got / 4), 16); Log("\r\n"); }
}
static DWORD WINAPI Short(LPVOID) {
    const DWORD start = GetTickCount(); int said = 0; for (;; Sleep(150)) {
        HWND w = nullptr; EnumWindows(Mine, (LPARAM)&w); if (!w) continue; DWORD_PTR r; const DWORD from = GetTickCount(), thread = GetWindowThreadProcessId(w, nullptr); if (SendMessageTimeoutW(w, WM_NULL, 0, 0, SMTO_NORMAL, 600, &r)) continue;
        if (!IsWindow(w) || ++said > 60) continue; Log("standstill at %d s, %s\r\n", (from - start) / 1000, g_beat[1] && from - g_beat[1] < 3000 ? "in a battle" : "in the menu or loading"); int k = 0;
        do if (k++ < 8) Where(thread); while (!SendMessageTimeoutW(w, WM_NULL, 0, 0, SMTO_NORMAL, 400, &r) && IsWindow(w)); Log("standstill over after %d ms\r\n", GetTickCount() - from);
    }
}
// When the game crashes, the log gets the place: code address, the address it could not use, registers and the callers on the stack.
static LONG CALLBACK Crash(EXCEPTION_POINTERS* e) {
    static LONG said; const EXCEPTION_RECORD* r = e->ExceptionRecord; const CONTEXT* c = e->ContextRecord;
    if (r->ExceptionCode == 0xE06D7363) { static LONG thrown; if (InterlockedIncrement(&thrown) <= 6) { static DWORD stack[0x400]; SIZE_T got = 0; for (SIZE_T n = sizeof stack; n >= 256 && !got; n /= 2) if (Rd(c->Esp, stack, n)) got = n; Log("the game throws an error (C++), thread %d:", GetCurrentThreadId()); Callers(stack, (int)(got / 4), 24); Log("\r\n"); } return EXCEPTION_CONTINUE_SEARCH; }
    if (r->ExceptionCode != 0xC0000005 && r->ExceptionCode != 0xC0000094 && r->ExceptionCode != 0xC00000FD && r->ExceptionCode != 0xC0000374 && r->ExceptionCode != 0xC0000409 && r->ExceptionCode != 0xC000001D && r->ExceptionCode != 0x80000003) return EXCEPTION_CONTINUE_SEARCH;
    if (InterlockedIncrement(&said) > 12) return EXCEPTION_CONTINUE_SEARCH;
    char name[MAX_PATH] = "?"; HMODULE m = nullptr; g_crash = GetCurrentThreadId(); // a crash is also kept in wgrd_crash.log, which no later start overwrites
    if (g_crash_file == INVALID_HANDLE_VALUE) { wchar_t p[MAX_PATH]; if (Beside(L"wgrd_crash.log", p)) g_crash_file = CreateFileW(p, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr); SYSTEMTIME t; GetLocalTime(&t); Log("---- %d-%02d-%02d %02d:%02d, provider " PROVIDER ", step %d\r\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, *(DWORD*)0x201d318u ? *(int*)(*(DWORD*)0x201d318u + 0xd0) : -1); }
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)c->Eip, &m) && m) GetModuleFileNameA(m, name, sizeof name);
    const char* s = strrchr(name, '\\'); Log("CRASH %x at %x (%s+%x) touching %x, thread %d\r\n", r->ExceptionCode, c->Eip, s ? s + 1 : name, c->Eip - (DWORD)m, r->NumberParameters > 1 ? (DWORD)r->ExceptionInformation[1] : 0, GetCurrentThreadId());
    Log("  ax %x bx %x cx %x dx %x si %x di %x bp %x sp %x\r\n  from", c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Ebp, c->Esp);
    static DWORD stack[0x600]; SIZE_T got = 0; for (SIZE_T n = sizeof stack; n >= 256 && !got; n /= 2) if (Rd(c->Esp, stack, n)) got = n; Callers(stack, (int)(got / 4), 40);
    Log("\r\n"); g_crash = 0; return EXCEPTION_CONTINUE_SEARCH;
}
// The game keeps everything that is drawn in a tree of boxes. A thing that does not fit gets a bigger root, twice the size, again and again until it fits. A box that is not a number never fits: the game
// then makes roots until all memory is gone (some seconds of standstill, then its own error window). Seen in 0.69.7 and, after this check was taken out in 0.70.0, again in 0.72.15 when four planes unloaded.
// So the box is looked at first, and the log names the thing it belongs to. 0x7f7770: the box is two times four numbers, low and high corner; 0x7f5bd0: the same for the first thing in an empty tree.
// Only the picture: nothing in the simulation reads these boxes, so the computers of a multiplayer game may differ here.
static const DWORD PLACE_IN_TREE = 0x7f7770u, PLACE_IN_CALL = 0x7f6a4du, FIRST_IN_TREE = 0x7f5bd0u, FIRST_IN_CALL = 0x7f69abu; static bool Sane(float v) { return v > -1e9f && v < 1e9f; } // false for what is not a number, too
static bool ClassOf(DWORD o, char (&name)[64]) { DWORD vt = 0, col = 0, td = 0; if ((o & 3) || o < 0x10000 || !Rd(o, &vt, 4) || vt < 0x1880000u || vt > 0x1d00000u || !Rd(vt - 4, &col, 4) || !Rd(col + 12, &td, 4) || !Rd(td + 8, name, 63)) return false; name[63] = 0; return name[0] == '.' && name[1] == '?' && name[2] == 'A'; }
static void Things(const DWORD* s, int words) { // the kinds of objects on the stack, and what the first of them point to
    static DWORD seen[24]; int n = 0; char name[64]; auto one = [&](DWORD o, const char* before) { for (int k = 0; k < n; ++k) if (seen[k] == o) return false; if (n >= 24 || !ClassOf(o, name)) return false; seen[n++] = o; Log("%s%s %x", before, name + 4, o); return true; };
    for (int i = 0; i < words && n < 10; ++i) one(s[i], i ? ", " : " "); const int first = n; for (int k = 0; k < first && k < 4; ++k) { DWORD in[64]; if (!Rd(seen[k], in, sizeof in)) continue; for (int i = 1; i < 64; ++i) one(in[i], k || i ? "; " : ""); }
}
static void Repair(float* box) {
    bool good = true; for (int i = 0; i < 3; ++i) good = good && Sane(box[i]) && Sane(box[4 + i]) && box[i] <= box[4 + i]; if (good) return;
    static LONG said, busy; if (said < 12 && !InterlockedExchange(&busy, 1)) { InterlockedIncrement(&said); DWORD v[8]; memcpy(v, box, 32); static DWORD stack[0x200]; SIZE_T got = 0; for (SIZE_T n = sizeof stack; n >= 256 && !got; n /= 2) if (Rd((DWORD)&v, stack, n)) got = n;
        Log("BROKEN BOX %x %x %x to %x %x %x, step %d, from", v[0], v[1], v[2], v[4], v[5], v[6], *(DWORD*)0x201d318u ? *(int*)(*(DWORD*)0x201d318u + 0xd0) : -1); Callers(stack, (int)(got / 4), 40); Log("\r\n  things:"); Things(stack, (int)(got / 4)); Log("\r\n"); InterlockedExchange(&busy, 0); }
    for (int i = 0; i < 3; ++i) { float low = box[i], high = box[4 + i]; if (!Sane(low)) low = Sane(high) ? high : 0; if (!Sane(high) || high < low) high = low; box[i] = low; box[4 + i] = high + 1; } box[3] = box[7] = 1;
}
static DWORD __fastcall InTree(DWORD tree, void* edx, float* box, DWORD b, DWORD grow, DWORD from) { Repair(box); return ((DWORD (__fastcall*)(DWORD, void*, float*, DWORD, DWORD, DWORD))PLACE_IN_TREE)(tree, edx, box, b, grow, from); }
static DWORD __fastcall FirstInTree(DWORD tree, void* edx, float* box) { Repair(box); return ((DWORD (__fastcall*)(DWORD, void*, float*))FIRST_IN_TREE)(tree, edx, box); }
extern "C" __declspec(dllexport) int __cdecl WgrdProviderInitV1(const void* runtime) {
    wchar_t p[MAX_PATH]; if (!Beside(L"wgrd_provider.log", p)) return 1;
    { wchar_t old[MAX_PATH]; if (Beside(L"wgrd_provider.previous.log", old)) MoveFileExW(p, old, MOVEFILE_REPLACE_EXISTING); }
    g_log = CreateFileW(p, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr);
    Log("provider " PROVIDER " loaded\r\n"); Profile(); /* before the game reads it */ AddVectoredExceptionHandler(1, Crash); if (const HANDLE h = CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr)) CloseHandle(h); if (const HANDLE h = CreateThread(nullptr, 0, Short, nullptr, 0, nullptr)) CloseHandle(h); { const bool one = SwapCall(PLACE_IN_CALL, PLACE_IN_TREE, (void*)&InTree), two = SwapCall(FIRST_IN_CALL, FIRST_IN_TREE, (void*)&FirstInTree); Log("broken boxes %s\r\n", one && two ? "caught" : "not caught: unexpected game version"); } Log("no-memory reports %s\r\n", SwapCall(0x52af9au, 0x528b20u, (void*)&NoRoom) ? "on" : "off"); if (const HANDLE h = CreateThread(nullptr, 0, Memory, nullptr, 0, nullptr)) CloseHandle(h); SchemaStart(runtime); bool a = LoadoutsStart(), b = AirfieldStart(), c = ShowroomStart(), d = CargoStart(), e = CommandStart(), s = (SoundStart(), SpecsStart()), m = MenuStart(), t = WeatherStart(); AfarStart(); CardStart(); CheckStart();
    Log("loadouts %s, airfield %s, showroom %s, cargo %s, command %s, deck specs %s, menu %s, weather %s\r\n", a ? "on" : "off", b ? "on" : "off", c ? "on" : "off", d ? "on" : "off", e ? "on" : "off", s ? "on" : "off", m ? "on" : "off", t ? "on" : "off"); return 0;
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID) { if (r == DLL_PROCESS_ATTACH) { g_self = h; DisableThreadLibraryCalls(h); } return TRUE; }
