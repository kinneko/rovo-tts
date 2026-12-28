/* ATOMIC ECHO BASE: ES8311 (I2C 0x18) と、アンプの消音を握る I/O拡張 PI4IOE5V6408 (I2C 0x43)
 * レジスタ値は Espressif の es8311 部品 (Apache-2.0) の 24kHz・BCLK 1.536MHz の設定に合わせた */
#include "echo_base.h"
#include "driver/i2c_master.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
static const char *TAG = "echo_base";
typedef struct { uint8_t reg, val; } rv_t;
static const rv_t CODEC[] = {
    {0x01, 0xBF},                       /* 全クロック有効。MCLKはBCLKから作る(MCLK配線なし) */
    {0x02, 0x10},                       /* 4逓倍 */
    {0x03, 0x10}, {0x04, 0x10}, {0x05, 0x00}, {0x06, 0x03}, {0x07, 0x00}, {0x08, 0xFF},
    {0x09, 0x10}, {0x0A, 0x10},         /* I2S, 32bit */
    {0x0D, 0x01}, {0x0E, 0x02}, {0x12, 0x00}, {0x13, 0x10}, {0x1C, 0x6A}, {0x37, 0x08},
    {0x32, 0xBF},                       /* DAC音量 0dB。音量調整は波形側で行う */
};
static const rv_t IOEXP[] = {{0x07, 0x00}, {0x0D, 0xFF}, {0x03, 0x6E}, {0x05, 0xFF}};   /* 出力設定, 消音解除 */
static esp_err_t wr(i2c_master_dev_handle_t d, uint8_t r, uint8_t v) { uint8_t b[2] = {r, v}; return i2c_master_transmit(d, b, 2, 100); }

esp_err_t echo_base_init(int sda, int scl) {
    i2c_master_bus_handle_t bus; i2c_master_dev_handle_t es, io;
    i2c_master_bus_config_t bc = {.i2c_port = -1, .sda_io_num = sda, .scl_io_num = scl, .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = true};
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bc, &bus), TAG, "I2C");
    i2c_device_config_t dc = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = 0x18, .scl_speed_hz = 100000};
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &dc, &es), TAG, "ES8311");
    dc.device_address = 0x43;
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &dc, &io), TAG, "PI4IOE");
    ESP_RETURN_ON_ERROR(wr(es, 0x00, 0x1F), TAG, "ES8311が応答しません");
    vTaskDelay(pdMS_TO_TICKS(20));
    ESP_RETURN_ON_ERROR(wr(es, 0x00, 0x00), TAG, "ES8311");
    ESP_RETURN_ON_ERROR(wr(es, 0x00, 0x80), TAG, "ES8311");
    for (int i = 0; i < sizeof CODEC / sizeof *CODEC; i++) ESP_RETURN_ON_ERROR(wr(es, CODEC[i].reg, CODEC[i].val), TAG, "ES8311");
    for (int i = 0; i < sizeof IOEXP / sizeof *IOEXP; i++) ESP_RETURN_ON_ERROR(wr(io, IOEXP[i].reg, IOEXP[i].val), TAG, "PI4IOEが応答しません");
    return ESP_OK;
}
