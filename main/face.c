/* ATOM S3R の画面 (GC9107, 128x128)。基本命令が共通なので、ESP-IDF 標準の ST7789 ドライバーで動かす
 * 根拠にした資料:
 *   ピンと配線   M5Stack AtomS3R 製品ページの PinMap、回路図 Sch_M5_AtomS3R_V1B_v0.4.1
 *   画面         GalaxyCore GC9107 Datasheet V1.2、Espressif esp_lcd_gc9107 (初期化値)。位置と色の並びは実機で確認
 *   バックライト TI LP5562 Datasheet (SNVS820B) */
#include "face.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_st7789.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "gc9107_init.h"
#include "samples.h"
/* 画面: SPI_MOSI, SPI_SCK, DISP_CS, DISP_RS, DISP_RST */
#define LCD_MOSI 21
#define LCD_SCLK 15
#define LCD_CS   14
#define LCD_DC   42
#define LCD_RST  48
/* バックライト: SYS_SDA, SYS_SCL */
#define BL_SDA 45
#define BL_SCL 0
#define LP5562_ADDR    0x30     /* AD1, AD0 とも GND (回路図, Table 24) */
#define LP5562_ENABLE  0x00
#define LP5562_CONFIG  0x08
#define LP5562_LED_MAP 0x70
#define LP5562_W_PWM   0x0E     /* 画面の照明は W 出力 (PinMap: LCD_BL = LP5562_W) */
#define W 128
#define FACE_H 78
#define BUBBLE_H 50
#define ROWS 16
extern const uint8_t assets[] asm("_binary_assets_bin_start");
static const char *TAG = "face";
static esp_lcd_panel_handle_t panel;
static SemaphoreHandle_t sent;
static uint8_t *line;            /* DMA用。16行分 */
static int now = -1;
static uint32_t id;
static esp_err_t err = ESP_ERR_INVALID_STATE;

static bool on_sent(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *e, void *ctx) { BaseType_t w = pdFALSE; xSemaphoreGiveFromISR(sent, &w); return w; }
static void blit(const uint8_t *p, int y, int h) {
    if (err) return;
    while (h > 0) {
        int r = h < ROWS ? h : ROWS; uint8_t *q = line;
        for (int i = 0; i < r * W / 2; i++, p++) { uint16_t u = PALETTE[*p >> 4], v = PALETTE[*p & 15]; *q++ = u >> 8; *q++ = u; *q++ = v >> 8; *q++ = v; }
        if (esp_lcd_panel_draw_bitmap(panel, 0, y, W, y + r, line)) return;
        xSemaphoreTake(sent, pdMS_TO_TICKS(100));      /* 送り終わるまで line を書き換えない */
        y += r; h -= r;
    }
}
void face_show(int f) { if (f == now) return; now = f; blit(assets + f * (W / 2 * FACE_H), BUBBLE_H, FACE_H); }
void face_bubble(int n) { blit(assets + 4 * (W / 2 * FACE_H) + n * (W / 2 * BUBBLE_H), 0, BUBBLE_H); }
static esp_err_t backlight(uint8_t level) {   /* 手順は LP5562 データシート 7.3.2 */
    i2c_master_bus_handle_t bus; i2c_master_dev_handle_t d; esp_err_t e;
    i2c_master_bus_config_t bc = {.i2c_port = -1, .sda_io_num = BL_SDA, .scl_io_num = BL_SCL, .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = true};
    i2c_device_config_t dc = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = LP5562_ADDR, .scl_speed_hz = 100000};
    if ((e = i2c_new_master_bus(&bc, &bus)) || (e = i2c_master_bus_add_device(bus, &dc, &d))) return e;
    const uint8_t v[][2] = {
        {LP5562_ENABLE, 0x40},      /* CHIP_EN。この後 500us 以上待つ */
        {LP5562_CONFIG, 0x41},      /* PWM 558Hz (M5Stackの推奨は500Hz), 内蔵クロック */
        {LP5562_LED_MAP, 0x00},     /* 全出力を I2C の PWM レジスタで制御 */
        {LP5562_W_PWM, level},
    };
    for (int i = 0; i < 4; i++) { if ((e = i2c_master_transmit(d, v[i], 2, 100))) return e; vTaskDelay(1); }
    return ESP_OK;
}
/* 画面部品のIDを読む。読み出し線がないので、SPIを使い始める前に MOSI を入出力兼用で1ビットずつ動かす。
 * 命令 DAh, DBh, DCh (Read ID1-3) は GC9107 と ST7735S のデータシートに共通 */
static uint8_t read_reg(uint8_t c) {
    uint8_t v = 0;
    gpio_set_direction(LCD_MOSI, GPIO_MODE_OUTPUT);
    gpio_set_level(LCD_SCLK, 0); gpio_set_level(LCD_DC, 0); gpio_set_level(LCD_CS, 0);
    for (int i = 7; i >= 0; i--) { gpio_set_level(LCD_MOSI, c >> i & 1); esp_rom_delay_us(1); gpio_set_level(LCD_SCLK, 1); esp_rom_delay_us(1); if (!i) gpio_set_direction(LCD_MOSI, GPIO_MODE_INPUT); gpio_set_level(LCD_SCLK, 0); }
    gpio_set_level(LCD_DC, 1);
    for (int i = 0; i < 8; i++) { esp_rom_delay_us(1); v = v << 1 | gpio_get_level(LCD_MOSI); gpio_set_level(LCD_SCLK, 1); esp_rom_delay_us(1); gpio_set_level(LCD_SCLK, 0); }
    gpio_set_level(LCD_CS, 1); esp_rom_delay_us(1);
    return v;
}
static uint32_t read_id(void) {
    const int out[] = {LCD_SCLK, LCD_CS, LCD_DC, LCD_RST};
    for (int i = 0; i < 4; i++) { gpio_reset_pin(out[i]); gpio_set_level(out[i], out[i] != LCD_SCLK); gpio_set_direction(out[i], GPIO_MODE_OUTPUT); }
    gpio_reset_pin(LCD_MOSI);
    gpio_set_level(LCD_RST, 0); vTaskDelay(2); gpio_set_level(LCD_RST, 1); vTaskDelay(pdMS_TO_TICKS(120) + 1);
    uint32_t a = read_reg(0xDA), b = read_reg(0xDB), c = read_reg(0xDC);
    return a << 16 | b << 8 | c;
}
uint32_t face_id(void) { return id; }
esp_err_t face_init(void) {
    id = read_id();
    esp_lcd_panel_io_handle_t io;
    spi_bus_config_t bc = {.sclk_io_num = LCD_SCLK, .mosi_io_num = LCD_MOSI, .miso_io_num = -1, .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = ROWS * W * 2};
    esp_lcd_panel_io_spi_config_t ic = {.cs_gpio_num = LCD_CS, .dc_gpio_num = LCD_DC, .spi_mode = 0, .pclk_hz = 40000000, .trans_queue_depth = 4, .on_color_trans_done = on_sent, .lcd_cmd_bits = 8, .lcd_param_bits = 8};
    esp_lcd_panel_dev_config_t pc = {.reset_gpio_num = LCD_RST, .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR, .bits_per_pixel = 16};
    sent = xSemaphoreCreateBinary(); line = heap_caps_malloc(ROWS * W * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!sent || !line) return ESP_ERR_NO_MEM;
    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI3_HOST, &bc, SPI_DMA_CH_AUTO), TAG, "SPI");
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi(SPI3_HOST, &ic, &io), TAG, "SPI");
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_st7789(io, &pc, &panel), TAG, "GC9107");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(panel), TAG, "GC9107");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(panel), TAG, "GC9107");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_invert_color(panel, false), TAG, "GC9107");
    for (int i = 0; i < sizeof GC9107_INIT / sizeof *GC9107_INIT; i++)          /* 電圧や表示範囲の設定 */
        ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, GC9107_INIT[i].cmd, GC9107_INIT[i].data, GC9107_INIT[i].len), TAG, "GC9107");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_set_gap(panel, 0, 160 - 128), TAG, "GC9107");    /* メモリ160行のうち、画面に出るのは後ろの128行 */
    err = ESP_OK; face_show(FACE_CLOSED); face_bubble(0);
    ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(panel, true), TAG, "GC9107");
    return backlight(128);                 /* 絵を送ってから点灯する */
}
