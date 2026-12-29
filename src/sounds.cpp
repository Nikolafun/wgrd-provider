// The soundpad: plays the files of wgrd_data\sounds. In a battle with others only the number of the sound goes to them, as a line of the game's own chat to everybody ("#wgrd 12 5f3a": number and a sum of the file
// name); their add-on plays its own file and keeps the line out of the chat. The chat is no part of the simulation, so nothing can drift apart. Somebody who is muted stays muted.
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
static void PlayHere(int i) {
    if (i < 0 || i >= g_files || !Start()) return; wchar_t p[MAX_PATH], part[NAME + 24]; wsprintfW(part, L"wgrd_data\\sounds\\%s", g_file[i]); if (!Beside(part, p)) return;
    wchar_t* own = (wchar_t*)HeapAlloc(GetProcessHeap(), 0, (lstrlenW(p) + 1) * sizeof(wchar_t)); if (!own) return; lstrcpyW(own, p); if (!PostThreadMessageW(g_thread, PLAY, 0, (LPARAM)own)) HeapFree(GetProcessHeap(), 0, own); g_last = i; g_last_at = GetTickCount();
}
// --- the others. The chat of a battle: made at 0x13220b2; +8: 0 with others, 1 alone. 0x1359840 sends a text, at 0x1339d88 one arrives (the muted are out by then), also our own.
static volatile DWORD g_chat; static DWORD g_sent; static const DWORD CHAT_NEW = 0x1356630u, CHAT_END_SLOT = 0x1a135c0u, CHAT_END = 0x1326b80u, HEARD = 0x1358ab0u;
static DWORD __fastcall ChatNew(DWORD self) { const DWORD r = ((DWORD (__fastcall*)(DWORD))CHAT_NEW)(self); g_chat = self; return r; }
static DWORD __fastcall ChatEnd(DWORD self, void*, DWORD how) { if (g_chat == self) g_chat = 0; return ((DWORD (__fastcall*)(DWORD, void*, DWORD))CHAT_END)(self, nullptr, how); }
static unsigned Sum(const wchar_t* t) { unsigned h = 5381; for (; *t; ++t) { wchar_t c = *t; if (c < 128) c = (wchar_t)(DWORD)(size_t)CharLowerW((LPWSTR)(size_t)(WORD)c); h = h * 33 + c; } return h & 0xffff; }
static const char MARK[] = "#wgrd ";
static bool Ours(const char* t) { // a line of the add-on? Then it plays, and nobody sees it
    for (int i = 0; MARK[i]; ++i) if (t[i] != MARK[i]) return false; const char* c = t + sizeof MARK - 1; unsigned n = 0, sum = 0; int digits = 0; for (; *c >= '0' && *c <= '9' && digits < 3; ++c, ++digits) n = n * 10 + (*c - '0'); if (!digits || *c != ' ') return false;
    for (++c, digits = 0; digits < 4; ++c, ++digits) { const int v = *c >= '0' && *c <= '9' ? *c - '0' : *c >= 'a' && *c <= 'f' ? *c - 'a' + 10 : -1; if (v < 0) return false; sum = sum * 16 + v; } if (*c) return false;
    static DWORD last; const DWORD now = GetTickCount(); if (g_sent && now - g_sent < 4000) { g_sent = 0; return true; } /* our own one comes back, it was played already */ if (now - last < 400) return true; last = now; if (!g_files) Look();
    int at = -1; for (int i = 0; i < g_files; ++i) if (Sum(g_file[i]) == sum && (at < 0 || i == (int)n)) at = i; static int told; if (++told <= 40) Log("sounds: %s from another player\r\n", at < 0 ? "one we do not have" : g_name[at]); PlayHere(at); return true;
}
static void __fastcall Heard(DWORD self, void*, DWORD a, DWORD who, DWORD scope, DWORD* text) { // the text: a counted std::string, 0xc into its block
    const DWORD o = text ? *text : 0; if (o && *(DWORD*)(o + 0x1c) < 40) { const char* t = *(DWORD*)(o + 0x20) < 16 ? (const char*)(o + 0xc) : *(const char**)(o + 0xc); if (Ours(t)) return; } ((void (__fastcall*)(DWORD, void*, DWORD, DWORD, DWORD, DWORD*))HEARD)(self, nullptr, a, who, scope, text);
}
static bool g_net; static void Tell(int i) {
    const DWORD chat = g_chat; if (!g_net || !chat || *(DWORD*)(chat + 8) != 0) return; static DWORD last; const DWORD now = GetTickCount(); if (now - last < 700) return; last = now; // no flood in the chat of the others
    wchar_t t[32]; wsprintfW(t, L"#wgrd %d %04x", i, Sum(g_file[i])); DWORD line = 0; ((DWORD* (__fastcall*)(DWORD*, void*, const wchar_t*))0x4e6c50u)(&line, nullptr, t); if (!line) return; g_sent = now ? now : 1; ((void (__fastcall*)(DWORD, void*, DWORD, DWORD*))0x1359840u)(chat, nullptr, 0, &line); ((void (__fastcall*)(DWORD*))0x4f92a0u)(&line);
}
static void Play(int i) { PlayHere(i); if (i >= 0 && i < g_files) Tell(i); }
static bool Redirect(DWORD at, DWORD want, void* hook) { BYTE b[5]; DWORD old; if (!Rd(at, b, 5) || b[0] != 0xe8 || at + 5 + *(DWORD*)(b + 1) != want) return false; if (!hook) return true; if (!VirtualProtect((void*)at, 5, PAGE_EXECUTE_READWRITE, &old)) return false; *(DWORD*)(at + 1) = (DWORD)hook - (at + 5); VirtualProtect((void*)at, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)at, 5); return true; }
}
using namespace sounds;
void SoundStart() { DWORD end, old; if (!Redirect(0x13220b2u, CHAT_NEW, nullptr) || !Redirect(0x1339d88u, HEARD, nullptr) || !Rd(CHAT_END_SLOT, &end, 4) || end != CHAT_END) { Log("sounds: only for this computer, the chat of the game is another one\r\n"); return; }
    if (!VirtualProtect((void*)CHAT_END_SLOT, 4, PAGE_EXECUTE_READWRITE, &old)) return; *(DWORD*)CHAT_END_SLOT = (DWORD)&ChatEnd; VirtualProtect((void*)CHAT_END_SLOT, 4, old, &old); g_net = Redirect(0x13220b2u, CHAT_NEW, (void*)&ChatNew) && Redirect(0x1339d88u, HEARD, (void*)&Heard); Log("sounds: the other players hear them, too: %s\r\n", g_net ? "yes" : "no"); }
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
