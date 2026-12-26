// Part of command.cpp: which view of the battle does the player use? The mouse over the map tells it. From the view comes the list of selected units (Selected in routes.h).
static volatile DWORD g_view, g_view_world;
typedef void (__fastcall *PickFn)(DWORD policy, void* edx, DWORD ev); static const DWORD PICK[2][2] = {{0x1a02d6cu, 0x1207ad0u}, {0x1a02d98u, 0x12079b0u}}; // what the mouse does over the map while no order waits for a place: selecting units
static void Look_(DWORD policy) { // the same way to the view as in 0x1207b36
    DWORD a, b, c, f; if (!Rd(policy + 0x18, &a, 4) || !Rd(a + 0xc, &b, 4) || !Rd(b, &c, 4) || !Rd(c + 4, &f, 4) || f < 0x401000u || f > 0x1900000u) return; const DWORD v = ((DWORD (__fastcall*)(DWORD, void*))f)(b, nullptr); if (v) { g_view = v; g_view_world = *(DWORD*)WORLD; }
}
static void __fastcall Pick0(DWORD policy, void* edx, DWORD ev) { Look_(policy); ((PickFn)PICK[0][1])(policy, edx, ev); }
static void __fastcall Pick1(DWORD policy, void* edx, DWORD ev) { Look_(policy); ((PickFn)PICK[1][1])(policy, edx, ev); }
static void See(DWORD policy) { g_view = *(DWORD*)(policy + 0x10); g_view_world = *(DWORD*)WORLD; } // the mouse moves over the map
static void Viewing() { Swap(PICK[0][0], PICK[0][1], (void*)&Pick0, "selecting"); Swap(PICK[1][0], PICK[1][1], (void*)&Pick1, "selecting, box"); }
