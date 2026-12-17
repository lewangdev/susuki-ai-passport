// The AI Passport port. This task owns the game and the screen; one worker owns the sound, another the sensors.
#include <stdatomic.h>
#include <string.h>
#include "bsp_audio.h"
#include "bsp_battery.h"
#include "bsp_button.h"
#include "bsp_display.h"
#include "bsp_motion.h"
#include "bsp_pins.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "key_guard.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "su_internal.h"

static const char *TAG = "susuki";
enum { ROWS = 16, TICK_US = 1000000 / SU_TICK_HZ, BACKLIGHT = 80 };
_Static_assert(SU_PX_W == BSP_LCD_W && SU_PX_H == BSP_LCD_H, "the picture must fill the screen");
extern const uint8_t su_pack_data[], su_pack_end[];

// ---- screen: two strips, one being sent while the next is lit. What time is left goes into the next picture's ground -----------------------------------------------------
static WORD_ALIGNED_ATTR uint16_t s_strip[2][SU_PX_W * ROWS];
static StaticSemaphore_t s_sent_mem;
static SemaphoreHandle_t s_sent;

static bool IRAM_ATTR on_sent(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *e, void *ctx) {
    (void)io; (void)e;
    BaseType_t wake = pdFALSE;
    xSemaphoreGiveFromISR((SemaphoreHandle_t)ctx, &wake);
    // IDF 5.5.3's SPI backend ignores the result, so yield here: the next strip then starts at once.
    if (wake) portYIELD_FROM_ISR();
    return wake == pdTRUE;
}

static esp_err_t show(void) {
    bool busy = false;
    for (int y = 0, n = 0; y < SU_PX_H; y += ROWS, n ^= 1) {
        su_scan(y, ROWS, s_strip[n]);
        if (busy && xSemaphoreTake(s_sent, pdMS_TO_TICKS(100)) != pdTRUE) return ESP_ERR_TIMEOUT;
        esp_err_t err = esp_lcd_panel_draw_bitmap(bsp_display_panel(), 0, y, BSP_LCD_W, y + ROWS, s_strip[n]);
        if (err != ESP_OK) return err;
        busy = true;
        su_ahead(y + ROWS);
    }
    return xSemaphoreTake(s_sent, pdMS_TO_TICKS(100)) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}

// ---- keys. The callback runs in the timer task: it only writes flags ----------------------------------------------
static atomic_int s_key = -1;
static atomic_uint s_tapped;        // bits of keys pressed since the last tick, so a short press is never lost
static key_guard_t s_guard;

static void on_key(bsp_btn_t btn, bsp_btn_ev_t ev, void *user) {
    (void)user;
    if (key_guard_consume(&s_guard, ev == BSP_BTN_RELEASE, esp_timer_get_time())) return;
    int k = btn == BSP_BTN_UP ? SU_UP : btn == BSP_BTN_DOWN ? SU_DOWN : SU_OK;
    if (ev == BSP_BTN_PRESS) { atomic_store(&s_key, k); atomic_fetch_or(&s_tapped, 1u << k); }
    else if (ev == BSP_BTN_RELEASE) { int was = k; atomic_compare_exchange_strong(&s_key, &was, -1); }
}

static void keys_start(void) {
    key_guard_arm(&s_guard, esp_timer_get_time(), 10000000);      // a key held since power-on does nothing
    esp_err_t err = bsp_button_init(on_key, NULL);
    if (err == ESP_OK) key_guard_sync_released(&s_guard, bsp_button_read_mv() >= BSP_BTN_MV_RELEASED_MIN);
    else ESP_LOGW(TAG, "No buttons: %s", esp_err_to_name(err));
}

// ---- sound --------------------------------------------------------------------------------------------------------
static void sound_task(void *arg) {
    (void)arg;
    static int16_t pcm[256];
    esp_err_t err = bsp_audio_init();
    if (err == ESP_OK) { bsp_audio_set_volume(70); err = bsp_audio_set_format(SU_RATE, 16, 1); }
    while (err == ESP_OK) { su_render_audio(pcm, 256); err = bsp_audio_write(pcm, sizeof pcm); }
    ESP_LOGW(TAG, "No sound: %s", esp_err_to_name(err));
    (void)bsp_audio_sleep();
    vTaskDelete(NULL);
}

// ---- battery and, on Motion models, the way it is held --------------------------------------------------------------
static atomic_int s_battery = -1;
typedef struct { uint32_t ms; int16_t right, top, front; } feel;
static QueueHandle_t s_feel;                                       // one sample: a newer one replaces it

static int16_t neg(int16_t v) { return v == INT16_MIN ? INT16_MAX : (int16_t)-v; }

static void sensor_task(void *arg) {
    (void)arg;
    esp_err_t err = bsp_battery_init();
    const bool gauge = err == ESP_OK || err == ESP_ERR_TIMEOUT;
    bool motion = bsp_motion_init(BSP_MOTION_ACCEL) == ESP_OK;
    ESP_LOGI(TAG, "Battery gauge: %s, motion sensor: %s", gauge ? "yes" : "no", motion ? "yes" : "no");
    xTaskCreate(sound_task, "sound", 4096, NULL, tskIDLE_PRIORITY + 4, NULL);       // the bus is set up: sound may use it
    int64_t asked = -60000000;
    for (;;) {
        int64_t now = esp_timer_get_time();
        if (gauge && now - asked > 15000000) { asked = now; atomic_store(&s_battery, bsp_battery_soc()); }
        if (!motion) { vTaskDelay(pdMS_TO_TICKS(1000)); continue; }
        bsp_motion_sample_t s;
        // ESP_OK is always a fresh sample. The screen's right, top and front are the sensor's Y, X and -Z.
        if (bsp_motion_read(&s) == ESP_OK) xQueueOverwrite(s_feel, (&(feel){ (uint32_t)(now / 1000), neg(s.accel[1]), neg(s.accel[0]), neg(s.accel[2]) }));
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

// ---- saves: one block in the game's own NVS namespace --------------------------------------------------------------
static bool s_nvs;
bool su_port_store(const char *name, const void *data, size_t size) {
#ifdef SU_DEMO
    return true;                                                   // a demo leaves the player's saves alone
#endif
    nvs_handle_t h;
    if (!s_nvs || nvs_open(name, NVS_READWRITE, &h) != ESP_OK) return false;
    bool ok = nvs_set_blob(h, "save", data, size) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    if (!ok) ESP_LOGW(TAG, "Not saved");
    return ok;
}
size_t su_port_fetch(const char *name, void *data, size_t size) {
    nvs_handle_t h;
    if (!s_nvs || nvs_open(name, NVS_READONLY, &h) != ESP_OK) return 0;
    if (nvs_get_blob(h, "save", data, &size) != ESP_OK) size = 0;
    nvs_close(h);
    return size;
}

// ---- the loop -------------------------------------------------------------------------------------------------------
static esp_err_t play(void) {
    int64_t next = esp_timer_get_time(), since = next, busy = 0, most = 0;
    unsigned pictures = 0, late = 0, over = 0; bool lit = false, first = true, ready = false;
    for (;;) {
        for (int i = 0; i < SU_FRAME_TICKS; i++) {
            int k = atomic_load(&s_key); unsigned taps = atomic_exchange(&s_tapped, 0); bool raw[SU_KEYS] = { false };
            if (k >= 0) raw[k] = true; else for (int n = 0; n < SU_KEYS; n++) if (taps >> n & 1) { raw[n] = true; break; }
#ifdef SU_DEMO
            // SU_DEMO=1 ./susuki firmware NAME: the stand-in player plays on the device, to measure real pictures.
            static su_filter f = { -1, -1, 0 };
            bool want[SU_KEYS] = { false }; int lean[2] = { 0, 0 }; k = -1; (void)taps;
            if (game.autoplay) game.autoplay(want, lean);
            for (int n = SU_KEYS - 1; n >= 0; n--) if (want[n]) k = n;
            k = su_filter_tick(&f, k, 17);
            for (int n = 0; n < SU_KEYS; n++) raw[n] = n == k;
            if (game.done && game.done()) { static bool told; if (!told) ESP_LOGI(TAG, "Demo: the run is over"); told = true; }
#endif
            feel held;
            if (xQueueReceive(s_feel, &held, 0) == pdTRUE) su_feel(held.ms, held.right, held.top, held.front);
            su_set_battery(atomic_load(&s_battery));
            su_step(raw);
        }
        int64_t began = esp_timer_get_time();
        // The last picture goes out while the ground of the next one is drawn behind it, then the rest of the next.
        if (ready) { esp_err_t err = show(); if (err != ESP_OK) return err; pictures++; }
        if (ready != lit) { bsp_display_backlight(ready ? BACKLIGHT : 0); lit = ready; }
        ready = su_render();
        if (first && lit) { first = false; keys_start(); if (xTaskCreate(sensor_task, "sensors", 4096, NULL, tskIDLE_PRIORITY + 3, NULL) != pdPASS) ESP_LOGW(TAG, "No memory for sensors and sound"); next = esp_timer_get_time(); }
        int64_t now = esp_timer_get_time();
        busy += now - began; if (now - began > most) most = now - began;
        over += now - began > TICK_US * SU_FRAME_TICKS;
        next += TICK_US * SU_FRAME_TICKS;
        if (next > now) vTaskDelay(pdMS_TO_TICKS((next - now + 999) / 1000));
        else { late++; if (now - next > 100000) next = now; vTaskDelay(1); }      // after a long stop do not race to catch up
        if (now - since >= 10000000) {
            ESP_LOGI(TAG, "%u.%u pictures/s, %u ms each (%u at most), %u over budget, %u late, %u object px, %u blades, free heap %u B (least %u B)", (unsigned)(pictures * 1000000ull / (unsigned)(now - since)), (unsigned)(pictures * 10000000ull / (unsigned)(now - since) % 10),
                pictures ? (unsigned)(busy / pictures / 1000) : 0, (unsigned)(most / 1000), over, late, (unsigned)(su_count.pixels + su_count.voxels / 2), (unsigned)su_count.blades, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
            since = now; busy = most = 0; pictures = late = over = 0;
        }
    }
}

void app_main(void) {
    ESP_LOGI(TAG, "%s", game.title);
    esp_err_t err = nvs_flash_init();
    s_nvs = err == ESP_OK;                                         // never erase it to recover: other data lives there
    if (!s_nvs) ESP_LOGW(TAG, "No saves: %s", esp_err_to_name(err));
    if (!su_pack_open(su_pack_data, (size_t)(su_pack_end - su_pack_data))) { ESP_LOGE(TAG, "The pack is of another version"); return; }
    err = bsp_display_init();
    if (err == ESP_OK) {
        s_sent = xSemaphoreCreateBinaryStatic(&s_sent_mem);
        const esp_lcd_panel_io_callbacks_t cb = { .on_color_trans_done = on_sent };
        err = esp_lcd_panel_io_register_event_callbacks(bsp_display_io(), &cb, s_sent);
    }
    if (err == ESP_OK) {
        su_big_endian = true;
        vTaskPrioritySet(NULL, tskIDLE_PRIORITY + 2);
        static StaticQueue_t queue; static uint8_t slot[sizeof(feel)];
        s_feel = xQueueCreateStatic(1, sizeof(feel), slot, &queue);
        su_boot(esp_random(), 0);
        err = play();
    }
    ESP_LOGE(TAG, "Screen stopped: %s", esp_err_to_name(err));
}
