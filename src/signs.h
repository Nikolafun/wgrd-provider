// The signs of the row of traits on the unit card: our own drawings, made of a few shapes on a field of 64 x 64 and turned into filled rectangles once for each size.
// P corners of a filled area, C middle and radius of a disc, L a line from, to and its width, with round ends. With - in front a shape is cut out. The last shape over a point counts.
// The same lines are read by the script that makes the preview. Included by loadouts.cpp.
static const char* const SIGNS[] = {
    /* SRBM */ "P32,2 42,16 42,46 54,58 54,62 42,58 38,62 26,62 22,58 10,62 10,58 22,46 22,16;-L22,24,42,24,3;-L32,36,32,54,3",
    /* CRUISE */ "P63,32 55,26 14,26 8,15 1,15 5,26 5,38 1,49 8,49 14,38 55,38;P38,27 26,14 19,14 26,27;P38,37 26,50 19,50 26,37;-L50,25,50,39,3;P20,37 32,37 28,43 20,43",
    /* GUIDED */ "P42,16 36,12 12,12 8,5 2,5 5,12 5,20 2,27 8,27 12,20 36,20;P28,13 20,5 15,5 19,13;P28,19 20,28 15,28 19,19;C43,43,19;-C43,43,13.5;L43,20,43,34,4.5;L43,52,43,62,4.5;L20,43,34,43,4.5;L52,43,62,43,4.5;C43,43,3.5",
    /* MLRS */ "P4,12 60,12 60,52 4,52;-C14,22,6.5;-C32,22,6.5;-C50,22,6.5;-C14,41,6.5;-C32,41,6.5;-C50,41,6.5;C14,22,3;C32,22,3;C50,22,3;C14,41,3;C32,41,3;C50,41,3",
    /* AP CLUSTER */ "P12,3 52,3 58,12 52,21 12,21 6,12;P6,28 20,28 20,44 13,61 6,44;P25,28 39,28 39,44 32,61 25,44;P44,28 58,28 58,44 51,61 44,44",
    /* HE CLUSTER */ "P12,3 52,3 58,12 52,21 12,21 6,12;C12,34,6.5;C32,34,6.5;C52,34,6.5;C22,52,6.5;C42,52,6.5",
    /* UNITARY */ "P32,1 38,19 52,8 46,24 63,26 48,35 60,49 43,45 41,63 32,48 21,62 20,45 4,50 15,35 1,27 18,24 11,8 26,19",
    /* FIRE */ "P35,1 38,13 50,26 55,40 51,53 42,62 22,62 13,53 9,40 13,28 19,20 22,31 28,24 31,12;-P33,34 41,45 41,54 35,60 28,60 23,54 24,46 29,49",
    /* SMOKE */ "C20,38,15;C37,25,18;C50,41,13;P20,40 50,40 50,54 20,54;C20,40,13",
    /* SPLASH */ "C32,32,30;-C32,32,24.5;C32,32,18;-C32,32,12.5;C32,32,6",
    /* STEALTH */ "P1,32 12,20 24,14 40,14 52,20 63,32 52,44 40,50 24,50 12,44;-P10,32 18,24 26,20 38,20 46,24 54,32 46,40 38,44 26,44 18,40;C32,32,9;-L8,60,60,8,13;L8,58,58,8,5.5",
    /* BUILDINGS */ "P32,3 62,28 55,28 55,61 9,61 9,28 2,28;-P34,16 26,33 35,37 27,61 33,61 42,34 33,30 39,20",
    /* SPEED */ "P4,8 15,8 31,32 15,56 4,56 20,32;P23,8 34,8 50,32 34,56 23,56 39,32;P42,8 47,8 63,32 47,56 42,56 58,32",
    /* ROUTE */ "L10,52,22,26,5;L22,26,42,38,5;L42,38,54,14,5;C10,52,9;-C10,52,4;C22,26,7;C42,38,7;P54,1 62,10 58,26 50,26 46,10",
    /* AIM 10 */ "C32,35,27;-C32,35,20.5;L32,35,32,20,5.5;L32,35,43,41,5.5;P25,1 39,1 39,7 25,7;L51,12,55,16,5",
    /* AIM 30 */ "P8,2 56,2 56,10 8,10;P8,54 56,54 56,62 8,62;P13,10 51,10 51,18 36,32 51,46 51,54 13,54 13,46 28,32 13,18;-P19,12 45,12 45,17 32,29 19,17;P23,17 41,17 32,26;-P32,36 45,48 45,52 19,52 19,48;P32,42 41,52 23,52",
    /* PARADROP */ "P2,28 6,15 16,5 32,1 48,5 58,15 62,28 52,23 42,28 32,23 22,28 12,23;L4,28,29,50,3.5;L60,28,35,50,3.5;L22,28,31,50,3;L42,28,33,50,3;P24,46 40,46 40,62 24,62"};
struct Shape_ { char kind; bool cut; int n; float v[40]; };
static bool Inside_(const Shape_& s, float x, float y) {
    const float* v = s.v; if (s.kind == 'C') return (x - v[0]) * (x - v[0]) + (y - v[1]) * (y - v[1]) <= v[2] * v[2];
    if (s.kind == 'L') { const float a = v[2] - v[0], b = v[3] - v[1], l = a * a + b * b; float t = l > 0 ? ((x - v[0]) * a + (y - v[1]) * b) / l : 0; t = t < 0 ? 0 : t > 1 ? 1 : t; const float p = x - v[0] - t * a, q = y - v[1] - t * b; return 4 * (p * p + q * q) <= v[4] * v[4]; }
    bool in = false; for (int i = 0, k = s.n - 2; i < s.n; k = i, i += 2) if ((v[i + 1] > y) != (v[k + 1] > y) && x < (v[k] - v[i]) * (y - v[i + 1]) / (v[k + 1] - v[i + 1]) + v[i]) in = !in; return in;
}
static const Text_* Sign(int sign, int high) { // interface thread
    if (sign < 0 || sign >= (int)(sizeof SIGNS / sizeof *SIGNS) || high < 8 || high > 80 || !Room()) return nullptr; char name[12]; wsprintfA(name, "\2%d", sign); Text_* t = Find_(name, high); if (t->used != 1) { t->used = GetTickCount() | 2; return t; }
    static Shape_ s[20]; int n = 0; for (const char* c = SIGNS[sign]; *c && n < 20; ++n) {
        Shape_& p = s[n]; p.n = 0; p.cut = *c == '-'; if (p.cut) ++c; p.kind = *c++;
        while (*c && *c != ';') { float v = 0, part = 1; while (*c >= '0' && *c <= '9') v = v * 10 + (*c++ - '0'); if (*c == '.') for (++c; *c >= '0' && *c <= '9'; ++c) v += (*c - '0') * (part *= 0.1f); if (p.n < 40) p.v[p.n++] = v; if (*c == ',' || *c == ' ') ++c; else if (*c && *c != ';') return nullptr; } if (*c) ++c;
    }
    static BYTE line[80]; const float d = 64.0f / (high * 4);
    for (int y = 0; y < high; ++y) { for (int x = 0; x < high; ++x) { int sum = 0; for (int k = 0; k < 16; ++k) { bool on = false; const float a = (x * 4 + k % 4 + .5f) * d, b = (y * 4 + k / 4 + .5f) * d; for (int i = n - 1; i >= 0; --i) if (Inside_(s[i], a, b)) { on = !s[i].cut; break; } sum += on; } line[x] = (BYTE)((sum + 2) / 4); } Runs(t, line, high, y); }
    t->wide = high; t->used = GetTickCount() | 2; return t;
}
