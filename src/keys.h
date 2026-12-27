// Part of loadouts.cpp: has the game itself work for a key? It keeps the player's keys in one object (TUserInputBinder, Bindings at +0x18 and +0x1c: entry -> +0x10 -> +0xc is the key as Windows numbers it, -1 none).
// The keys of the mod's tools stand in the same list (source $/GameOptionsInterface/Key..., see WeatherOptions), so the player changes them in the game's own menu, and the game keeps two actions from sharing a key.
static const DWORD BINDER_SLOT = 0x196c19cu + 0x1c, BINDER_FN = 0x7c93b0u; static DWORD g_binder[8]; static int g_binders;
static void __fastcall Binder(DWORD self, void* edx, DWORD a) { ((void (__fastcall*)(DWORD, void*, DWORD))BINDER_FN)(self, edx, a); for (int i = 0; i < g_binders; ++i) if (g_binder[i] == self) return; if (g_binders < 8) g_binder[g_binders++] = self; }
bool KeyTaken(DWORD key) { // by one of the game's own actions
    static const char* const OURS[KEYS] = {"$/GameOptionsInterface/KeyNext", "$/GameOptionsInterface/KeySight", "$/GameOptionsInterface/KeyCareful", "$/GameOptionsInterface/KeyPace"}; DWORD own[KEYS]; for (int i = 0; i < KEYS; ++i) own[i] = FindObject(OURS[i]);
    for (int i = 0; i < g_binders; ++i) {
        DWORD head[8]; if (!Rd(g_binder[i], head, sizeof head) || head[0] != 0x196c19cu || !head[6] || head[7] > 1000) continue; // gone
        for (DWORD k = 0; k < head[7]; ++k) { DWORD e, s, v; if (!Rd(head[6] + 4 * k, &e, 4) || !Rd(e + 0x10, &s, 4) || !Rd(s + 0xc, &v, 4) || v != key) continue; bool ours = false; for (DWORD o : own) if (o && o == s) ours = true; if (!ours) return true; }
    }
    return false;
}
// Fast shooting and fast driving: Caps Lock is on or off by itself (its light shows it), any other key turns it on and off here.
static bool g_hasty; bool HastyOn() { const int k = KeyOf(KEY_CAREFUL); return k == VK_CAPITAL ? (GetKeyState(VK_CAPITAL) & 1) != 0 : k && g_hasty; }
void HastyKey() { if (KeyOf(KEY_CAREFUL) == VK_CAPITAL) return; g_hasty = !g_hasty; Log("hasty: %s\r\n", g_hasty ? "on" : "off"); }
static bool KeyPressed(const MSG& m) { // interface thread; true: the key was ours, the game does not get it. Not while it is held, not with Alt
    if (m.message != WM_KEYDOWN || m.lParam & 1 << 30 || GetKeyState(VK_MENU) < 0) return false; const int k = (int)m.wParam;
    if (k == KeyOf(KEY_NEXT)) return TabKey(GetKeyState(VK_SHIFT) < 0); if (k == KeyOf(KEY_CAREFUL)) HastyKey(); else if (k == KeyOf(KEY_PACE)) PaceKey(); return false;
}
