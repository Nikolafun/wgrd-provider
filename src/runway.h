// The runway of an airbase (part of cargo.cpp): the model is a road of 224 x 28 m on a low bank. Everything here is counted from its middle, a: along it, s: to the side.
// The list of runways is filled once in every step, in the order of the unit numbers, from the places and directions the simulation uses.
struct Runway { DWORD unit; float x, y, z, dx, dy; }; static Runway g_runway[16]; static int g_runways;
static const float HALF = 24080, SIDE = 3010, TOP = 473, SLOPE_END = 27520, PUSH = 38000, TAXI = 3500;
static void Along(const Runway& r, float x, float y, float& a, float& s) { const float ex = x - r.x, ey = y - r.y; a = ex * r.dx + ey * r.dy; s = ey * r.dx - ex * r.dy; }
static float Floor(float x, float y) { // where the wheels stand: on the ground or on a runway
    float z = Ground(x, y); for (int i = 0; i < g_runways; ++i) { float a, s; Along(g_runway[i], x, y, a, s); a = Abs(a); if (Abs(s) > SIDE || a > SLOPE_END) continue; const float top = g_runway[i].z + (a < HALF ? TOP : TOP - 688 * (a - HALF) / (SLOPE_END - HALF)); if (top > z) z = top; } return z;
}
static void Spot(const Runway& r, Trail& t, float a, float s) { if (t.n < TRAIL) { t.p[t.n][0] = r.x + a * r.dx - s * r.dy; t.p[t.n++][1] = r.y + a * r.dy + s * r.dx; } }
// The way to the take-off: straight ahead for a plane that stands at the start, otherwise a slow turn behind the runway first. taxi: up to where it goes slowly.
static bool RunwayTrail(const Runway& r, float x, float y, Trail& t, float& taxi) {
    float a, s; Along(r, x, y, a, s); if (Abs(a) > 60000 || Abs(s) > 45000) return false; t.n = 0; taxi = 0; Spot(r, t, a, s);
    if (!(Abs(s) < SIDE && a < -12000 && a > -SLOPE_END)) {
        const float from = s < 0 ? -1.0f : 1.0f, w = from * Clamp(Abs(s), 9000, 20000), line = a < -30000 ? a : -26000; static const float ARC[7][2] = {{0, 1}, {0.5f, 0.866f}, {0.866f, 0.5f}, {1, 0}, {0.866f, -0.5f}, {0.5f, -0.866f}, {0, -1}}; // sine, cosine
        for (const auto& c : ARC) Spot(r, t, line - Abs(w) / 2 * c[0], w / 2 + w / 2 * c[1]); Spot(r, t, -20000, 0); taxi = Longest(t);
    }
    Spot(r, t, HALF, 0); Spot(r, t, HALF + 40000, 0); return true;
}
