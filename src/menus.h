// The menus drawn by the add-on. The mod keeps one text for each menu, M<number of five digits>_X, and one for each picture, P<number>_X, among the names of its units (names of six bits a letter, at most ten letters):
//     Title^Option~what it is~picture^Option~what it is~picture|Title of the second list^...
// A picture is a shape: width, height, then the runs of empty and full points, row by row. Digits, letters, - and _ are the numbers 0 to 63: below 48 one of them, above 48 + (number >> 6) and number & 63.
// A menu without such a text is shown with the mod's prepared pictures, as before. Included by loadouts.cpp.
struct Line_ { const char *name, *text; int picture; }; struct Words_ { bool read; int lists; struct { const char* title; int count; Line_ line[8]; } list[3]; char* room; };
static ULONGLONG KeyOf(const char* s) { ULONGLONG v = 0; for (; *s; ++s) v = v << 6 | (ULONGLONG)(*s >= '0' && *s <= '9' ? *s - 47 : *s >= 'A' && *s <= 'Z' ? *s - 54 : *s == '_' ? 37 : *s - 59); return v; }
static bool Parse(char* s, Words_& w) {
    for (; w.lists < 3; ) {
        auto& l = w.list[w.lists]; l.title = s; l.count = 0; char* q = s;
        while (*q && *q != '^' && *q != '|') ++q;
        while (*q == '^') {
            *q++ = 0; if (l.count >= 8) return false; Line_& o = l.line[l.count++]; o.name = q; while (*q && *q != '~') ++q; if (!*q) return false; *q++ = 0; o.text = q; while (*q && *q != '~') ++q; if (!*q) return false; *q++ = 0;
            o.picture = 0; while (*q >= '0' && *q <= '9') o.picture = o.picture * 10 + *q++ - '0';
        }
        ++w.lists; if (*q != '|') return *q == 0 && l.count > 0; *q++ = 0; s = q;
    }
    return false;
}
static const Words_* WordsOf(int menu) { // interface thread. menu: the place in M, not one of the made ones
    static Words_ own[1024], joint[256]; static int of; if (menu < 0 || menu >= PAIR0) return nullptr; const bool both = g_joint && g_shared[menu]; if (both && menu > 255) return nullptr;
    if (both && of != g_joint) { for (Words_& w : joint) { if (w.room) VirtualFree(w.room, 0, MEM_RELEASE); w = Words_{}; } of = g_joint; }
    Words_& w = both ? joint[menu] : own[menu];
    if (!w.read) {
        w.read = true; static char text[4000]; char key[12]; wsprintfA(key, "M%05d_X", (menu & 255) | (both ? g_joint << 8 : 0) | menu >> 8 << 12); const int n = LongText(KeyOf(key), text, sizeof text);
        if (n > 0 && (w.room = (char*)VirtualAlloc(nullptr, n + 1, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)) != nullptr) { memcpy(w.room, text, n + 1); if (!Parse(w.room, w)) { w.lists = 0; Log("menus: the text of %s is not as it should be\r\n", key); } }
        static int said; if (++said <= 10) Log("menus: %s has %d lists, %d letters\r\n", key, w.lists, n);
    }
    return w.lists ? &w : nullptr;
}
// ---- pictures, turned into filled rectangles once for each size
static const Text_* Shape(int picture, float room_w, float room_h, float full) { // full: pixels of one panel unit; a shape was made with 2.5 points for one unit
    struct Raw { int w, h; BYTE* dot; bool read; }; static Raw raw[1000]; if (picture < 0 || picture >= 1000) return nullptr; Raw& r = raw[picture];
    if (!r.read) {
        r.read = true; static char text[4000]; char key[12]; wsprintfA(key, "P%05d_X", picture); const char* s = text; if (LongText(KeyOf(key), text, sizeof text) <= 4) return nullptr;
        auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'Z' ? c - 'A' + 10 : c >= 'a' && c <= 'z' ? c - 'a' + 36 : c == '-' ? 62 : 63; }; auto next = [&]() { const int v = *s ? digit(*s++) : 0; return v < 48 || !*s ? v : (v - 48) << 6 | digit(*s++); };
        const int w = next(), h = next(); if (w < 1 || h < 1 || w > 400 || h > 300) return nullptr; r.dot = (BYTE*)VirtualAlloc(nullptr, w * h, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); if (!r.dot) return nullptr;
        int at = 0; for (BYTE on = 0; *s && at < w * h; on ^= 1) for (int k = next(); k > 0 && at < w * h; --k) r.dot[at++] = on; r.w = w; r.h = h;
    }
    if (!r.dot) return nullptr; float scale = full / 2.5f; if (r.w * scale > room_w) scale = room_w / r.w; if (r.h * scale > room_h) scale = room_h / r.h; const int W = (int)(r.w * scale + .5f), H = (int)(r.h * scale + .5f); if (W < 2 || H < 2 || W > 600 || H > 400) return nullptr;
    char name[28]; wsprintfA(name, "\1%d %d", picture, W); if (!Room()) return nullptr; Text_* t = Find_(name, H); if (t->n >= 0 && t->used == 1) { // 1: a new place
        t->n = 0; t->wide = W; static BYTE line[600];
        for (int y = 0; y < H; ++y) {
            const int y0 = y * r.h / H, y1 = (y + 1) * r.h / H > y0 ? (y + 1) * r.h / H : y0 + 1;
            for (int x = 0; x < W; ++x) { const int x0 = x * r.w / W, x1 = (x + 1) * r.w / W > x0 ? (x + 1) * r.w / W : x0 + 1; int sum = 0; for (int b = y0; b < y1; ++b) for (int a = x0; a < x1; ++a) sum += r.dot[b * r.w + a]; line[x] = (BYTE)((sum * 8 / ((x1 - x0) * (y1 - y0)) + 1) / 2); }
            Runs(t, line, W, y);
        }
    }
    t->used = GetTickCount() | 2; return t;
}
static void Picture(DWORD to, int picture, float x, float y, float w, float h, float unit, DWORD color) { // in the middle of the box
    const Text_* t = Shape(picture, w, h, unit); if (!t) return; const int left = (int)(x + (w - t->wide) / 2 + .5f), up = (int)(y + (h - t->high) / 2 + .5f); Paint(to, t, left, up, color);
}
