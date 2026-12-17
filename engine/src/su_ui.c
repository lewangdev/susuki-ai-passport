#include <string.h>
#include "su_internal.h"

static const uint8_t small[95][5] = {
#include "small.inc"
};

void su_pixel(int x, int y, int c) {
    if (x < 0 || y < 0 || x >= SU_W || y >= SU_H) return;
    uint8_t *p = &su_fb[y * 2][x * 2];
    p[0] = p[1] = p[SU_PX_W] = p[SU_PX_W + 1] = (uint8_t)c;
}

static bool cut(int *x, int *y, int *w, int *h) {
    if (*x < 0) { *w += *x; *x = 0; }
    if (*y < 0) { *h += *y; *y = 0; }
    if (*x + *w > SU_W) *w = SU_W - *x;
    if (*y + *h > SU_H) *h = SU_H - *y;
    return *w > 0 && *h > 0;
}

void su_rect(int x, int y, int w, int h, int c) {
    if (cut(&x, &y, &w, &h)) for (y *= 2, h *= 2; h > 0; h--, y++) memset(&su_fb[y][x * 2], c, (size_t)w * 2);
}

// Glowing and UI colours have no darker twin, so they go to a dark one.
void su_dim(int x, int y, int w, int h) {
    if (cut(&x, &y, &w, &h)) for (y *= 2, h *= 2; h > 0; h--, y++) for (int i = x * 2; i < (x + w) * 2; i++) { int c = su_fb[y][i]; su_fb[y][i] = c >= SU_BLACK ? SU_INK : su_p.dim[c]; }
}

void su_panel(int x, int y, int w, int h) {
    su_rect(x + 1, y, w - 2, h, SU_SLATE); su_rect(x, y + 1, w, h - 2, SU_SLATE);
    su_rect(x + 1, y + 1, w - 2, h - 2, SU_INK);
}

void su_bar(int x, int y, int w, int h, int value, int full, int colour) {
    su_rect(x, y, w, h, SU_BLACK); su_rect(x + 1, y + 1, w - 2, h - 2, SU_SLATE);
    if (full > 0) su_rect(x + 1, y + 1, (w - 2) * su_clamp(value, 0, full) / full, h - 2, colour);
}

static unsigned next_code(const char **s) {
    const uint8_t *p = (const uint8_t *)*s;
    unsigned c = *p++; int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    if (more) c &= 0x3fu >> more;
    while (more-- && (*p & 0xc0) == 0x80) c = c << 6 | (*p++ & 63);
    *s = (const char *)p;
    return c;
}

static const su_letter *letter(unsigned code) {
    int lo = 0, hi = (int)su_p.head->letters - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2; unsigned c = su_p.letters[mid].code;
        if (c == code) return &su_p.letters[mid];
        if (c < code) lo = mid + 1; else hi = mid - 1;
    }
    return NULL;
}

int su_text_w(const char *s) {
    int w = 0;
    while (*s) { const su_letter *l = letter(next_code(&s)); w += l ? l->advance : 12; }
    return w;
}

int su_text(int x, int y, int colour, const char *s) {
    while (*s) {
        const su_letter *l = letter(next_code(&s));
        if (!l) { su_count.missing_letters++; su_rect(x + 1, y + 1, 10, 10, colour); x += 12; continue; }
        for (int r = 0; r < 14; r++) for (unsigned b = l->row[r], i = 0; b & 0xffff; b <<= 1, i++) if (b & 0x8000) su_pixel(x + (int)i, y + r, colour);
        x += l->advance;
    }
    return x;
}

void su_text_mid(int y, int colour, const char *s) { su_text((SU_W - su_text_w(s)) / 2, y, colour, s); }

void su_label(int x, int y, int colour, const char *s) {
    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) if (i || j) su_text(x + i, y + j, SU_BLACK, s);
    su_text(x, y, colour, s);
}

int su_small_w(const char *s) { return (int)strlen(s) * 6 - 1; }
int su_small(int x, int y, int colour, const char *s) {
    for (; *s; s++, x += 6) {
        if (*s < 32 || *s > 126) { su_count.missing_letters++; continue; }
        for (int i = 0; i < 5; i++) for (int r = 0; r < 7; r++) if (small[*s - 32][i] >> r & 1) { su_pixel(x + i, y + r, colour); }
    }
    return x;
}

void su_arrow(int x, int y, int size, su_ang heading, int colour) {
    int c = su_cos14(heading), s = su_sin14(heading);
    for (int j = -size; j <= size; j++) for (int i = -size; i <= size; i++) {
        int u = (i * c + j * s) >> 14, w = (-i * s + j * c) >> 14;      // u across, w back along the arrow
        if (w >= -size && w <= size * 2 / 3 && su_abs(u) * 2 <= w + size && !(w > size / 4 && su_abs(u) < w - size / 4)) su_pixel(x + i, y + j, colour);
    }
}

int su_menu_tick(su_menu *m, const su_input *in) {
    if (in->hit[SU_UP]) m->at = (m->at + m->count - 1) % m->count;
    if (in->hit[SU_DOWN]) m->at = (m->at + 1) % m->count;
    return in->click[SU_OK] ? m->at : -1;
}

void su_menu_draw(const su_menu *m, int y, const char *const *entries) {
    for (int i = 0; i < m->count; i++, y += 17) {
        int w = su_text_w(entries[i]) + 16, x = (SU_W - w) / 2;
        if (i == m->at) { su_rect(x + 1, y - 2, w - 2, 16, SU_GOLD); su_rect(x, y - 1, w, 14, SU_GOLD); }
        su_text(x + 8, y, i == m->at ? SU_INK : SU_WHITE, entries[i]);
    }
}
