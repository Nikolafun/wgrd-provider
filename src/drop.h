// Paradrop (part of cargo.cpp): airborne squads and light vehicles leave a flying plane one after the other. cargo.txt names them: drop <unit> <unit> ...
// "Unload" and a place while the plane is in the air: if something inside may jump, the plane flies low and slowly over the place and goes on; everything else stays inside until it lands.
// Who has jumped stays inside for the game until its parachute (a picture only) is down, FALL steps later. Then the game's own code for unloading puts it there. If the plane is lost before,
// it comes out at once. A squad never jumps inside its vehicle: it gets its own parachute, right after the vehicle, and walks to it on the ground.
// Simulation step only, with the same values on every computer. The order itself carries the wish to jump (JUMP instead of MARK, see Exec), so nothing is asked from the interface here.
static const int FALL_ = 60, NEXT_ = 2; static const float THROWN = 3000, OPEN_AT = 15000, DIVE = 1500; // from higher up they fall free down to 200 m, 1500 in each step, and only then the parachutes open // 12 s from 200 m, 0.4 s between two
static struct Fall { DWORD load, name, in; /* a company, what carries it (a unit) */ int at; float x, y; } g_fall[64]; static int g_falls;
static bool Falling(DWORD company) { for (int i = 0; i < g_falls; ++i) if (g_fall[i].load == company) return true; return false; }
static bool Jumper(DWORD id) { // may it jump? All that is inside it has to jump, too
    Know(); const DWORD u = UnitAt(id), kind = u ? *(DWORD*)(u + 0xdc) : 0; bool may = false; for (int i = 0; kind && i < g_jumpers && !may; ++i) may = g_jumper[i] == kind; if (!may) return false;
    DWORD in[8]; for (int i = 0, n = Loads(id, in, 8); i < n; ++i) if (!Jumper(in[i])) return false; return true;
}
static int Ready_(DWORD plane, DWORD* to, int most) { // the units that can jump now, vehicles first
    DWORD in[32]; const int c = Loads(plane, in, 32); int n = 0; if (c) Know(); if (!g_jumpers) return 0;
    for (int foot = 0; foot < 2; ++foot) for (int i = 0; i < c && n < most; ++i) { const DWORD u = UnitAt(in[i]); if (u && (((int (__fastcall*)(DWORD, void*))0xa72d10u)(u, nullptr) == 1) == (foot == 1) && !Falling(CompanyOf(in[i])) && Jumper(in[i])) to[n++] = in[i]; } return n;
}
struct Said { DWORD x, name, value, y[4]; };
static void Tell(MessageFn fn, DWORD n0, DWORD v0, DWORD n1, DWORD v1, DWORD n2) { // a message as the game would send it
    Said s[3] = {}; s[0].name = n0; s[0].value = v0; s[1].name = n1; s[1].value = v1; s[2].name = n2; const Said* list[3] = {s, s + 1, s + 2}; alignas(8) BYTE m[0xa0] = {}; *(const Said***)(m + 0x7c) = list; *(DWORD*)(m + 0x80) = 3; fn((DWORD)m);
}
static void Down(const Fall& f) { // out of the plane (or of its vehicle), onto its place
    if (NetName(f.load) != f.name) return; const DWORD group = CompanyOf(f.in), h = In(All(HOLDER), group); if (!h) return; const Units us = Of(f.load); DWORD unit[16]; int n = 0; for (int i = 0; i < us.count; ++i) { const DWORD m = In(All(LOADED), us.at[i]); if (m && Place_(m) == f.in) unit[n++] = us.at[i]; } if (!n) return;
    const DWORD was = Place_(h); Place_(h) = f.load; Tell(g_empty, 0x2040488u, group, 0x2040489u, f.load, 0x204048au);
    for (int i = 0; i < n; ++i) {
        const DWORD t = In(All(TRANSPORTER), f.in), m = In(All(LOADED), unit[i]); if (!t || !m || Place_(m) != f.in) continue; const DWORD one = Place_(t); Place_(t) = unit[i]; Tell(g_free, 0x2040c7du, f.in, 0x2040c7cu, unit[i], 0x2040c7eu);
        DWORD rest[32]; const int left = Loads(f.in, rest, 32); Place_(t) = one != unit[i] ? one : left ? rest[0] : ~0u; if (Place_(m) != ~0u) continue;
        const DWORD to = In(All(0xac), unit[i]); if (!to) continue; float at[3] = {f.x + 1500.0f * i, f.y, 0}, free[3]; if (!OnMap(at[0], at[1])) at[0] = f.x; at[2] = Ground(at[0], at[1]); memcpy(free, at, 12); const DWORD can = ((DWORD (__cdecl*)(const DWORD*))0xb9c000u)(unit + i);
        ((void (__fastcall*)(DWORD, void*, float*, const float*, DWORD, DWORD, DWORD))0xaedb10u)(*(DWORD*)(*(DWORD*)WORLD + 0x28), nullptr, free, at, can, 0xff, 0); free[2] = Ground(free[0], free[1]); ((void (__fastcall*)(DWORD, void*, const float*))0xb543d0u)(to, nullptr, free);
        if (++g_said <= 3000) Log("drop: unit %08x is down at %d,%d (moved by %d,%d), %d left inside\r\n", unit[i], (int)free[0], (int)free[1], (int)(free[0] - at[0]), (int)(free[1] - at[1]), left);
    }
    if (const DWORD now = In(All(HOLDER), group)) { DWORD rest[32]; const int left = Loads(f.in, rest, 32); Place_(now) = was != f.load ? was : left ? CompanyOf(rest[0]) : ~0u; }
}
static void DropStep(int now) { for (int i = 0; i < g_falls; ++i) if (now >= g_fall[i].at) { const Fall f = g_fall[i]; for (int k = i; k + 1 < g_falls; ++k) g_fall[k] = g_fall[k + 1]; --g_falls; --i; Down(f); } } // in the order of the jumps: a vehicle before its squad
static void Rescue(DWORD id) { // its plane is lost: who is outside already comes down
    for (int i = 0; i < g_falls; ++i) { bool his = false; DWORD at = g_fall[i].in; for (int k = 0; k < 3 && !his; ++k) { his = at == id || CompanyOf(at) == id; const DWORD m = In(All(LOADED), at); if (!m || Place_(m) == ~0u) break; at = Place_(m); } if (!his) continue;
        const Fall f = g_fall[i]; for (int k = i; k + 1 < g_falls; ++k) g_fall[k] = g_fall[k + 1]; --g_falls; --i; Down(f); }
}
static int Shape_(DWORD u) { const DWORD kind = *(DWORD*)(u + 0xdc), way = kind ? *(DWORD*)(kind + 0xf8) : 0; return way == 2 || way == 3 ? 3 : way == 7 ? 4 : 1; } // what hangs under the parachutes: a truck, an armoured car, or a tracked vehicle; from UnitMovingType
static void Out(DWORD unit, DWORD in, const float* at, float hx, float hy, int now, int late) { // one parachute
    if (g_falls >= 64) return; const DWORD c = CompanyOf(unit), u = UnitAt(unit); if (c == ~0u || !u) return; const bool foot = ((int (__fastcall*)(DWORD, void*))0xa72d10u)(u, nullptr) == 1; const float far_ = THROWN - 6000.0f * late; float p[3] = {at[0] + hx * far_, at[1] + hy * far_, at[2]};
    if (!OnMap(p[0], p[1])) { p[0] = at[0]; p[1] = at[1]; } g_fall[g_falls++] = {c, NetName(c), in, now + FALL_ + late, p[0], p[1]}; float to[3] = {p[0], p[1], Ground(p[0], p[1])}; const float over = p[2] - to[2] - OPEN_AT; const int dive = over > DIVE ? (int)(over / DIVE) : 0; g_fall[g_falls - 1].at += dive; const float door[3] = {p[0] - hx * THROWN, p[1] - hy * THROWN, at[2]}; Chute(door, to, hx, hy, foot ? 0 : Shape_(u), dive); if (++g_said <= 3000) Log("drop: %s %08x jumps at %d,%d, %d above the ground\r\n", foot ? "squad" : "vehicle", unit, (int)p[0], (int)p[1], (int)(p[2] - Ground(p[0], p[1])));
    DWORD l[8]; for (int i = 0, n = Loads(unit, l, 8); i < n; ++i) Out(l[i], unit, p, hx, hy, now, late + 1 + i); // the squad of the vehicle, behind it
}
static int CratesIn(DWORD plane); static bool OutCrate(DWORD plane, const float* at, float hx, float hy, int now);
// The run over the place. True as long as the plane has to fly straight on.
static bool Jump_(Plane& p, float x, float y, float z, const float* end) {
    const int now = *(int*)(*(DWORD*)CLOCK + 0xd0); DWORD who[32]; const int units = Ready_(p.unit, who, 32), n = units + CratesIn(p.unit); if (!n) return false; const float ahead = (end[0] - x) * p.hx + (end[1] - y) * p.hy, side = Abs((end[1] - y) * p.hx - (end[0] - x) * p.hy), half = 0.5f * n * NEXT_ * DT * SLOW;
    if (!p.jumping) { if (ahead > half + SLOW * DT || side > 12000) return false; if (ahead < -half - 12000) return false; p.jumping = true; p.next = now; Say(p, p.o, "drops its load"); }
    if (now >= p.next && OnMap(x, y)) { const float at[3] = {x, y, z}; if (units) Out(who[0], p.unit, at, p.hx, p.hy, now, 0); else OutCrate(p.unit, at, p.hx, p.hy, now); p.next = now + NEXT_; } return true;
}
