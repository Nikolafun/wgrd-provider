// Paradrop (part of cargo.cpp): airborne squads and light vehicles leave a flying plane one after the other. cargo.txt names them: drop <unit> <unit> ...
// "Unload" and a place while the plane is in the air: if something inside may jump, the plane flies low and slowly over the place and goes on; everything else stays inside until it lands.
// Who has jumped stays inside for the game until its parachute (a picture only) is down, FALL steps later. Then the game's own code for unloading puts it there. If the plane is lost before,
// it comes out at once. A squad never jumps inside its vehicle: it gets its own parachute, right after the vehicle, and walks to it on the ground.
// Simulation step only, with the same values on every computer. The order itself carries the wish to jump (JUMP instead of MARK, see Exec), so nothing is asked from the interface here.
static const int FALL_ = 60, NEXT_ = 2; static const float THROWN = 3000, OPEN_AT = 15000, DIVE = 1500; // from higher up they fall free down to 200 m, 1500 in each step, and only then the parachutes open // 12 s from 200 m, 0.4 s between two
static struct Fall { DWORD load, name, in; /* a company, what carries it (a unit) */ int at; float x, y; int born, dive; float high; bool out; int n; struct { DWORD id, name; float to[3]; } unit[8]; } g_fall[64]; static int g_falls;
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
// The units leave the plane when they jump and hang in the air from then on: everybody sees them and every weapon with a range against helicopters can shoot at them (InChute, see Right in command.cpp). In each step they are put at the height
// of their parachute; the picture (chutes.h) works out the same height. They land with the fear of a unit that was under fire.
static const float SHAKEN = 250;
static float Height_(const Fall& f, int now) { const int k = now - f.born; if (now >= f.at) return 0; if (k < f.dive) return f.high - (f.high - OPEN_AT) * k / f.dive; const float opens = f.dive ? OPEN_AT : f.high, h = opens * (1 - (float)(k - f.dive) / FALL_); return h > 0 ? h : 0; }
static bool Hangs(DWORD id) { for (int i = 0; i < g_falls; ++i) if (g_fall[i].out) for (int k = 0; k < g_fall[i].n; ++k) if (g_fall[i].unit[k].id == id) return true; return false; }
static void Hang(Fall& f, int now) { // one step of the fall
    const Mods places = All(0xac); const float high = Height_(f, now); for (int k = 0; k < f.n; ++k) { auto& q = f.unit[k]; const DWORD to = NetName(q.id) == q.name ? In(places, q.id) : 0; if (!to) { q = f.unit[--f.n]; --k; continue; } const float at[3] = {q.to[0], q.to[1], q.to[2] + high}; ((void (__fastcall*)(DWORD, void*, const float*))0xb543d0u)(to, nullptr, at); }
}
static void Shake(const Fall& f) { for (int k = 0; k < f.n; ++k) if (const DWORD m = In(All(0x38), f.unit[k].id); m && *(DWORD*)m == 0x19b5b08u) { alignas(16) BYTE hit[0x80] = {}; ((float (__fastcall*)(DWORD, void*, float, DWORD, DWORD, const BYTE*, DWORD))0xc9f910u)(m, nullptr, SHAKEN, 0, 0, hit, 1); } }
static void Down(Fall& f) { // out of the plane (or of its vehicle), onto its place
    if (NetName(f.load) != f.name) return; const DWORD group = CompanyOf(f.in), h = In(All(HOLDER), group); if (!h) return; const Units us = Of(f.load); DWORD unit[16]; int n = 0; for (int i = 0; i < us.count; ++i) { const DWORD m = In(All(LOADED), us.at[i]); if (m && Place_(m) == f.in) unit[n++] = us.at[i]; } if (!n) return;
    const DWORD was = Place_(h); Place_(h) = f.load; Tell(g_empty, 0x2040488u, group, 0x2040489u, f.load, 0x204048au);
    for (int i = 0; i < n; ++i) {
        const DWORD t = In(All(TRANSPORTER), f.in), m = In(All(LOADED), unit[i]); if (!t || !m || Place_(m) != f.in) continue; const DWORD one = Place_(t); Place_(t) = unit[i]; Tell(g_free, 0x2040c7du, f.in, 0x2040c7cu, unit[i], 0x2040c7eu);
        DWORD rest[32]; const int left = Loads(f.in, rest, 32); Place_(t) = one != unit[i] ? one : left ? rest[0] : ~0u; if (Place_(m) != ~0u) continue;
        const DWORD to = In(All(0xac), unit[i]); if (!to) continue; float at[3] = {f.x + 1500.0f * i, f.y, 0}, free[3]; if (!OnMap(at[0], at[1])) at[0] = f.x; at[2] = Ground(at[0], at[1]); memcpy(free, at, 12); const DWORD can = ((DWORD (__cdecl*)(const DWORD*))0xb9c000u)(unit + i);
        ((void (__fastcall*)(DWORD, void*, float*, const float*, DWORD, DWORD, DWORD))0xaedb10u)(*(DWORD*)(*(DWORD*)WORLD + 0x28), nullptr, free, at, can, 0xff, 0); free[2] = Ground(free[0], free[1]); if (f.n < 8) { auto& q = f.unit[f.n++]; q.id = unit[i]; q.name = NetName(unit[i]); memcpy(q.to, free, 12); } const float over = Height_(f, *(int*)(*(DWORD*)CLOCK + 0xd0)); free[2] += over; ((void (__fastcall*)(DWORD, void*, const float*))0xb543d0u)(to, nullptr, free); free[2] -= over;
        if (++g_said <= 3000) Log("drop: unit %08x is down at %d,%d (moved by %d,%d), %d left inside\r\n", unit[i], (int)free[0], (int)free[1], (int)(free[0] - at[0]), (int)(free[1] - at[1]), left);
    }
    if (const DWORD now = In(All(HOLDER), group)) { DWORD rest[32]; const int left = Loads(f.in, rest, 32); Place_(now) = was != f.load ? was : left ? CompanyOf(rest[0]) : ~0u; }
}
static void DropStep(int now) {
    for (int i = 0; i < g_falls; ++i) { Fall& f = g_fall[i]; if (!f.out && now >= f.born) { f.out = true; Down(f); } if (!f.out) continue; if (now >= f.at) f.out = false; /* on the ground it is a ground target again */ Hang(f, now); if (now < f.at) continue; const Fall last = f; for (int k = i; k + 1 < g_falls; ++k) g_fall[k] = g_fall[k + 1]; --g_falls; --i; Shake(last); }
} // in the order of the jumps: a vehicle before its squad
static void Rescue(DWORD id) { // its plane is lost: who is outside already comes down
    for (int i = 0; i < g_falls; ++i) { bool his = false; DWORD at = g_fall[i].in; for (int k = 0; k < 3 && !his; ++k) { his = at == id || CompanyOf(at) == id; const DWORD m = In(All(LOADED), at); if (!m || Place_(m) == ~0u) break; at = Place_(m); } if (his && !g_fall[i].out) { g_fall[i].out = true; Down(g_fall[i]); } } // the plane is gone, the parachutes are not
}
static int Shape_(DWORD u) { const DWORD kind = *(DWORD*)(u + 0xdc), way = kind ? *(DWORD*)(kind + 0xf8) : 0; return way == 2 || way == 3 ? 3 : way == 7 ? 4 : 1; } // what hangs under the parachutes: a truck, an armoured car, or a tracked vehicle; from UnitMovingType
static void Out(DWORD unit, DWORD in, const float* at, float hx, float hy, int now, int late) { // one parachute
    if (g_falls >= 64) return; const DWORD c = CompanyOf(unit), u = UnitAt(unit); if (c == ~0u || !u) return; const bool foot = ((int (__fastcall*)(DWORD, void*))0xa72d10u)(u, nullptr) == 1; const float far_ = THROWN - 6000.0f * late; float p[3] = {at[0] + hx * far_, at[1] + hy * far_, at[2]};
    if (!OnMap(p[0], p[1])) { p[0] = at[0]; p[1] = at[1]; } Fall& f = g_fall[g_falls++]; f = {}; f.load = c; f.name = NetName(c); f.in = in; f.at = now + FALL_ + late; f.x = p[0]; f.y = p[1]; f.born = now + late; float to[3] = {p[0], p[1], Ground(p[0], p[1])}; const float over = p[2] - to[2] - OPEN_AT; const int dive = over > DIVE ? (int)(over / DIVE) : 0; f.at += dive; f.dive = dive; f.high = p[2] - to[2] > 0 ? p[2] - to[2] : 0; const float door[3] = {p[0] - hx * THROWN, p[1] - hy * THROWN, at[2]}; Chute(door, to, hx, hy, foot ? 0 : Shape_(u) | 8, dive); if (++g_said <= 3000) Log("drop: %s %08x jumps at %d,%d, %d above the ground\r\n", foot ? "squad" : "vehicle", unit, (int)p[0], (int)p[1], (int)(p[2] - Ground(p[0], p[1])));
    DWORD l[8]; for (int i = 0, n = Loads(unit, l, 8); i < n; ++i) Out(l[i], unit, p, hx, hy, now, late + 1 + i); // the squad of the vehicle, behind it
}
static int CratesIn(DWORD plane); static bool OutCrate(DWORD plane, const float* at, float hx, float hy, int now);
// The run over the place. True as long as the plane has to fly straight on.
static bool Jump_(Plane& p, float x, float y, float z, const float* end) {
    const int now = *(int*)(*(DWORD*)CLOCK + 0xd0); DWORD who[32]; const int units = Ready_(p.unit, who, 32), n = units + CratesIn(p.unit); if (!n) return false; const float ahead = (end[0] - x) * p.hx + (end[1] - y) * p.hy, side = Abs((end[1] - y) * p.hx - (end[0] - x) * p.hy), half = 0.5f * n * NEXT_ * DT * SLOW;
    if (!p.jumping) { if (ahead > half + SLOW * DT || side > 12000) return false; if (ahead < -half - 12000) return false; p.jumping = true; p.next = now; Say(p, p.o, "drops its load"); }
    if (now >= p.next && OnMap(x, y)) { const float at[3] = {x, y, z}; if (units) Out(who[0], p.unit, at, p.hx, p.hy, now, 0); else OutCrate(p.unit, at, p.hx, p.hy, now); p.next = now + NEXT_; } return true;
}
