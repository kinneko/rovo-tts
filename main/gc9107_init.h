/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * espressif/esp_lcd_gc9107 2.0.0 の vendor_specific_init_default から値を取り出したもの。
 * 変更点: 配列の形を変え、反転・スリープ解除・表示開始の命令を除き、先頭に FEh, EFh を加えた
 * (GC9107 データシート 6.3.1, 6.3.2: 内部レジスタへの書き込みを許可する)。
 * 階調 (F0h, F1h) は部品の値だと明るい色が白くつぶれたので送らず、GC9107 本体の初期値を使う。
 */
static const struct { uint8_t cmd, len, data[1]; } GC9107_INIT[] = {
    {0xFE, 0, {0}},
    {0xEF, 0, {0}},
    {0xB0, 1, {0xC0}},
    {0xB2, 1, {0x2F}},
    {0xB3, 1, {0x03}},
    {0xB6, 1, {0x19}},
    {0xB7, 1, {0x01}},
    {0xAC, 1, {0xCB}},
    {0xAB, 1, {0x0E}},
    {0xB4, 1, {0x04}},
    {0xA8, 1, {0x19}},
    {0xB8, 1, {0x08}},
    {0xE8, 1, {0x24}},
    {0xE9, 1, {0x48}},
    {0xEA, 1, {0x22}},
    {0xC6, 1, {0x30}},
    {0xC7, 1, {0x18}},
};
