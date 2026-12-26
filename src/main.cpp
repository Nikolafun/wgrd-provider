// WGRD provider for Wargame: Red Dragon, game revision 131545. Seven independent features; each one starts only when its
// own data file is present in the wgrd_data folder next to the game.
#include "common.h"
static HMODULE g_self; static HANDLE g_log = INVALID_HANDLE_VALUE;
void Log(const char* f, ...) {
    char b[1024]; va_list a; va_start(a, f); int n = wvsprintfA(b, f, a); va_end(a); DWORD w;
    static DWORD seen[16]; static int at; // the game loads the mod data many times over: say the same thing about it only once in a while
    if (!memcmp(b, "api: ", 5) || !memcmp(b, "command: NDF", 12) || !memcmp(b, "route: ", 7)) { DWORD h = 5381; for (int i = 0; i < n; ++i) h = h * 33 + (BYTE)b[i]; if (memcmp(b, "route: m", 8)) { for (DWORD s : seen) if (s == h) return; seen[at++ & 15] = h; } }
    if (g_log != INVALID_HANDLE_VALUE) WriteFile(g_log, b, n, &w, nullptr);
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
// When the game crashes, the log gets the place: code address, the address it could not use, registers and the callers on the stack.
static LONG CALLBACK Crash(EXCEPTION_POINTERS* e) {
    static LONG said; const EXCEPTION_RECORD* r = e->ExceptionRecord; const CONTEXT* c = e->ContextRecord;
    if (r->ExceptionCode != 0xC0000005 && r->ExceptionCode != 0xC0000094 && r->ExceptionCode != 0xC00000FD && r->ExceptionCode != 0xC0000374 && r->ExceptionCode != 0xC0000409 && r->ExceptionCode != 0xC000001D && r->ExceptionCode != 0x80000003) return EXCEPTION_CONTINUE_SEARCH;
    if (InterlockedIncrement(&said) > 12) return EXCEPTION_CONTINUE_SEARCH;
    char name[MAX_PATH] = "?"; HMODULE m = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)c->Eip, &m) && m) GetModuleFileNameA(m, name, sizeof name);
    const char* s = strrchr(name, '\\'); Log("CRASH %x at %x (%s+%x) touching %x, thread %d\r\n", r->ExceptionCode, c->Eip, s ? s + 1 : name, c->Eip - (DWORD)m, r->NumberParameters > 1 ? (DWORD)r->ExceptionInformation[1] : 0, GetCurrentThreadId());
    Log("  ax %x bx %x cx %x dx %x si %x di %x bp %x sp %x\r\n  from", c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Ebp, c->Esp);
    int n = 0; DWORD low = (DWORD)g_self; for (DWORD a = c->Esp; a < c->Esp + 0x1800 && n < 40; a += 4) {
        DWORD v; if (!Rd(a, &v, 4)) break; BYTE b[6];
        if (((v > 0x401000 && v < 0x1880000) || (v > low && v < low + 0x40000)) && Rd(v - 6, b, 6) && (b[1] == 0xe8 || (b[4] == 0xff && (b[5] & 0x38) == 0x10) || (b[3] == 0xff && (b[4] & 0x38) == 0x10) || (b[0] == 0xff && (b[1] & 0x38) == 0x10))) { Log(v > low && v < low + 0x40000 ? " dll+%x" : " %x", v > low && v < low + 0x40000 ? v - low : v); ++n; }
    }
    Log("\r\n"); return EXCEPTION_CONTINUE_SEARCH;
}
extern "C" __declspec(dllexport) int __cdecl WgrdProviderInitV1(const void* runtime) {
    wchar_t p[MAX_PATH]; if (!Beside(L"wgrd_provider.log", p)) return 1;
    g_log = CreateFileW(p, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr);
    Log("provider 1.31.0-test loaded\r\n"); AddVectoredExceptionHandler(1, Crash); SchemaStart(runtime); bool a = LoadoutsStart(), b = AirfieldStart(), c = ShowroomStart(), d = CargoStart(), e = CommandStart(), s = SpecsStart(), m = MenuStart(), t = WeatherStart(); CheckStart();
    Log("loadouts %s, airfield %s, showroom %s, cargo %s, command %s, deck specs %s, menu %s, weather %s\r\n", a ? "on" : "off", b ? "on" : "off", c ? "on" : "off", d ? "on" : "off", e ? "on" : "off", s ? "on" : "off", m ? "on" : "off", t ? "on" : "off"); return 0;
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID) { if (r == DLL_PROCESS_ATTACH) { g_self = h; DisableThreadLibraryCalls(h); } return TRUE; }
