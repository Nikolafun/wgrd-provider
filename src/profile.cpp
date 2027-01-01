#include "common.h"
// One profile per mod. Decks are stored as places in the list of units, so the decks of one mod make the game crash at its start with another one. Before the game reads its profile, this compares the
// mods in mods\load_order.txt with those of the last start. If they are others, the profile is put away for the old ones and the one of the new ones is brought back; a mod that had none yet starts clean.
// Nothing happens without the installer's note (profile_backup\where.txt). A profile is only replaced after its copy was read back and is the same. Mods that only bring maps do not count.
namespace profile {
static bool Same(const wchar_t* a, const wchar_t* b) {
    HANDLE f = CreateFileW(a, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr), g = CreateFileW(b, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); bool ok = f != INVALID_HANDLE_VALUE && g != INVALID_HANDLE_VALUE;
    static BYTE x[4096], y[4096]; DWORD n = 1, m = 0; while (ok && n) ok = ReadFile(f, x, sizeof x, &n, nullptr) && ReadFile(g, y, sizeof y, &m, nullptr) && n == m && !memcmp(x, y, n);
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f); if (g != INVALID_HANDLE_VALUE) CloseHandle(g); return ok;
}
static bool There(const wchar_t* p) { const DWORD a = GetFileAttributesW(p); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static bool Take(const wchar_t* from, const wchar_t* to) { // by way of a second file, so that a break never leaves half a profile
    wchar_t t[MAX_PATH]; if (lstrlenW(to) > MAX_PATH - 8) return false; wsprintfW(t, L"%s.new", to); SetFileAttributesW(t, FILE_ATTRIBUTE_NORMAL); if (!CopyFileW(from, t, FALSE) || !Same(from, t)) return false;
    SetFileAttributesW(t, FILE_ATTRIBUTE_NORMAL); HANDLE h = CreateFileW(t, FILE_WRITE_ATTRIBUTES, 0, nullptr, OPEN_EXISTING, 0, nullptr); if (h != INVALID_HANDLE_VALUE) { FILETIME now; GetSystemTimeAsFileTime(&now); SetFileTime(h, nullptr, nullptr, &now); CloseHandle(h); } // the Steam Cloud keeps the younger file
    return MoveFileExW(t, to, MOVEFILE_REPLACE_EXISTING) != 0;
}
static bool Maps(const char* name) { // brings maps only: says so in its name, or has no data of units at all
    wchar_t w[120], rel[140], p[MAX_PATH]; if (MultiByteToWideChar(CP_UTF8, 0, name, -1, w, 120)) {
        wsprintfW(rel, L"mods\\%s\\*", w); WIN32_FIND_DATAW d; bool data = false; if (Beside(rel, p)) { const HANDLE h = FindFirstFileW(p, &d); if (h != INVALID_HANDLE_VALUE) { const int cut = lstrlenW(p) - 1; do if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && d.cFileName[0] != L'.' && cut + lstrlenW(d.cFileName) + 13 < MAX_PATH) { wsprintfW(p + cut, L"%s\\NDF_Win.dat", d.cFileName); data = data || There(p); } while (FindNextFileW(h, &d)); FindClose(h); if (!data) return true; } } }
    for (const char* c = name; *c; ++c) if ((c[0] | 32) == 'm' && (c[1] | 32) == 'a' && (c[2] | 32) == 'p') return true; return false; }
static void Key(char* text, char* key, int most) { // the names of the mods that count, in their order
    int n = 0; if ((BYTE)text[0] == 0xef) text += 3; while (*text) {
        char* e = text; while (*e && *e != '\n') ++e; const bool last = !*e; *e = 0; while (*text == ' ' || *text == '\t') ++text; int l = lstrlenA(text); while (l && (BYTE)text[l - 1] <= ' ') text[--l] = 0;
        if (l && *text != '#' && !Maps(text) && n + l + 2 < most) { if (n) key[n++] = '+'; memcpy(key + n, text, l); n += l; } if (last) break; text = e + 1; }
    key[n] = 0;
}
static bool Store(const char* key, wchar_t* path) { // where the profile of these mods is kept; the first two are the installer's own
    wchar_t rel[MAX_PATH]; if (!*key) lstrcpyW(rel, L"profile_backup\\normal"); else if (!strcmp(key, "Actual Wargame")) lstrcpyW(rel, L"profile_backup\\mod");
    else { int n = wsprintfW(rel, L"profile_backup\\mods\\"); unsigned h = 5381; for (const char* c = key; *c; ++c) { h = h * 33 + (BYTE)*c; const char a = *c; if (n < 60) rel[n++] = (a >= '0' && a <= '9') || (a >= 'A' && a <= 'Z') || (a >= 'a' && a <= 'z') ? a : '_'; } wsprintfW(rel + n, L"_%08x", h); }
    wchar_t up[MAX_PATH]; if (Beside(L"profile_backup\\mods", up)) CreateDirectoryW(up, nullptr); if (!Beside(rel, path)) return false; CreateDirectoryW(path, nullptr); if (lstrlenW(path) > MAX_PATH - 40) return false; lstrcatW(path, L"\\PROFILE.wargameprofile"); return true;
}
static bool Note(const char* key) { wchar_t p[MAX_PATH]; if (!Beside(L"profile_backup\\active.txt", p)) return false; HANDLE f = CreateFileW(p, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); if (f == INVALID_HANDLE_VALUE) return false; DWORD w; const bool ok = WriteFile(f, "mods=", 5, &w, nullptr) && WriteFile(f, key, lstrlenA(key), &w, nullptr); CloseHandle(f); return ok; }
static void Start() {
    static char text[8192], now[600], was[600]; static wchar_t at[MAX_PATH], from[MAX_PATH], to[MAX_PATH];
    if (!ReadData(L"profile_backup\\where.txt", text, sizeof text)) return; char* t = (BYTE)text[0] == 0xef ? text + 3 : text; for (char* c = t; *c; ++c) if (*c == '\r' || *c == '\n') { *c = 0; break; }
    if (!MultiByteToWideChar(CP_UTF8, 0, t, -1, at, MAX_PATH - 8) || !wcsstr(at, L"PROFILE.wargameprofile")) { Log("profile: no usable note\r\n"); return; }
    if (!ReadData(L"mods\\load_order.txt", text, sizeof text)) return; Key(text, now, sizeof now);
    lstrcpyA(was, "Actual Wargame"); if (ReadData(L"profile_backup\\active.txt", text, sizeof text) && !memcmp(text, "mods=", 5)) lstrcpynA(was, text + 5, sizeof was); // without a note it is the one the installer made
    if (!strcmp(now, was)) { Log("profile: the one of \"%.100s\"\r\n", now); return; }
    if (!Store(was, from) || !Store(now, to)) return; const bool have = There(at), old = There(to);
    if (!*now && !old) { Log("profile: the normal one is missing, nothing changed\r\n"); return; }
    if (have && !Take(at, from)) { Log("profile: could not be saved (%d), nothing changed\r\n", GetLastError()); return; }
    const bool ok = old ? Take(to, at) : !have || (Same(at, from) && DeleteFileW(at)); if (!ok) { Log("profile: could not be changed (%d)\r\n", GetLastError()); return; }
    Note(now); Log("profile: changed from \"%.100s\" to \"%.100s\"%s\r\n", was, now, old ? "" : ", which starts with a clean one");
}
}
void Profile() { profile::Start(); }
