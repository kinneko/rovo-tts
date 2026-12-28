#pragma once
#include "esp_err.h"
/* ATOMIC ECHO BASE の音声コーデック(ES8311)とアンプを使える状態にする。I2Sクロックを出してから呼ぶ */
esp_err_t echo_base_init(int sda, int scl);
