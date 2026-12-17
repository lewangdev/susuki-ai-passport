// The desktop port. Without --window nothing opens: a run goes as fast as it can and leaves pictures, sound and
// PASS or FAIL lines. The same seed and keys always give the same run.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host.h"

const char *host_saves;
static struct { char name[20]; uint8_t data[1024]; size_t size; } kept[2];      // the game's save and its settings
static uint16_t screen[SU_PX_H][SU_PX_W];
static uint8_t rgb[SU_PX_H][SU_PX_W][3];

static void save_path(char *out, size_t n, const char *game) { snprintf(out, n, "%s/%s.sav", host_saves, game); }
bool su_port_store(const char *game, const void *data, size_t size) {
    if (!host_saves) for (int i = 0; i < 2; i++) if (!kept[i].size || !strcmp(kept[i].name, game)) {
        if (size > sizeof kept[i].data) return false;
        snprintf(kept[i].name, sizeof kept[i].name, "%s", game); memcpy(kept[i].data, data, size); kept[i].size = size; return true;
    }
    if (!host_saves) return false;
    char path[512]; save_path(path, sizeof path, game);
    FILE *f = fopen(path, "wb"); if (!f) return false;
    bool ok = fwrite(data, 1, size, f) == size; return !fclose(f) && ok;
}
size_t su_port_fetch(const char *game, void *data, size_t size) {
    if (!host_saves) {
        for (int i = 0; i < 2; i++) if (kept[i].size && !strcmp(kept[i].name, game) && kept[i].size <= size) { memcpy(data, kept[i].data, kept[i].size); return kept[i].size; }
        return 0;
    }
    char path[512]; save_path(path, sizeof path, game);
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    size_t n = fread(data, 1, size, f); fclose(f); return n;
}

bool host_open(const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) { perror(path); return false; }
    fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
    void *data = malloc((size_t)n); bool ok = data && fread(data, 1, (size_t)n, f) == (size_t)n; fclose(f);
    if (!ok || !su_pack_open(data, (size_t)n)) { fprintf(stderr, "%s: not a pack of this version\n", path); return false; }
    return true;
}

static uint32_t crc(uint32_t c, const uint8_t *p, size_t n) { while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320u ^ c >> 1 : c >> 1; } return c; }
static void be(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static void chunk(FILE *f, const char *type, const uint8_t *d, size_t n) {
    uint8_t b[8]; be(b, (uint32_t)n); memcpy(b + 4, type, 4); fwrite(b, 1, 8, f); fwrite(d, 1, n, f);
    uint32_t c = crc(crc(~0u, b + 4, 4), d, n); be(b, ~c); fwrite(b, 1, 4, f);
}
static bool write_png(const char *path) {
    enum { W = SU_PX_W, H = SU_PX_H, ROW = W * 3 + 1, RAW = ROW * H };
    static uint8_t z[2 + H * (5 + ROW) + 4];
    FILE *f = fopen(path, "wb"); if (!f) { perror(path); return false; }
    size_t n = 0; uint32_t a = 1, b = 0;
    z[n++] = 0x78; z[n++] = 1;
    for (int y = 0; y < H; y++) {           // one stored block a row
        z[n++] = y == H - 1; z[n++] = ROW & 255; z[n++] = ROW >> 8; z[n++] = (uint8_t)~(ROW & 255); z[n++] = (uint8_t)~(ROW >> 8);
        uint8_t *row = z + n; *row = 0; memcpy(row + 1, rgb[y], W * 3); n += ROW;
        for (int i = 0; i < ROW; i++) { a = (a + row[i]) % 65521; b = (b + a) % 65521; }
    }
    be(z + n, b << 16 | a); n += 4;
    uint8_t head[13] = { 0 }; be(head, W); be(head + 4, H); head[8] = 8; head[9] = 2;
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f); chunk(f, "IHDR", head, 13); chunk(f, "IDAT", z, n); chunk(f, "IEND", NULL, 0);
    return !fclose(f);
}
static void to_rgb(void) {
    for (int y = 0; y < SU_PX_H; y++) for (int x = 0; x < SU_PX_W; x++) {
        unsigned p = screen[y][x], r = p >> 11, g = p >> 5 & 63, b = p & 31;
        rgb[y][x][0] = (uint8_t)(r << 3 | r >> 2); rgb[y][x][1] = (uint8_t)(g << 2 | g >> 4); rgb[y][x][2] = (uint8_t)(b << 3 | b >> 2);
    }
}

void host_tilt(uint32_t ms, int x, int y) {
    static int64_t was[3]; static uint32_t then; static int at_x, at_y;
    // A hand takes time: 220 degrees a second. Faster than 512 and a real gyroscope is at the end of its range.
    const int far = then && ms > then && ms - then < 200 ? (int)(ms - then) * 220 * 100 / 30000 + 1 : 0;
    if (far) { x = at_x + su_clamp(x - at_x, -far, far); y = at_y + su_clamp(y - at_y, -far, far); }
    at_x = x; at_y = y;
    su_ang a = (su_ang)(x * 5461 / 100), b = (su_ang)((y + 100) * 5461 / 100);      // held leaning back by 30 degrees
    const int flat = su_cos14(a) / 2, up[3] = { -su_sin14(a) / 2, -(flat * su_sin14(b) >> 14), flat * su_cos14(b) >> 14 };
    // The turn that brings up from where it was to here, and a gyroscope that never quite shows 0.
    int spin[3] = { 100, -70, 40 };
    if (then && ms > then && ms - then < 200) for (int k = 0; k < 3; k++) {
        const int p = (k + 1) % 3, q = (k + 2) % 3;
        spin[k] += su_clamp((int)(((up[p] - was[p]) * up[q] - (up[q] - was[q]) * up[p]) * 64 * 57296 / (8192LL * 8192 * (ms - then))), -30000, 30000);
    }
    for (int k = 0; k < 3; k++) was[k] = up[k];
    then = ms;
    su_feel(ms, up, spin);
}

static void usage(void) {
    puts("Options, after the game's name:\n"
         "  --window             open a window and play (macOS); without it nothing opens\n"
         "  --bench              the stand-in player plays until the game is done; prints PASS or FAIL, exit code 1 on a FAIL\n"
         "  --motion             a Motion model: the stand-in player can tilt it\n"
         "  --ticks N            stop after N ticks, 60 a second (bench: at most 10 minutes)\n"
         "  --scene N            start another scene, for tests and pictures\n"
         "  --seed N             another run of luck (1)\n"
         "  --shot FILE          save the last picture as a 240 x 320 PNG; with --at TICK, the picture of that tick\n"
         "  --shots DIR N        save a picture every N ticks, as DIR/00120.png\n"
         "  --video FILE         film the run at 30 frames a second, with sound (needs ffmpeg)\n"
         "  --wav FILE           save the sound: 16 kHz, mono\n"
         "  --keys FILE          play keys from a file of lines: TICK up|down|ok|none\n"
         "  --record FILE        write the stand-in player's keys in that form\n"
         "  --save DIR           keep saves in this folder (otherwise in memory only)");
}

static void wav_head(FILE *f, uint32_t bytes) {
    uint8_t h[44] = "RIFF....WAVEfmt "; uint32_t v[] = { bytes + 36, 16, 1 | 1 << 16, SU_RATE, SU_RATE * 2, 2 | 16 << 16 };
    memcpy(h + 4, &v[0], 4); memcpy(h + 16, &v[1], 20); memcpy(h + 36, "data", 4); memcpy(h + 40, &bytes, 4);
    fseek(f, 0, SEEK_SET); fwrite(h, 1, 44, f);
}

int main(int argc, char **argv) {
    if (argc < 2) { usage(); return 2; }
    const char *shot = NULL, *shots = NULL, *video = NULL, *wav = NULL, *keys = NULL, *record = NULL;
    bool bench = false, window = false, motion = false; int scene = 0, every = 60, at = -1; long limit = -1; uint32_t seed = 1;
    for (int i = 2; i < argc; i++) {
        const char *a = argv[i]; bool more = i + 1 < argc;
#define IS(name) (!strcmp(a, name) && (more || (fprintf(stderr, "%s needs a value\n", a), exit(2), false)))
        if (!strcmp(a, "--bench")) bench = true; else if (!strcmp(a, "--window")) window = true; else if (!strcmp(a, "--motion")) motion = true;
        else if (!strcmp(a, "--help")) { usage(); return 0; }
        else if (IS("--ticks")) limit = atol(argv[++i]); else if (IS("--scene")) scene = atoi(argv[++i]);
        else if (IS("--seed")) seed = (uint32_t)strtoul(argv[++i], NULL, 0); else if (IS("--shot")) shot = argv[++i];
        else if (IS("--at")) at = atoi(argv[++i]); else if (IS("--video")) video = argv[++i]; else if (IS("--wav")) wav = argv[++i];
        else if (IS("--keys")) keys = argv[++i]; else if (IS("--record")) record = argv[++i]; else if (IS("--save")) host_saves = argv[++i];
        else if (!strcmp(a, "--shots") && i + 2 < argc) { shots = argv[++i]; every = atoi(argv[++i]); if (every < 2) every = 2; }
        else { fprintf(stderr, "did not understand %s\n", a); usage(); return 2; }
    }
    if (!host_open(argv[1])) return 1;
    if (window) {
#ifdef SU_WINDOW
        return host_window(scene, seed);
#else
        fputs("The window is only there on macOS. Use --bench, --shot or --video.\n", stderr); return 2;
#endif
    }
    if (limit < 0) limit = bench ? 36000 : at >= 0 ? at + 2 : 60;
    FILE *film = NULL, *sound = NULL, *script = NULL, *log = NULL; char part[512], cmd[1600];
    if (video) {
        snprintf(part, sizeof part, "%s.part.mp4", video); snprintf(cmd, sizeof cmd, "%s.wav", video); if (!wav) wav = strdup(cmd);
        snprintf(cmd, sizeof cmd, "ffmpeg -v error -y -f rawvideo -pix_fmt rgb24 -s 240x320 -r 30 -i - -c:v libx264 -crf 12 -pix_fmt yuv420p '%s'", part);
        if (!(film = popen(cmd, "w"))) { perror("ffmpeg"); return 1; }
    }
    if (wav) { if (!(sound = fopen(wav, "wb"))) { perror(wav); return 1; } wav_head(sound, 0); }
    if (keys && !(script = fopen(keys, "r"))) { perror(keys); return 1; }
    if (record && !(log = fopen(record, "w"))) { perror(record); return 1; }

    su_set_battery(80);
    su_boot(seed, scene);
    su_filter filter = { -1, -1, 0 };
    uint32_t pictures = 0, hash = 2166136261u, bytes = 0, want_tick = 0, most_px = 0, at_px = 0; uint64_t all_px = 0; int script_key = -1, want_key = -1, logged = -1, owed = 0; bool waiting = false, shown = false;
    long t = 0; bool done = false;
    for (; t < limit && !done; t++) {
        bool raw[SU_KEYS] = { 0 }; int tilt[2] = { 0, 0 }, key = -1;
        if (script) {
            for (;;) {
                char name[8];
                if (!waiting) { if (fscanf(script, "%u %7s", &want_tick, name) != 2) break; want_key = !strcmp(name, "up") ? SU_UP : !strcmp(name, "down") ? SU_DOWN : !strcmp(name, "ok") ? SU_OK : -1; waiting = true; }
                if (want_tick > (uint32_t)t) break;
                script_key = want_key; waiting = false;
            }
            key = script_key;
        } else if (game.autoplay) {
            game.autoplay(raw, tilt);
            for (int k = 0; k < SU_KEYS; k++) if (raw[k]) { key = k; break; }        // one key at a time, as on the board
        }
        if (log && key != logged) { fprintf(log, "%ld %s\n", t, (const char *[]){ "none", "up", "down", "ok" }[key + 1]); logged = key; }
        if (motion && su_abs(tilt[0]) <= 100) host_tilt((uint32_t)(t * 1000 / SU_TICK_HZ) + 1, tilt[0], tilt[1]);
        key = su_filter_tick(&filter, key, t % 3 ? 17 : 16);
        for (int k = 0; k < SU_KEYS; k++) raw[k] = k == key;
        su_step(raw);
        int16_t pcm[SU_RATE / SU_TICK_HZ + 1]; owed += SU_RATE; int n = owed / SU_TICK_HZ; owed %= SU_TICK_HZ;
        su_render_audio(pcm, n);
        for (int i = 0; i < n; i++) hash = (hash ^ (uint16_t)pcm[i]) * 16777619u;
        if (sound) { fwrite(pcm, 2, (size_t)n, sound); bytes += (uint32_t)n * 2; }
        done = bench && game.done && game.done();
        if (t % SU_FRAME_TICKS != SU_FRAME_TICKS - 1 && !done) continue;
        if (su_render()) {
            for (int y = 0; y < SU_PX_H; y += 16) su_scan(y, 16, screen[y]);
            uint32_t px = su_count.pixels + su_count.voxels; all_px += px; if (px > most_px) { most_px = px; at_px = (uint32_t)t; }
        } else memset(screen, 0, sizeof screen);
        pictures++; shown = true;
        for (int i = 0; i < SU_PX_H; i++) for (int x = 0; x < SU_PX_W; x++) hash = (hash ^ screen[i][x]) * 16777619u;
        bool still = shots && (t + 1) % every < SU_FRAME_TICKS, pick = shot && at >= 0 && t >= at && t < at + SU_FRAME_TICKS;
        if (film || still || pick) to_rgb();
        if (film) fwrite(rgb, 1, sizeof rgb, film);
        if (pick && !write_png(shot)) return 1;
        if (still) { char p[600]; snprintf(p, sizeof p, "%s/%05ld.png", shots, t + 1); if (!write_png(p)) return 1; }
    }
    if (shot && at < 0 && shown) { to_rgb(); if (!write_png(shot)) return 1; }
    if (sound) { wav_head(sound, bytes); fclose(sound); }
    if (log) fclose(log);
    if (film) {
        if (pclose(film)) return 1;
        snprintf(cmd, sizeof cmd, "ffmpeg -v error -y -i '%s' -i '%s' -c:v copy -c:a aac -b:a 128k -shortest '%s'", part, wav, video);
        if (system(cmd)) return 1;
        remove(part);
    }
    printf("%ld ticks (%.1f s), %u pictures, hash %08x\n", t, t / 60.0, pictures, hash);
    printf("object pixels a picture: %u on average, %u at most (tick %u)\n", pictures ? (unsigned)(all_px / pictures) : 0, most_px, at_px);
    if (bench) {
        su_check("the run ended by itself", !game.done || done);
        su_check("every letter is in the font", !su_count.missing_letters);
        if (game.report) game.report();
    }
    return su_failed_checks() ? 1 : 0;
}
