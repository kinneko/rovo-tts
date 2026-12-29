/* rovo-tts 実機デモ: シリアルから1行受け取って話す。UART0 と USB Serial/JTAG の両方で使える */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "driver/i2s_std.h"
#include "driver/uart.h"
#include "driver/usb_serial_jtag.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "rovo_tts.h"
#include "echo_base.h"
#include "driver/gpio.h"
#ifdef CONFIG_DEMO_ATOMS3R
#include "face.h"
#include "samples.h"
#define BUTTON 41
#endif

#ifdef CONFIG_DEMO_ATOMS3R
static esp_err_t panel_err;
#define PANEL esp_err_to_name(panel_err)
#define PANEL_ID (unsigned)face_id()
#else
#define PANEL "なし"
#define PANEL_ID 0u
#endif
#define BLK 240                         /* 10ms */
enum { PORT_UART, PORT_USB, PORT_N };
static rovo_t tts;
static float f0, speed, accent, natural;
static int voice;
static const char *tag = "OK";          /* 結果の先頭。ボタンで話したときは BTN */
static int port;                        /* 返事を返す先 */
static int volume = CONFIG_DEMO_VOLUME;
static esp_err_t audio_err;

static void put(const char *s, size_t n) {
    if (port == PORT_UART) { uart_write_bytes(UART_NUM_0, s, n); return; }
    while (n) { int k = usb_serial_jtag_write_bytes(s, n > 256 ? 256 : n, pdMS_TO_TICKS(200)); if (k <= 0) return; s += k; n -= k; }
}
static void __attribute__((format(printf, 1, 2))) say(const char *f, ...) {
    char b[384]; va_list a; va_start(a, f); int n = vsnprintf(b, sizeof b, f, a); va_end(a);
    if (n > 0) put(b, n < (int)sizeof b ? n : (int)sizeof b - 1);
}

#ifndef CONFIG_DEMO_NONE
static i2s_chan_handle_t tx;
static void audio_init(void) {
    i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    cc.dma_desc_num = 6; cc.dma_frame_num = BLK; cc.auto_clear = true;
    ESP_ERROR_CHECK(i2s_new_channel(&cc, &tx, NULL));
    i2s_std_config_t sc = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(ROVO_FS),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = I2S_GPIO_UNUSED, .bclk = CONFIG_DEMO_BCLK, .ws = CONFIG_DEMO_WS, .dout = CONFIG_DEMO_DOUT, .din = I2S_GPIO_UNUSED},
    };
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx, &sc));
    ESP_ERROR_CHECK(i2s_channel_enable(tx));
#ifdef CONFIG_DEMO_ECHO_BASE
    audio_err = echo_base_init(CONFIG_DEMO_SDA, CONFIG_DEMO_SCL);
#endif
}
static void audio_write(const int16_t *x, int n) {
    static int32_t st[BLK * 2]; size_t w;
    for (int i = 0; i < n; i++) st[2*i] = st[2*i+1] = x[i] * volume / 100 * 65536;
    i2s_channel_write(tx, st, n * 8, &w, pdMS_TO_TICKS(1000));
}
#else
static void audio_init(void) {}
static void audio_write(const int16_t *x, int n) { (void)x; (void)n; }
#endif

static void b64(const uint8_t *p, int n) {
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    static char o[BLK * 2 / 3 * 4 + 8]; int k = 0;
    for (int i = 0; i < n; i += 3) {
        uint32_t v = p[i] << 16 | (i+1 < n ? p[i+1] << 8 : 0) | (i+2 < n ? p[i+2] : 0);
        o[k++] = T[v >> 18]; o[k++] = T[v >> 12 & 63]; o[k++] = i+1 < n ? T[v >> 6 & 63] : '='; o[k++] = i+2 < n ? T[v & 63] : '=';
    }
    o[k++] = '\n'; put(o, k);
}
enum { PLAY, WAV, BENCH };
#ifdef CONFIG_DEMO_ATOMS3R
static void mouth(const int16_t *x, int n) {     /* 声の大きさで口を動かす。約60msごと */
    static int peak, cnt;
    for (int i = 0; i < n; i++) if (abs(x[i]) > peak) peak = abs(x[i]);
    if (++cnt >= 6) { face_show(peak > 5000 ? FACE_OPEN : peak > 1200 ? FACE_HALF : FACE_CLOSED); peak = cnt = 0; }
}
#endif
static void speak(const char *t, int mode, int vo) {
    static int16_t b[BLK];
    rovo_set_voice(&tts, vo); if (vo == voice) tts.f0_base = f0;   /* 声の高さの設定は、選んでいる声だけに効く */
    tts.speed = speed; tts.accent = accent; tts.natural = natural;
    int64_t a = esp_timer_get_time(); int r = rovo_set_text(&tts, t); int64_t plan = esp_timer_get_time() - a;
    if (r < 0) { say("ERR %d: かなとアクセント記号だけで入力してください\n", r); return; }
    if (mode == WAV) say("PCM %d\n", ROVO_FS);
    int64_t sum = 0, mx = 0; int n = 0, k;
    for (;;) {
        a = esp_timer_get_time(); k = rovo_render(&tts, b, BLK); a = esp_timer_get_time() - a;
        if (k <= 0) break;
        sum += a; if (a > mx) mx = a;
        n += k;
        if (mode == PLAY) {
#ifdef CONFIG_DEMO_ATOMS3R
            mouth(b, k);
#endif
            audio_write(b, k);
        }
        else if (mode == WAV) b64((uint8_t *)b, k * 2);
        if (mode != PLAY && n % (BLK * 20) == 0) vTaskDelay(1);       /* 監視タイマのため他へ譲る */
    }
#ifdef CONFIG_DEMO_ATOMS3R
    if (mode == PLAY) face_show(FACE_CLOSED);
#endif
    if (mode == WAV) say("END\n");
    float s = (float)n / ROVO_FS;
    say("%s 音声%.2f秒 合成%.0fms RTF=%.3f 10msあたり最大%.2fms 解析%.2fms\n", tag, s, sum / 1e3, sum / 1e6 / s, mx / 1e3, plan / 1e3);
}
#ifdef CONFIG_DEMO_ATOMS3R
static void next_sample(void) {                  /* 1回ごとに1つ。同じ文を女声、次に男声で話す */
    static int i; int n = i / 2, male = i % 2; i = (i + 1) % (int)(2 * (sizeof SAMPLES / sizeof *SAMPLES));
    face_bubble(n + 1); say("サンプル%d(%s): %s\n", n + 1, male ? "男声" : "女声", SAMPLES[n]);
    speak(SAMPLES[n], PLAY, male ? ROVO_MALE : ROVO_FEMALE); face_bubble(0);
}
static void idle(void) {                         /* ボタンの監視と、まばたき */
    static int down; static int64_t blink; int64_t t = esp_timer_get_time();
    if (gpio_get_level(BUTTON)) down = 0;
    else if (down < 3 && ++down == 2) { tag = "BTN"; next_sample(); tag = "OK"; }   /* 2回続けて押されていたら1回だけ反応 */
    if (t > blink + 3500000) blink = t;
    face_show(t < blink + 150000 ? FACE_BLINK : FACE_CLOSED);
}
#endif
static void help(void) {
    say("\nrovo-tts: かなを1行送ると話します。例: こんにちわ。ろぼ'っとです。\n"
        "  ' アクセント核  / 句の境界  、。 ポーズ  ? 疑問\n"
        "  :bench 速度測定   :wav かな 波形をPCへ送る   :info 状態   :next 次のサンプル   :help\n"
        "  :voice f 女声 / m 男声   :f0 215   :speed 1.0   :accent 1.0   :natural 1.0   :vol 50   :reset\n");
}
static void defaults(void) { voice = ROVO_FEMALE; rovo_set_voice(&tts, voice); f0 = tts.f0_base; speed = tts.speed; accent = tts.accent; natural = tts.natural; }
static void set(const char *n, float *v, float lo, float hi, const char *s) {
    char *e; float x = strtof(s, &e);
    if (e == s || !(x >= lo && x <= hi)) { say("ERR %s は %.1f から %.1f で指定してください\n", n, lo, hi); return; }
    *v = x; say("OK %s=%.2f\n", n, x);
}
static void line(char *s) {
    while (*s == ' ') s++;
    size_t n = strlen(s); while (n && s[n-1] == ' ') s[--n] = 0;
    if (!n) return;
    if (*s != ':') { speak(s, PLAY, voice); return; }
    char *a = strchr(s, ' '); if (a) *a++ = 0; else a = s + n;
    if (!strcmp(s, ":wav")) speak(a, WAV, voice);
    else if (!strcmp(s, ":bench")) {
        speak("めがねを/ふくぬ'のを/さがしている。", BENCH, voice);
        speak("しろ'いとりが/みずう'みの/うえを/とんでいる。", BENCH, voice);
    }
    else if (!strcmp(s, ":voice")) {
        if ((*a != 'f' && *a != 'm') || a[1]) { say("ERR voice は f (女声) か m (男声) で指定してください\n"); return; }
        voice = *a == 'm' ? ROVO_MALE : ROVO_FEMALE; rovo_set_voice(&tts, voice); f0 = tts.f0_base; say("OK voice=%s f0=%.0f\n", a, f0);
    }
    else if (!strcmp(s, ":f0")) set("f0", &f0, 40, 400, a);
    else if (!strcmp(s, ":speed")) set("speed", &speed, .4f, 3, a);
    else if (!strcmp(s, ":accent")) set("accent", &accent, 0, 3, a);
    else if (!strcmp(s, ":natural")) set("natural", &natural, 0, 2, a);
    else if (!strcmp(s, ":vol")) { float v = volume; set("vol", &v, 0, 100, a); volume = (int)v; }
    else if (!strcmp(s, ":reset")) { defaults(); say("OK\n"); }
#ifdef CONFIG_DEMO_ATOMS3R
    else if (!strcmp(s, ":next")) next_sample();
#endif
    else if (!strcmp(s, ":info")) say("OK 音声出力:%s 画面:%s(ID %06X) 作業領域%u スタック残り最小%u 内蔵RAM空き%u バイト\n", esp_err_to_name(audio_err), PANEL, PANEL_ID, (unsigned)sizeof tts, (unsigned)uxTaskGetStackHighWaterMark(NULL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    else { help(); say(strcmp(s, ":help") ? "ERR 知らない命令です\n" : "OK\n"); }
}
void app_main(void) {
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 2048, 0, 0, NULL, 0));
    usb_serial_jtag_driver_config_t uc = {.tx_buffer_size = 4096, .rx_buffer_size = 1024};
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&uc));
#ifdef CONFIG_DEMO_ATOMS3R
    gpio_config_t g = {.pin_bit_mask = 1ULL << BUTTON, .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE};
    ESP_ERROR_CHECK(gpio_config(&g)); panel_err = face_init();
#endif
    audio_init(); defaults();
    for (port = 0; port < PORT_N; port++) { help(); if (audio_err) say("ERR 音声出力を初期化できません: %s\n", esp_err_to_name(audio_err)); say("READY\n"); }
    port = PORT_USB;
#ifndef CONFIG_DEMO_ATOMS3R
    speak("こんにちわ。ろぼ'っとです。", PLAY, voice);
#endif
    static char buf[PORT_N][768]; static int len[PORT_N]; static bool over[PORT_N];
    for (;;) {
#ifdef CONFIG_DEMO_ATOMS3R
        idle();
#endif
        for (int p = 0; p < PORT_N; p++) {
            char c;
            while ((p == PORT_UART ? uart_read_bytes(UART_NUM_0, &c, 1, 1) : usb_serial_jtag_read_bytes(&c, 1, 1)) > 0) {
                port = p;
                if (c != '\n' && c != '\r') { if (len[p] < (int)sizeof buf[p] - 1) buf[p][len[p]++] = c; else over[p] = true; continue; }
                buf[p][len[p]] = 0;
                if (over[p]) say("ERR 1行が長すぎます\n"); else line(buf[p]);
                len[p] = 0; over[p] = false;
            }
        }
    }
}
