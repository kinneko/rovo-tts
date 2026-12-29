/* rovo-tts: 声道形状モデルによる極小日本語TTS
 * 入力: かな + アクセント記号   ' アクセント核  / アクセント句境界  、。 ポーズ  ? 疑問 */
#ifndef ROVO_TTS_H
#define ROVO_TTS_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define ROVO_FS      24000  /* 出力 */
#define ROVO_NV      22     /* 口腔側の区間数 (最大)。内部48kHz → 0.729cm/区間。男声22 = 16.0cm, 女声17 = 12.4cm */
#define ROVO_NN      15     /* 鼻腔の区間数 (最大) */
#define ROVO_MAXSEG  400
#define ROVO_MAXCMD  64
#define ROVO_CTL     24     /* 制御周期 = 24出力サンプル = 1ms */

enum { ROVO_MALE, ROVO_FEMALE, ROVO_VOICES };              /* 声の種類 */
enum { ART_LIP, ART_TIP, ART_BLADE, ART_DORSUM, ART_N };   /* 唇 舌先 前舌 舌背 */

typedef struct {            /* 1区間の調音目標 */
    uint16_t ms;
    uint8_t  base;          /* 母音基盤 a i u e o */
    int8_t   art;           /* 使う調音器官 (-1:なし) */
    uint8_t  pos10;         /* 狭窄位置(区間番号x10) */
    uint8_t  ac100;         /* 狭窄面積 cm2 x100 */
    uint8_t  ag100;         /* 声門開口面積 cm2 x100 */
    uint8_t  av100;         /* 声帯振動の強さ */
    uint8_t  vel100;        /* 軟口蓋の開き cm2 x100 */
    uint8_t  ng;            /* 乱流雑音の利得 (歯などの障害物の効果) */
} rovo_seg_t;
typedef struct { int32_t ms; int16_t ap1000, aa1000; } rovo_cmd_t; /* 藤崎モデルの指令 */

typedef struct {
    float f0_base;          /* Fb [Hz]。標準は男声88, 女声215 */
    float speed;            /* 1.0 = 標準 */
    float accent;           /* アクセント指令の倍率 */
    float natural;          /* 揺らぎ・息・声の強弱の量。0 = なし, 1 = 標準 */
    /* 合成計画 */
    rovo_seg_t seg[ROVO_MAXSEG]; int nseg;
    rovo_cmd_t cmd[ROVO_MAXCMD]; int ncmd;
    /* 実行状態 */
    int iseg, icmd; int32_t seg_left, t_ms; int ctl;
    float w[5], w1[5];                 /* 母音基盤の重み(2次臨界制動) */
    float act[ART_N], act1[ART_N], pos[ART_N], ac[ART_N];
    float ag, ag1, av, av1, vel, vel1, ng, ps;
    float ph0, ph1, aa_t, ac0, ac1;    /* 藤崎モデル */
    float phase, dphase, tilt, jit;
    float A[ROVO_NV], k[ROVO_NV], dk[ROVO_NV], kn[ROVO_NN];
    float R[ROVO_NV], L[ROVO_NV], Rn[ROVO_NN], Ln[ROVO_NN];
    float g1, g2, g3, lipz, nosez, rg, fric, asp, z1, z2, z3, vb; int fpos;
    float lfs, drift, drift1, dip, eff, oqt, oqi, tl, br, shim, pj;   /* 自然さ */
    float loss, liplp, shelf, vbar, fc, fg, fh1, fh2;
    uint32_t rnd; uint8_t voice;
} rovo_t;

void rovo_init(rovo_t *g);                            /* 男声・標準の設定にする */
void rovo_set_voice(rovo_t *g, int voice);            /* 声を選び、設定をその声の標準に戻す */
int  rovo_set_text(rovo_t *g, const char *utf8);      /* 戻り値: 区間数, <0 エラー */
int  rovo_render(rovo_t *g, int16_t *out, int n);     /* 戻り値: 生成数, 0 で終了 */
/* 解析用: 母音の静的断面積 (男声) */
void rovo_vowel_area(int v, float *A);
#ifdef __cplusplus
}
#endif
#endif
