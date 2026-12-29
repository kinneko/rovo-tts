#include "rovo_tts.h"
#include <math.h>
#include <string.h>
#if defined(ESP_PLATFORM)
#include "sdkconfig.h"
#endif
#ifdef CONFIG_ROVO_TTS_IRAM
#include "esp_attr.h"
#define HOT IRAM_ATTR
#else
#define HOT
#endif

/* ===== 声道: 日本語5母音の直径[mm]。唇→声門, 1cm刻み (Arai 2007, Table 1) ===== */
/* 鼻腔の断面積[cm2] (概形。先頭は軟口蓋の開きで置換) */
static const float NAREA[ROVO_NN] =
 {0.3f,1.2f,2.0f,2.6f,3.0f,3.2f,3.2f,3.0f,2.6f,2.2f,1.9f,1.6f,1.3f,1.0f,0.8f};

/* ===== 子音の定義 ===== */
enum { C_,K,G,S,SH,Z,J,T,CH,TS,D,Nn,H,HY,F,B,P,M,Y,R,W,NC };
#define O 255
typedef struct { int8_t art; uint8_t pos10, ac100, ag100, av100, vel100, ng;
                 uint8_t clo, rel, relac, relag; } cons_t;   /* 11 byte */
/* art pos  ac  ag  av vel ng  | 閉鎖/持続ms, 解放後ms, 解放後の狭窄, 解放後の声門 */
/* 全体パラメータの番号 */
enum { P_NOISE, P_LOSS, P_RG, P_FRONT, P_TILT, P_SHELF, P_LIPLP, P_KPOS_I, P_KPOS_E, P_KPOS_U, P_KPOS_A, P_HW_LIP, P_HW_TIP, P_HW_BLADE, P_HW_DORSUM, P_ART_ON, P_ART_OFF, P_BASE_RATE, P_VBAR, P_ASPG, P_OPENQ, P_NUM };
#define GPV(n) V->gp[P_##n]
typedef struct {                       /* 声の設定 */
    float gp[P_NUM]; uint8_t vdiam[5][16]; cons_t ct[NC];
    uint8_t nv, vp, nn;                /* 口腔側の区間数, 軟口蓋の区間番号, 鼻腔の区間数 */
    uint8_t blep;                      /* 声門閉鎖の段差を帯域制限する (高い声の濁りを防ぐ) */
    uint8_t pal_ms, pal_ag, pal_av;    /* 無声拗音のわたり: 長さ, 声門開口, 声帯振動 */
    float f0, ps, po;                  /* 標準のFb, 狭窄位置の換算 (倍率, ずれ) */
    float jit, br, gain;               /* 周期の揺らぎ, 息の量, 音量 */
    float fc[ART_N+2], fg[ART_N+2];    /* 摩擦音の低域カットと利得。器官ごと + 有声の舌先(ず), 有声の前舌(じ) */
} voice_t;
#include "rovo_params.h"
static const uint8_t VOICELESS[NC] = {[K]=1,[S]=1,[SH]=1,[T]=1,[CH]=1,[TS]=1,[H]=1,[HY]=1,[F]=1,[P]=1};
static const uint8_t FRICV[NC] = {[S]=1,[SH]=1,[CH]=1,[TS]=1,[HY]=1,[F]=1};

static float DVS[ROVO_VOICES][5][ROVO_NV];   /* 声門→唇に並べ替え・再標本化した直径[cm] */
static uint8_t dv_ready[ROVO_VOICES];
static void prep(int voice) {
    if (dv_ready[voice]) return;
    const voice_t *V = &VOICES[voice]; float (*DV)[ROVO_NV] = DVS[voice];
    for (int v = 0; v < 5; v++) for (int i = 0; i < V->nv; i++) {
        float x = 15.5f - (i + 0.5f) * 16.0f / V->nv;    /* 唇側からの番号 */
        if (x < 0) x = 0;
        if (x > 15) x = 15;
        int j = (int)x; if (j > 14) j = 14;
        float f = x - j;
        DV[v][i] = 0.1f * (V->vdiam[v][j] * (1 - f) + V->vdiam[v][j + 1] * f);
    }
    dv_ready[voice] = 1;
}
void rovo_vowel_area(int v, float *A) { prep(0); for (int i = 0; i < ROVO_NV; i++) A[i] = 0.7854f * DVS[0][v][i] * DVS[0][v][i]; }

/* ===== かな → モーラ ===== */
#define KV(c,v) ((c)*5+(v))
#define SM 0xF0            /* 小書き: SM+母音 (ぁぃぅぇぉ) , SY+ (ゃゅょ) */
#define SY 0xF8
#define XQ 0xFE
#define XN 0xFD
static const uint8_t KANA[] = { /* U+3041 .. U+3094 */
 SM+0,KV(C_,0),SM+1,KV(C_,1),SM+2,KV(C_,2),SM+3,KV(C_,3),SM+4,KV(C_,4),
 KV(K,0),KV(G,0),KV(K,1),KV(G,1),KV(K,2),KV(G,2),KV(K,3),KV(G,3),KV(K,4),KV(G,4),
 KV(S,0),KV(Z,0),KV(SH,1),KV(J,1),KV(S,2),KV(Z,2),KV(S,3),KV(Z,3),KV(S,4),KV(Z,4),
 KV(T,0),KV(D,0),KV(CH,1),KV(J,1),XQ,KV(TS,2),KV(Z,2),KV(T,3),KV(D,3),KV(T,4),KV(D,4),
 KV(Nn,0),KV(Nn,1),KV(Nn,2),KV(Nn,3),KV(Nn,4),
 KV(H,0),KV(B,0),KV(P,0),KV(HY,1),KV(B,1),KV(P,1),KV(F,2),KV(B,2),KV(P,2),
 KV(H,3),KV(B,3),KV(P,3),KV(H,4),KV(B,4),KV(P,4),
 KV(M,0),KV(M,1),KV(M,2),KV(M,3),KV(M,4),
 SY+0,KV(Y,0),SY+2,KV(Y,2),SY+4,KV(Y,4),
 KV(R,0),KV(R,1),KV(R,2),KV(R,3),KV(R,4),
 KV(W,0),KV(W,0),KV(C_,1),KV(C_,3),KV(C_,4),XN,KV(B,2)
};
enum { MO_CV, MO_N, MO_Q, MO_LONG, MO_PAUSE };
typedef struct { uint8_t type, c, v, pal, nuc, brk, q; } mora_t; /* nuc:核 brk:直後が句境界 */
#define MAXM 128

static int parse(const char *s, mora_t *m) {
    int n = 0; const uint8_t *p = (const uint8_t *)s;
    while (*p) {
        uint32_t c = *p++;
        if (c >= 0xE0 && c < 0xF0 && p[0] && p[1]) { c = ((c & 15) << 12) | ((p[0] & 63) << 6) | (p[1] & 63); p += 2; }
        else if (c >= 0x80) return -1;
        if (n >= MAXM) return -2;
        if (c == '\'' || c == 0x2019) { if (n) m[n-1].nuc = 1; continue; }
        if (c == '/' || c == ' ' || c == 0x3000) { if (n) m[n-1].brk = 1; continue; }
        if (c == '?' || c == 0xFF1F) { if (n) m[n-1].q = 1; c = 0x3002; }
        if (c == 0x3001 || c == ',' || c == 0x3002 || c == '.' || c == '\n') {
            if (n && m[n-1].type != MO_PAUSE) { m[n-1].brk = 1; m[n] = (mora_t){MO_PAUSE, 0, (c == 0x3001 || c == ',') ? 0 : 1}; n++; }
            continue;
        }
        if (c == 0x30FC) { if (n) { m[n] = (mora_t){MO_LONG, 0, m[n-1].v}; n++; } continue; }
        if (c >= 0x30A1 && c <= 0x30F4) c -= 0x60;
        if (c < 0x3041 || c > 0x3094) return -1;
        uint8_t k = KANA[c - 0x3041];
        if (k == XN) m[n++] = (mora_t){MO_N, 0, n ? m[n-1].v : 2};
        else if (k == XQ) m[n++] = (mora_t){MO_Q, 0, n ? m[n-1].v : 2};
        else if (k >= SY) { if (!n) return -1; mora_t *q = &m[n-1]; q->v = k - SY;
            if (q->c != SH && q->c != J && q->c != CH && q->c != HY) q->pal = 1; }
        else if (k >= SM) { if (!n || m[n-1].type != MO_CV) { m[n++] = (mora_t){MO_CV, C_, k - SM}; continue; }
            mora_t *q = &m[n-1]; if (q->c == C_ && q->v == 2) q->c = W; q->v = k - SM; }
        else m[n++] = (mora_t){MO_CV, k / 5, k % 5};
    }
    return n;
}

/* ===== モーラ → 調音目標列 + 藤崎モデル指令 ===== */
static int32_t total;
static rovo_seg_t *put(rovo_t *g, float ms, int base) {
    if (g->nseg >= ROVO_MAXSEG) return &g->seg[ROVO_MAXSEG-1];
    rovo_seg_t *s = &g->seg[g->nseg++];
    memset(s, 0, sizeof *s);
    s->ms = (uint16_t)(ms / g->speed + 0.5f); if (!s->ms) s->ms = 1;
    s->base = base; s->art = -1; s->ag100 = 5; s->av100 = 100;
    total += s->ms;
    return s;
}
static void setc(const voice_t *V, rovo_seg_t *s, const cons_t *c, int cid, int v) {
    s->art = c->art; s->pos10 = c->pos10; s->ac100 = c->ac100; s->ag100 = c->ag100;
    s->av100 = c->av100; s->vel100 = c->vel100; s->ng = c->ng;
    if ((cid == K || cid == G)) s->pos10 = (uint8_t)(v == 1 ? GPV(KPOS_I) : v == 3 ? GPV(KPOS_E) : v == 2 ? GPV(KPOS_U) : GPV(KPOS_A));
}
static void addcmd(rovo_t *g, int32_t ms, float ap, float aa) {
    if (g->ncmd >= ROVO_MAXCMD) return;
    int i = g->ncmd++;
    while (i > 0 && g->cmd[i-1].ms > ms) { g->cmd[i] = g->cmd[i-1]; i--; }
    g->cmd[i] = (rovo_cmd_t){ms, (int16_t)(ap*1000), (int16_t)(aa*1000)};
}
static int devoice(const mora_t *m, int n, int i) {
    if (m[i].type != MO_CV || (m[i].v != 1 && m[i].v != 2) || !VOICELESS[m[i].c] || m[i].nuc || m[i].pal || m[i].q) return 0;
    if (i + 1 >= n || m[i+1].type == MO_PAUSE) return i > 0 && FRICV[m[i].c];
    if (m[i+1].type == MO_Q) return 1;
    return m[i+1].type == MO_CV && VOICELESS[m[i+1].c];
}

#define QUIET(s) ((s)->av100 == 0 && (s)->ng == 0 && (s)->ag100 == 12)   /* ポーズ区間 */
int rovo_set_text(rovo_t *g, const char *utf8) {
    mora_t m[MAXM]; memset(m, 0, sizeof m);
    int n = parse(utf8, m); if (n <= 0) return n ? n : -3;
    float fb = g->f0_base, sp = g->speed, ac = g->accent, nat = g->natural;
    const voice_t *V = &VOICES[g->voice];
    rovo_set_voice(g, g->voice); g->f0_base = fb; g->speed = sp; g->accent = ac; g->natural = nat;
    static int32_t mt[MAXM + 1];
    total = 0;
    rovo_seg_t *s = put(g, 60*sp, m[0].v); s->av100 = 0; s->ag100 = 5;
    int prevdev = 0;
    for (int i = 0; i < n; i++) {
        mora_t *q = &m[i]; mt[i] = total;
        int last = (i + 1 >= n || m[i+1].type == MO_PAUSE);
        float vlen = 80 * (last ? 1.45f : q->brk ? 1.12f : 1.0f);
        if (q->type == MO_PAUSE) { s = put(g, q->v ? 320 : 200, m[i-1].v); s->av100 = 0; s->ag100 = 12;
            if (i + 1 < n) { s = put(g, 60, m[i+1].v); s->av100 = 0; s->ag100 = 12; }   /* 次の構えを作る区間 */
            prevdev = 0; continue; }
        if (q->type == MO_LONG) { put(g, vlen * 1.15f, q->v); prevdev = 0; continue; }
        if (q->type == MO_N) {                    /* 撥音: 後続子音に同化 */
            int nc = (!last && m[i+1].type == MO_CV) ? m[i+1].c : C_;
            s = put(g, last ? 120 : 82, q->v); s->vel100 = 60; s->av100 = 90;
            int a = nc ? V->ct[nc].art : -1;
            if (a == ART_LIP && nc != W && nc != F) { s->art = ART_LIP; s->pos10 = 205; }
            else if (a == ART_TIP || a == ART_BLADE) { if (nc != Y && nc != HY) { s->art = ART_TIP; s->pos10 = 195; s->ac100 = (nc==S||nc==SH)?25:0; } }
            else { s->art = ART_DORSUM; s->pos10 = 125; s->ac100 = (nc==K||nc==G||last)?0:25; }
            prevdev = 0; continue;
        }
        if (q->type == MO_Q) {                    /* 促音: 後続子音の構えを保持 */
            int nc = (!last && m[i+1].type == MO_CV) ? m[i+1].c : K;
            s = put(g, 85, last ? q->v : m[i+1].v); setc(V, s, &V->ct[nc], nc, last ? 0 : m[i+1].v);
            prevdev = 1; continue;
        }
        const cons_t *c = &V->ct[q->c]; float clen = 0;
        int cb = q->pal ? 1 : q->v;               /* 子音中の母音基盤: 後続母音を先取り */
        if (q->c != C_) {
            float ms = c->clo; int id = q->c;
            s = put(g, ms, cb); setc(V, s, c, id, cb); clen = ms;
            if (id == Z && (i == 0 || m[i-1].type != MO_CV)) { s->ms = s->ms/2; rovo_seg_t *s2 = put(g, 34, cb); setc(V, s2, c, id, cb); s->ac100 = 0; }
            if (id == Y) s->base = 1;
            if (id == W) s->base = 4;
            if (c->rel) { s = put(g, c->rel, cb); setc(V, s, c, id, cb); s->ac100 = c->relac; s->ag100 = c->relag; clen += c->rel; }
            if (q->pal) { int vl = VOICELESS[id]; s = put(g, vl ? V->pal_ms : 32, 1); s->art = ART_BLADE; s->pos10 = 160; s->ac100 = 30; if (vl) { s->ag100 = V->pal_ag; s->av100 = V->pal_av; } clen += vl ? V->pal_ms - 7 : 25; }
        }
        if (q->c != C_) vlen += 0.30f * (55 - clen);
        if (vlen < 45) vlen = 45;   /* モーラ等時性の部分補償 */
        static const int8_t VD[5] = {10,-14,-12,3,4};   /* 母音固有の長さの差[%] */
        vlen *= 1 + 0.01f * nat * (VD[q->v] + (q->brk || last ? 0 : (i & 1) ? -4 : 4));
        int dev = !prevdev && devoice(m, n, i);
        if (dev) {                                /* 母音の無声化 */
            s = put(g, FRICV[q->c] ? 45 : 50, q->v); s->av100 = 0; s->ag100 = 20;
            if (FRICV[q->c]) { setc(V, s, c, q->c, q->v); if (c->rel) s->ac100 = c->relac; s->av100 = 0; }
            else { s->ng = 50; if (q->v == 1) { s->art = ART_BLADE; s->pos10 = 160; s->ac100 = 20; } }
        } else put(g, vlen, q->v);
        prevdev = dev;
    }
    mt[n] = total;
    s = put(g, 120, m[n-1].type == MO_PAUSE && n > 1 ? m[n-2].v : m[n-1].v); s->av100 = 0; s->ag100 = 12;

    /* 発話の頭とポーズ明けは、声を出す前に最初の子音の構えを済ませる */
    for (int i = 0; i + 1 < g->nseg; i++) {
        rovo_seg_t *a = &g->seg[i], *b = a + 1;
        if ((i == 0 || (QUIET(a) && QUIET(a-1))) && !QUIET(b) && b->art >= 0) { a->art = b->art; a->pos10 = b->pos10; a->ac100 = b->ac100; a->base = b->base; }
    }

    /* 韻律: アクセント句ごとに指令を生成 */
    float down = 1; int start = 1;
    for (int i = 0; i < n; ) {
        if (m[i].type == MO_PAUSE) { i++; start = 1; down = 1; continue; }
        int e = i, nuc = -1;
        while (e < n && m[e].type != MO_PAUSE) { if (m[e].nuc && nuc < 0) nuc = e; if (m[e++].brk) break; }
        addcmd(g, mt[i] - (start ? 200 : 60), start ? 0.42f : 0.10f, 0);
        float aa = (nuc >= 0 ? 0.42f : 0.27f) * down * ac;
        int on = mt[i], off = nuc >= 0 ? mt[nuc+1] : mt[e];
        if (nuc != i && e - i > 1) on = mt[i+1];  /* 1型以外は2モーラ目で上昇 */
        addcmd(g, on - 45, 0, aa); addcmd(g, off - 35, 0, -aa);
        if (e > i && m[e-1].q) { addcmd(g, mt[e] - 110, 0, 0.55f); addcmd(g, mt[e] + 60, 0, -0.55f); }
        if (nuc >= 0) down *= 0.82f;              /* ダウンステップ */
        start = 0; i = e;
    }
    /* 発話前の指令(負の時刻)は先頭まで空回しして反映 */
    g->t_ms = -260; g->seg_left = g->seg[0].ms;
    return g->nseg;
}

/* ===== 制御 (1msごと) ===== */
void rovo_init(rovo_t *g) { rovo_set_voice(g, ROVO_MALE); }
void rovo_set_voice(rovo_t *g, int voice) {
    if (voice < 0 || voice >= ROVO_VOICES) voice = ROVO_MALE;
    const voice_t *V = &VOICES[voice];
    prep(voice); memset(g, 0, sizeof *g); g->voice = voice;
    g->loss = GPV(LOSS); g->liplp = GPV(LIPLP); g->shelf = GPV(SHELF); g->vbar = GPV(VBAR); g->fg = 1;
    g->f0_base = V->f0; g->speed = 1; g->accent = 1; g->natural = 1; g->shim = g->pj = 1; g->oqi = 1.0f/GPV(OPENQ); g->rnd = 0x1234567; g->fpos = V->nv - 2;
    g->w[2] = g->w1[2] = 1; g->g1 = 1;
    for (int i = 0; i < ART_N; i++) { g->pos[i] = 19.5f * V->ps; g->ac[i] = 1; }
    for (int i = 1; i < V->nn; i++) { float a = NAREA[i-1], b = NAREA[i]; g->kn[i] = (a-b)/(a+b); }
}
static inline float rndf(rovo_t *g) { g->rnd = g->rnd * 1664525u + 1013904223u; return (int32_t)g->rnd * (1.0f/2147483648.0f); }
#define SMOOTH(x1,x,t,c) do{ (x1)+=(c)*((t)-(x1)); (x)+=(c)*((x1)-(x)); }while(0)

static void f0_step(rovo_t *g) {   /* 藤崎モデル: alpha=3/s, beta=20/s */
    while (g->icmd < g->ncmd && g->cmd[g->icmd].ms <= g->t_ms) {
        g->ph0 += g->cmd[g->icmd].ap1000 * 0.001f * 3.0f; g->aa_t += g->cmd[g->icmd].aa1000 * 0.001f; g->icmd++; }
    g->ph1 += 0.003f * (g->ph0 - g->ph1);  g->ph0 -= 0.003f * g->ph0;
    SMOOTH(g->ac0, g->ac1, g->aa_t, 0.020f);
    g->t_ms++;
}
static int control(rovo_t *g) {
    const voice_t *V = &VOICES[g->voice]; const int nv = V->nv, vp = V->vp; float (*DV)[ROVO_NV] = DVS[g->voice];
    while (g->t_ms < 0) f0_step(g);
    if (g->seg_left <= 0) { if (++g->iseg >= g->nseg) return 0; g->seg_left = g->seg[g->iseg].ms; }
    g->seg_left--;
    const rovo_seg_t *s = &g->seg[g->iseg];
    f0_step(g);
    /* 調音器官の運動: 臨界制動2次系 */
    float fe = s->art == ART_TIP ? GPV(FRONT) : 0.0f;       /* 舌先調音時は舌体が前舌へ寄る */
    for (int v = 0; v < 5; v++) SMOOTH(g->w1[v], g->w[v], (v == s->base ? 1.0f - fe : 0.0f) + (v == 3 ? fe : 0.0f), GPV(BASE_RATE));
    for (int a = 0; a < ART_N; a++) {
        int on = a == s->art;
        if (on) {
            float pt = s->pos10 * 0.1f * V->ps + V->po, at = s->ac100 * 0.01f;
            float c = g->act[a] < 0.1f ? 1.0f : 0.15f;
            g->pos[a] += c * (pt - g->pos[a]); g->ac[a] += c * (at - g->ac[a]);
        }
        SMOOTH(g->act1[a], g->act[a], on ? 1.0f : 0.0f, on ? GPV(ART_ON) : GPV(ART_OFF));
    }
    SMOOTH(g->ag1, g->ag, s->ag100 * 0.01f, 0.13f);
    SMOOTH(g->av1, g->av, s->av100 * 0.01f, 0.18f);
    SMOOTH(g->vel1, g->vel, s->vel100 * 0.01f, 0.13f);
    g->ng += 0.2f * (s->ng * 0.01f - g->ng);
    /* 形状 = 母音基盤 x 狭窄 */
    const float HW[ART_N] = {GPV(HW_LIP) * V->ps, GPV(HW_TIP) * V->ps, GPV(HW_BLADE) * V->ps, GPV(HW_DORSUM) * V->ps};
    float An[ROVO_NV], amin = 9; int imin = nv - 1;
    for (int i = 0; i < nv; i++) {
        float d = 0; for (int v = 0; v < 5; v++) d += g->w[v] * DV[v][i];
        An[i] = 0.7854f * d * d;
    }
    for (int a = 0; a < ART_N; a++) if (g->act[a] > 0.01f) {
        int i0 = (int)(g->pos[a] - 2.5f * HW[a]), i1 = (int)(g->pos[a] + 2.5f * HW[a]) + 1;
        if (i1 > nv - 1) i1 = nv - 1;
        for (int i = i0; i <= i1; i++) {
            float x = (i - g->pos[a]) / HW[a]; x *= x;
            float q = 1.12f * g->act[a] * (1.0f / (1.0f + x * x));   /* 平らな底をもつ釣鐘形 */
            if (q > 1) q = 1;
            if (An[i] > g->ac[a]) An[i] += q * (g->ac[a] - An[i]);
        }
    }
    for (int i = 0; i < nv; i++) { if (An[i] < 0.0005f) An[i] = 0.0005f; if (i > vp && An[i] <= amin) { amin = An[i]; imin = i; } }
    float inv = 1.0f / ROVO_CTL;
    for (int i = 1; i < nv; i++) { float k = (An[i-1]-An[i])/(An[i-1]+An[i]); g->dk[i] = (k - g->k[i]) * inv; }
    memcpy(g->A, An, nv * sizeof *An);
    float vel = g->vel < 0.0005f ? 0.0005f : g->vel;
    float y = 2.0f / (An[vp-1] + An[vp] + vel);
    g->g1 = An[vp-1]*y; g->g2 = An[vp]*y; g->g3 = vel*y;
    g->kn[1] = (vel - NAREA[1]) / (vel + NAREA[1]);
    /* 肺圧: 発話の頭と末尾・ポーズで0へ */
    int quiet = g->iseg == g->nseg - 1 || (g->iseg == 0 && g->seg_left > 25) || QUIET(s);
    g->ps += 0.06f * ((quiet ? 0.0f : 1.0f) - g->ps);
    /* 空力: 声門と狭窄の直列抵抗から流量, レイノルズ数で乱流雑音 */
    float ag = g->ag, U = 3750.0f * sqrtf(g->ps) * ag * amin / sqrtf(ag*ag + amin*amin);
    float re2 = 226.0f * U * U / amin - 3.24e6f;       /* Re=2U/(nu*sqrt(pi*A)), Rec=1800 */
    float fr = re2 > 0 ? re2 * 1.6e-8f : 0; if (fr > 1) fr = 1;
    if (s->art >= 0) { int a = s->art; if (s->av100) { if (a == ART_TIP) a = ART_N; else if (a == ART_BLADE && s->ac100 < 20) a = ART_N+1; } g->fc = V->fc[a]; g->fg = V->fg[a]; }
    g->fric = fr * g->ng * GPV(NOISE); g->fpos = imin + 1 > nv - 1 ? nv - 1 : imin + 1;
    float ra = 226.0f * U * U / ag - 3.24e6f; float as = ra > 0 ? ra * 0.8e-9f * GPV(ASPG) : 0;
    g->asp = as > 0.25f ? 0.25f : as;
    g->rg = GPV(RG) - 1.2f * ag;     /* 閉鎖期の値。開放期は tract 側で低下 */
    g->jit += 0.08f * (rndf(g) * (0.03f * V->jit) - g->jit);
    float lf = g->ph1 + g->ac1 + g->jit;               /* ln F0 = ln Fb + Gp + Ga */
    /* 自然さ: ゆっくりした揺らぎ, 有声子音でのF0低下, 高さに連動した声の張り */
    float nat = g->natural, h = g->ph1 + g->ac1 - 0.45f;
    g->drift += 0.006f * (rndf(g) - g->drift); g->drift1 += 0.02f * (g->drift - g->drift1);
    float cl = amin < 0.25f ? 1 - 4 * amin : 0;
    g->dip += 0.05f * (cl * g->av - g->dip);
    lf += nat * (0.35f * g->drift1 - 0.06f * g->dip);
    if (h > 0.4f) h = 0.4f;
    if (h < -0.45f) h = -0.45f;
    g->eff = (1 + nat * 0.7f * h) * (1 - 0.13f * nat);                      /* 声の強さ */
    g->oqt = 1.0f / (GPV(OPENQ) * (1 - nat * 0.30f * h));  /* 弱い声ほど開放率が大きい */
    g->tl = GPV(TILT) * (1 + nat * (0.5f * h - 0.12f)); if (g->tl > 0.95f) g->tl = 0.95f;
    g->br = V->br * nat * 0.045f * (1 - 1.2f * h) * g->ps;     /* 息の混じり */
    g->dphase = g->f0_base * expf(lf) * g->pj * (1.0f / ROVO_FS);
    return 1;
}

/* ===== 音響管 (内部48kHz, Kelly-Lochbaum) ===== */
#define LOSSN 0.985f
static inline float tract(rovo_t *g, int nv, int vp, int nn, float in, float fr, float rg) {
    float *R = g->R, *L = g->L, *k = g->k; const float loss = g->loss;
    float pr = R[0], r, d;
    R[0] = in + rg * L[0];
    for (int i = 1; i < vp; i++) { r = R[i]; d = k[i]*(pr-L[i]); R[i] = (pr+d)*loss; L[i-1] = (L[i]+d)*loss; pr = r; }
    /* 軟口蓋: 咽頭・口腔・鼻腔の3分岐 */
    float P = g->g1*pr + g->g2*L[vp] + g->g3*g->Ln[0];
    L[vp-1] = P - pr; r = R[vp]; R[vp] = P - L[vp]; pr = r;
    float pn = g->Rn[0]; g->Rn[0] = P - g->Ln[0];
    for (int i = vp+1; i < nv; i++) { r = R[i]; d = k[i]*(pr-L[i]); R[i] = (pr+d)*loss; L[i-1] = (L[i]+d)*loss; pr = r; }
    R[g->fpos] += fr;
    g->lipz += g->liplp * (pr - g->lipz); float b = -0.98f * g->lipz;
    float out = g->A[nv-1] * (pr - b); L[nv-1] = b;
    float *Rn = g->Rn, *Ln = g->Ln; pr = pn;
    for (int i = 1; i < nn; i++) { r = Rn[i]; d = g->kn[i]*(pr-Ln[i]); Rn[i] = (pr+d)*LOSSN; Ln[i-1] = (Ln[i]+d)*LOSSN; pr = r; }
    g->nosez += g->liplp * (pr - g->nosez); b = -0.95f * g->nosez;
    out += NAREA[nn-1] * (pr - b); Ln[nn-1] = b;
    return out;
}
int HOT rovo_render(rovo_t *g, int16_t *out, int n) {
    const voice_t *V = &VOICES[g->voice]; const int nv = V->nv, vp = V->vp, nn = V->nn, blep = V->blep;
    const float js = 0.05f * V->jit, jp = 0.008f * V->jit, gain = V->gain;
    int c = 0;
    for (; c < n; c++) {
        if (g->ctl == 0) { if (!control(g)) break; g->ctl = ROVO_CTL; }
        g->ctl--;
        for (int i = 1; i < nv; i++) g->k[i] += g->dk[i];
        /* 声帯: 声門流の微分 (x^2(1-x)形), 開放率0.6 + 傾斜LPF */
        g->phase += g->dphase; if (g->phase >= 1) {
            g->phase -= 1; g->oqi = g->oqt;                        /* 周期ごとの揺らぎ */
            g->shim = g->eff * (1 + g->natural * js * rndf(g)); g->pj = 1 + g->natural * jp * rndf(g);
            g->dphase *= g->pj; }
        float x = g->phase * g->oqi, v = 0, md = 0.4f;
        if (x < 1) { v = x*(2 - 3*x); md = 1.0f; }
        if (blep) {                                                /* 閉鎖の段差を前後1サンプルでならす */
            float dx = g->dphase * g->oqi, t = x - 1;
            if (t > -dx && t < dx) { t /= dx; if (t < 0) v += 0.5f*(1+t)*(1+t); else v -= 0.5f*(1-t)*(1-t); }
        }
        float nz = rndf(g);
        float src = v * g->av * g->shim;
        g->tilt += g->tl * (src - g->tilt);
        float e = g->tilt + nz * (g->asp * (g->av > 0.3f ? md : 1.0f) + g->br * g->av * (x < 1 ? 0.3f + 4.7f * x*x*(1-x) : 0.3f));
        float fz = rndf(g);                                        /* 摩擦音の低い成分を削る (fc=0 なら素通し) */
        g->fh1 += g->fc * (fz - g->fh1); fz -= g->fh1; g->fh2 += g->fc * (fz - g->fh2); fz -= g->fh2;
        float fr = fz * g->fg * g->fric * (g->av > 0.3f ? md : 1.0f);
        float rg = x < 1 ? g->rg - 0.16f : g->rg;                  /* 開放期は声門側で減衰 */
        float y0 = tract(g, nv, vp, nn, e, fr, rg), y1 = tract(g, nv, vp, nn, e, fr, rg);
        float y = 0.25f*g->z1 + 0.5f*y0 + 0.25f*y1; g->z1 = y1;   /* 間引き */
        g->vb += 0.06f * (src - g->vb); y += g->vbar * g->vb;        /* 閉鎖中のボイスバー(頸壁放射) */
        g->z2 += 0.012f * (y - g->z2); y -= g->z2;                 /* DC/超低域除去 */
        g->z3 += 0.10f * (y - g->z3); y -= g->shelf * g->z3;         /* 低域の棚形減衰 (約400Hz以下) */
        y *= gain; if (y > 32000) y = 32000; if (y < -32000) y = -32000;
        out[c] = (int16_t)y;
    }
    return c;
}
