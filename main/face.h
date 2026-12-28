#pragma once
#include "esp_err.h"
/* ATOM S3R の画面(128x128)に、ロボットの顔と吹き出しを出す */
enum { FACE_CLOSED, FACE_HALF, FACE_OPEN, FACE_BLINK };
esp_err_t face_init(void);
void face_show(int face);        /* 同じ顔なら何もしない */
void face_bubble(int n);         /* 0: 「ボタンを押して！」, 1〜: サンプル文 */
