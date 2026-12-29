/* tools/make_assets.py が samples.txt から生成 */
#include "rovo_tts.h"
static const struct { const char *text; int voice; } SAMPLES[] = {
    {"こんにちわ。ろ'ぼっとです。", ROVO_FEMALE},
    {"きょ'ーわ/いい/て'んきですね。", ROVO_FEMALE},
    {"ご'はんわ/も'ー/たべま'したか?", ROVO_MALE},
    {"わたしの/こ'えわ、けーさんだけで/つく'っています。", ROVO_FEMALE},
    {"しろ'い/とりが/みずう'みのうえを/とんでいる。", ROVO_FEMALE},
    {"すももも/ももも/もものうち。", ROVO_FEMALE},
    {"おなかが/すきま'した。じゅーでんしてくださ'い。", ROVO_MALE},
    {"あり'がとー。また'ね。", ROVO_FEMALE},
};
static const uint16_t PALETTE[16] = {0x1949, 0xB63A, 0x7C95, 0x2167, 0x4F5F, 0xFB0A, 0x1083, 0xFFFF, 0x2946, 0x4229, 0x630C, 0x7BCF, 0x94B3, 0xAD76, 0xCE59, 0xE73C};
