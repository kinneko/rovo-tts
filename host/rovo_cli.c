/* 使い方: rovo [-f] "こんにちわ" out.wav [Fb] [speed] [accent] [natural]  (-f 女声)  /  rovo -v (母音断面積) */
#include "rovo_tts.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static rovo_t g;
int main(int c, char **v) {
    if (c > 1 && !strcmp(v[1], "-v")) { float A[ROVO_NV]; for (int i = 0; i < 5; i++) { rovo_vowel_area(i, A); for (int j = 0; j < ROVO_NV; j++) printf("%.4f ", A[j]); puts(""); } return 0; }
    int voice = ROVO_MALE; if (c > 1 && !strcmp(v[1], "-f")) { voice = ROVO_FEMALE; c--; v++; }
    if (c < 3) { fprintf(stderr, "rovo [-f] TEXT out.wav [Fb speed accent natural]\n"); return 1; }
    rovo_set_voice(&g, voice);
    if (c > 3) g.f0_base = atof(v[3]);
    if (c > 4) g.speed = atof(v[4]);
    if (c > 5) g.accent = atof(v[5]);
    if (c > 6) g.natural = atof(v[6]);
    int r = rovo_set_text(&g, v[1]); if (r < 0) { fprintf(stderr, "parse error %d\n", r); return 2; }
    static int16_t b[ROVO_FS * 60]; int n = 0, k; clock_t t = clock();
    while (n < ROVO_FS * 60 - 256 && (k = rovo_render(&g, b + n, 256)) > 0) n += k;
    double s = (double)(clock() - t) / CLOCKS_PER_SEC;
    fprintf(stderr, "seg=%d %.2fs RTF(host)=%.4f sizeof(rovo_t)=%zu\n", r, n / (double)ROVO_FS, s / (n / (double)ROVO_FS), sizeof g);
    FILE *f = fopen(v[2], "wb"); uint32_t h[11] = {0x46464952, 36 + n*2, 0x45564157, 0x20746d66, 16, 0x00010001, ROVO_FS, ROVO_FS*2, 0x00100002, 0x61746164, n*2};
    fwrite(h, 4, 11, f); fwrite(b, 2, n, f); fclose(f); return 0;
}
