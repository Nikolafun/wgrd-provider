// The soundpad: plays the files of wgrd_data\sounds on this computer. Nothing of it reaches the battle or the other players, so it cannot drift apart.
// Ctrl+Alt+S opens and closes the list, Ctrl+Alt+D plays the first file at once. While the list is open its keys do not reach the game.
// Windows' own player does the work (mciSendString). It keeps every sound with the thread that opened it, so one thread of ours opens, plays and closes them all, and the game never waits for a file.
#include "common.h"
namespace sounds {
static const int MOST = 90, PAGE = 10, VOICES = 8, NAME = 100, SHOWN = 26; static const UINT PLAY = WM_APP + 1, STOP = WM_APP + 2, VOLUME = WM_APP + 3;
static wchar_t g_file[MOST][NAME]; static char g_name[MOST][SHOWN + 1]; static int g_files, g_page, g_volume = 80, g_last = -1; static bool g_open; static DWORD g_thread, g_last_at; static HWND g_window;
typedef DWORD (WINAPI *SendFn)(const wchar_t*, wchar_t*, UINT, HWND); static SendFn g_send;
static DWORD Send(const wchar_t* t) { return g_send(t, nullptr, 0, nullptr); }
static DWORD WINAPI Player(LPVOID ready) {
    MSG m; PeekMessageW(&m, nullptr, WM_USER, WM_USER, PM_NOREMOVE); SetEvent((HANDLE)ready); // from here on it can be sent messages
    static bool used[VOICES]; static wchar_t c[MAX_PATH + 80]; int next = 0, volume = 80, told = 0;
    for (;;) {
        bool any = false; for (bool u : used) any |= u;
        if (MsgWaitForMultipleObjects(0, nullptr, FALSE, any ? 1000 : INFINITE, QS_ALLINPUT) == WAIT_TIMEOUT) { // close what has ended, or its file stays open
            for (int i = 0; i < VOICES; ++i) if (used[i]) { wchar_t mode[32] = L""; wsprintfW(c, L"status wgrd%d mode", i); if (g_send(c, mode, 32, nullptr) || lstrcmpiW(mode, L"playing")) { wsprintfW(c, L"close wgrd%d", i); Send(c); used[i] = false; } }
            continue;
        }
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            if (m.hwnd) { TranslateMessage(&m); DispatchMessageW(&m); continue; } // the player's own windows
            if (m.message == STOP) for (int i = 0; i < VOICES; ++i) if (used[i]) { wsprintfW(c, L"close wgrd%d", i); Send(c); used[i] = false; }
            if (m.message == VOLUME) { volume = (int)m.wParam; for (int i = 0; i < VOICES; ++i) if (used[i]) { wsprintfW(c, L"setaudio wgrd%d volume to %d", i, volume * 10); Send(c); } }
            if (m.message != PLAY) continue;
            wchar_t* path = (wchar_t*)m.lParam; int v = next; for (int i = 0; i < VOICES; ++i) if (!used[(next + i) % VOICES]) { v = (next + i) % VOICES; break; } next = (v + 1) % VOICES; // all busy: the oldest one ends
            if (used[v]) { wsprintfW(c, L"close wgrd%d", v); Send(c); used[v] = false; }
            wsprintfW(c, L"open \"%s\" type mpegvideo alias wgrd%d", path, v); DWORD e = Send(c); if (!e) { used[v] = true; wsprintfW(c, L"setaudio wgrd%d volume to %d", v, volume * 10); Send(c); wsprintfW(c, L"play wgrd%d from 0", v); e = Send(c); }
            if (++told <= 40) Log("sounds: played, answer %d\r\n", (int)e); HeapFree(GetProcessHeap(), 0, path);
        }
    }
}
static bool Start() {
    static bool tried; if (g_thread || tried) return g_thread != 0; tried = true; const HMODULE h = LoadLibraryW(L"winmm.dll"); g_send = h ? (SendFn)(void*)GetProcAddress(h, "mciSendStringW") : nullptr; if (!g_send) { Log("sounds: no player\r\n"); return false; }
    const HANDLE ready = CreateEventW(nullptr, FALSE, FALSE, nullptr); if (!ready) return false; DWORD id; const HANDLE t = CreateThread(nullptr, 0, Player, ready, 0, &id); if (t) { WaitForSingleObject(ready, 2000); CloseHandle(t); g_thread = id; } CloseHandle(ready); return g_thread != 0;
}
static void Letters(const wchar_t* file, char* to) { // our letters are A-Z and digits: Russian names are written the Latin way, a number in front only sorts the list
    static const char* const RU[32] = {"A","B","V","G","D","E","ZH","Z","I","Y","K","L","M","N","O","P","R","S","T","U","F","H","TS","CH","SH","SCH","","Y","","E","YU","YA"};
    const wchar_t* s = file; while (*s >= '0' && *s <= '9') ++s; if (s == file || (*s != ' ' && *s != '_' && *s != '-')) s = file; else ++s; const wchar_t* end = s; for (const wchar_t* c = s; *c; ++c) if (*c == '.') end = c; int n = 0;
    for (; s < end; ++s) { wchar_t c = *s; char one[2] = {0, 0}; const char* add = one; if (c >= 0x430 && c <= 0x44f) c -= 32; if (c >= 0x410 && c <= 0x42f) add = RU[c - 0x410]; else if (c == 0x401 || c == 0x451) add = "E"; else if (c >= 'a' && c <= 'z') one[0] = (char)(c - 32); else if (c == '_') one[0] = ' '; else if (c > 0 && c < 128) one[0] = (char)c; for (; *add && n < SHOWN; ++add) to[n++] = *add; } to[n] = 0;
}
static void Look() { // anew whenever the list is opened, so a new file needs no restart
    g_files = 0; wchar_t p[MAX_PATH]; if (!Beside(L"wgrd_data\\sounds\\*", p)) return; WIN32_FIND_DATAW d; const HANDLE h = FindFirstFileW(p, &d); if (h == INVALID_HANDLE_VALUE) return;
    do { const int n = lstrlenW(d.cFileName); if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY || n < 5 || n >= NAME || g_files == MOST) continue; const wchar_t* e = d.cFileName + n - 4; if (lstrcmpiW(e, L".mp3") && lstrcmpiW(e, L".wav") && lstrcmpiW(e, L".wma")) continue;
        int at = g_files++; while (at > 0 && lstrcmpiW(g_file[at - 1], d.cFileName) > 0) { lstrcpyW(g_file[at], g_file[at - 1]); --at; } lstrcpyW(g_file[at], d.cFileName);
    } while (FindNextFileW(h, &d)); FindClose(h); for (int i = 0; i < g_files; ++i) Letters(g_file[i], g_name[i]); if (g_page * PAGE >= g_files) g_page = 0;
}
static void Play(int i) {
    if (i < 0 || i >= g_files || !Start()) return; wchar_t p[MAX_PATH], part[NAME + 24]; wsprintfW(part, L"wgrd_data\\sounds\\%s", g_file[i]); if (!Beside(part, p)) return;
    wchar_t* own = (wchar_t*)HeapAlloc(GetProcessHeap(), 0, (lstrlenW(p) + 1) * sizeof(wchar_t)); if (!own) return; lstrcpyW(own, p); if (!PostThreadMessageW(g_thread, PLAY, 0, (LPARAM)own)) HeapFree(GetProcessHeap(), 0, own); g_last = i; g_last_at = GetTickCount();
}
}
using namespace sounds;
bool SoundKey(const MSG& m) { // interface thread; true: the key was ours
    if (m.message != WM_KEYDOWN && m.message != WM_SYSKEYDOWN) return false; const int k = (int)m.wParam; const bool held = m.lParam & 1 << 30, ctrl = GetKeyState(VK_CONTROL) < 0, alt = GetKeyState(VK_MENU) < 0;
    if (ctrl && alt && (k == 'S' || k == 'D')) { if (held) return true; g_window = m.hwnd; if (k == 'S') { g_open = !g_open; if (g_open) Look(); } else { if (!g_open) Look(); Play(0); } Log("sounds: %s, %d files\r\n", k == 'D' ? "the first one" : g_open ? "open" : "closed", g_files); return true; }
    if (!g_open || ctrl || alt) return false;
    int digit = k >= '0' && k <= '9' ? k - '0' : k >= VK_NUMPAD0 && k <= VK_NUMPAD9 ? k - VK_NUMPAD0 : -1; if (digit >= 0) { if (!held) Play(g_page * PAGE + (digit + 9) % 10); return true; }
    const int pages = g_files ? (g_files + PAGE - 1) / PAGE : 1;
    if (k == VK_NEXT) { g_page = (g_page + 1) % pages; return true; } if (k == VK_PRIOR) { g_page = (g_page + pages - 1) % pages; return true; }
    if (k == VK_BACK) { if (g_thread && !held) PostThreadMessageW(g_thread, STOP, 0, 0); return true; } if (k == VK_ESCAPE) { g_open = false; return true; }
    const int way = k == VK_ADD || k == VK_OEM_PLUS ? 10 : k == VK_SUBTRACT || k == VK_OEM_MINUS ? -10 : 0; if (!way) return false;
    g_volume += way; if (g_volume > 100) g_volume = 100; if (g_volume < 0) g_volume = 0; if (Start()) PostThreadMessageW(g_thread, VOLUME, g_volume, 0); return true;
}
void SoundDraw(DWORD to) { // once in every picture of the main menu and of a battle
    if (!g_open) return; RECT r; if (!g_window || !GetClientRect(g_window, &r) || r.bottom < 200) return; float dot = (float)(int)(r.bottom / 540.0f + 0.25f); if (dot < 1) dot = 1;
    const float line = 11 * dot, wide = (SHOWN + 5) * 6 * dot, x = 14 * dot, high = line * (PAGE + 3.6f), y = (float)(int)((r.bottom - high) / 2); const DWORD GREEN = 0xff9ccf8a, WHITE = 0xffe6ecdf, LIT = 0xffffa845, DIM = 0xff8d978a; char t[80];
    Bar(to, x - 6 * dot, y - 6 * dot, x + wide, y + high, 0xd0101612); const int pages = g_files ? (g_files + PAGE - 1) / PAGE : 1; wsprintfA(t, "SOUNDPAD %d/%d   VOLUME %d", g_page + 1, pages, g_volume); Words(to, x, y, dot, t, GREEN);
    if (!g_files) { Words(to, x, y + line * 2, dot, "PUT MP3 FILES INTO", WHITE); Words(to, x, y + line * 3, dot, "WGRD DATA / SOUNDS", WHITE); }
    for (int i = 0; i < PAGE; ++i) { const int f = g_page * PAGE + i; if (f >= g_files) break; wsprintfA(t, "%d  %s", (i + 1) % 10, g_name[f]); Words(to, x, y + line * (i + 1.4f), dot, t, f == g_last && GetTickCount() - g_last_at < 500 ? LIT : WHITE); }
    Words(to, x, y + line * (PAGE + 1.7f), dot, "BACKSPACE: STOP  +/-: VOLUME", DIM); Words(to, x, y + line * (PAGE + 2.7f), dot, "PAGE UP/DOWN  ESC: CLOSE", DIM);
}
