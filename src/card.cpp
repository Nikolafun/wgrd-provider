// The unit card in the armory and in battle. Two numbers that were wrong or useless for launchers.
// 1. "Rate of fire" says little about a rocket launcher that empties itself once and then reloads for two minutes. For missiles the game already shows the reload time in that place, here rocket artillery gets it too.
// 2. The dispersion of a missile: the game counts in units of its shells and showed 3900 m for a circle of 450 m (see Scatter in command.cpp).
#include "common.h"
static const DWORD KIND_AT = 0x11ef801u, SPREAD_AT = 0x11ef037u; extern "C" { extern const float g_card_metre; const float g_card_metre = 7 / 520.0f; }
extern "C" int __cdecl CardReload(const BYTE* ammo) { // a missile, or a rocket: an indirect shell with power 40 (howitzers and mortars have 200)
    const int kind = *(const int*)(ammo + 0xec); return kind == 5 || (kind == 1 && ammo[0xf1] && *(const float*)(ammo + 0x54) == 40.0f && *(const float*)(ammo + 0xd0) >= 20);
}
__attribute__((naked)) static void KindStub() { __asm__("pushl %eax\n pushl %eax\n call _CardReload\n addl $4, %esp\n cmpl $1, %eax\n popl %eax\n ret"); } // equal: the reload time. eax is the ammunition and stays
__attribute__((naked)) static void SpreadStub() { __asm__("cmpl $5, 0xec(%esi)\n jne 1f\n movss 0xa0(%esi), %xmm2\n mulss _g_card_metre, %xmm2\n ret\n 1: mulss 0x19ba990, %xmm2\n ret"); }
static bool Put(DWORD at, const BYTE* want, int bytes, void* stub) {
    BYTE now[16]; DWORD old; if (!Rd(at, now, bytes) || memcmp(now, want, bytes) || !VirtualProtect((void*)at, bytes, PAGE_EXECUTE_READWRITE, &old)) return false;
    memset(now, 0x90, bytes); now[0] = 0xe8; const DWORD way = (DWORD)stub - (at + 5); memcpy(now + 1, &way, 4); memcpy((void*)at, now, bytes); VirtualProtect((void*)at, bytes, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)at, bytes); return true;
}
void CardStart() {
    static const BYTE KIND[7] = {0x83, 0xb8, 0xec, 0, 0, 0, 5}, SPREAD[8] = {0xf3, 0x0f, 0x59, 0x15, 0x90, 0xa9, 0x9b, 0x01};
    Log("card: reload time of rocket launchers %s\r\n", Put(KIND_AT, KIND, 7, (void*)&KindStub) ? "on" : "off: unexpected game version"); Log("card: dispersion of missiles %s\r\n", Put(SPREAD_AT, SPREAD, 8, (void*)&SpreadStub) ? "on" : "off: unexpected game version");
}
