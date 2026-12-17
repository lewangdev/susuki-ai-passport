// For ./susuki perf: no board, only the engine and the game in an emulated ESP32-C3. The stand-in player plays and
// the instructions of each part of a picture are counted. The emulator knows nothing of flash cache misses, so the
// chip needs more cycles than this; docs/device.md says how the numbers are used.
#include <stdio.h>
#include "esp_attr.h"
#include "esp_cpu.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "su_internal.h"

extern const uint8_t su_pack_data[], su_pack_end[];
bool su_port_store(const char *g, const void *d, size_t n) { (void)g; (void)d; (void)n; return true; }
size_t su_port_fetch(const char *g, void *d, size_t n) { (void)g; (void)d; (void)n; return 0; }

typedef struct { uint64_t sum; uint32_t most; } cost;
static void add(cost *c, uint32_t n) { c->sum += n; if (n > c->most) c->most = n; }
static WORD_ALIGNED_ATTR uint16_t strip[SU_PX_W * 16];
static int16_t pcm[256];

void app_main(void) {
    if (!su_pack_open(su_pack_data, (size_t)(su_pack_end - su_pack_data))) { puts("PERF bad pack"); return; }
    // How the counter moves in this emulator: 100,000 instructions that do nothing.
    uint32_t t0 = esp_cpu_get_cycle_count();
    for (int i = 0; i < 100; i++) __asm__ volatile(".rept 998\n nop\n .endr");
    printf("PERF unit %lu\n", (unsigned long)(esp_cpu_get_cycle_count() - t0));
    su_big_endian = true;
    su_boot(1, 0);
    su_filter f = { -1, -1, 0 };
    cost tick = { 0 }, ahead = { 0 }, draw = { 0 }, scan = { 0 }, sound = { 0 }, all = { 0 };
    const int pictures = 900;
    for (int n = 0; n < pictures; n++) {
        uint32_t whole = 0, t = esp_cpu_get_cycle_count(), u;
        for (int k = 0; k < SU_FRAME_TICKS; k++) {
            bool raw[SU_KEYS] = { 0 }; int tilt[2] = { 0 }, key = -1;
            if (game.autoplay) game.autoplay(raw, tilt);
            for (int i = 0; i < SU_KEYS; i++) if (raw[i]) { key = i; break; }
            key = su_filter_tick(&f, key, 17);
            for (int i = 0; i < SU_KEYS; i++) raw[i] = i == key;
            t = esp_cpu_get_cycle_count(); su_step(raw); u = esp_cpu_get_cycle_count() - t; add(&tick, u); whole += u;
        }
        uint32_t lit = 0, early = 0;                              // as the device does it: the last picture goes out, and the next one's ground is drawn behind it
        if (n) for (int y = 0; y < SU_PX_H; y += 16) {
            t = esp_cpu_get_cycle_count(); su_scan(y, 16, strip); u = esp_cpu_get_cycle_count(); lit += u - t; su_ahead(y + 16); early += esp_cpu_get_cycle_count() - u;
        }
        add(&scan, lit); add(&ahead, early); whole += lit + early;
        t = esp_cpu_get_cycle_count(); su_render(); u = esp_cpu_get_cycle_count() - t; add(&draw, u); whole += u;
        t = esp_cpu_get_cycle_count(); su_render_audio(pcm, 256); u = esp_cpu_get_cycle_count() - t; add(&sound, u);
        add(&all, whole + u * 2);
        if (n % 50 == 49) vTaskDelay(1);
    }
    const struct { const char *name; cost *c; int per; } rows[] = { { "tick", &tick, SU_FRAME_TICKS }, { "scan", &scan, 1 }, { "ground", &ahead, 1 }, { "draw", &draw, 1 }, { "sound", &sound, 1 }, { "picture", &all, 1 } };
    for (int i = 0; i < 6; i++) printf("PERF %s %lu %lu\n", rows[i].name, (unsigned long)(rows[i].c->sum / (uint64_t)(pictures * rows[i].per)), (unsigned long)rows[i].c->most);
    puts("PERF end");
}
