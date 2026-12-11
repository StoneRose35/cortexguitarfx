/* NAM A2-Lite engine for Cortex-M7, tuned for 16-frame blocks. See ../README.md. */
#include "nam_a2lite.h"
#include <math.h>
#include <string.h>

#if defined(__GNUC__)
  #define NAM_NOINLINE __attribute__((noinline))
#else
  #define NAM_NOINLINE
#endif
#if defined(__GNUC__) && (defined(__ARM_FEATURE_FMA) || defined(__FMA__) || defined(__aarch64__))
  #define NAM_FMA(a, b, c) __builtin_fmaf((a), (b), (c))
#else
  #define NAM_FMA(a, b, c) ((a) * (b) + (c))
#endif

/* NAM_OPAQUE(p): hide a pointer's value from the optimizer, so GCC keeps it
   in a register instead of folding a large constant offset (an array deep
   inside nam_a2lite_t) into every access, which Thumb-2 VLDR cannot encode. */
#if defined(__GNUC__)
  #define NAM_OPAQUE(p) __asm__("" : "+r"(p))
#else
  #define NAM_OPAQUE(p) ((void)0)
#endif

/* NAM_PIN_FP: an empty asm that takes every value of a load run as an FP
   register operand. GCC otherwise sinks each load down to its first use,
   interleaving loads with FMAs, and on Cortex-M7 each such load waits ~3
   cycles for the preceding MAC. Pinning keeps each run's loads together. */
#if defined(__GNUC__) && defined(__ARM_ARCH_7EM__) && defined(__ARM_FP)
  #define NAM_PIN_FP 1
#else
  #define NAM_PIN_FP 0
#endif

/* NAM_M7_ASM: Thumb-2/FPv5 tile kernels in assembly for
   Cortex-M7. They use VMAXNM, which Cortex-M4F (FPv4) lacks: build with
   -DNAM_M7_ASM=0 there. Other targets always use the C tiles. */
#ifndef NAM_M7_ASM
  #if defined(__GNUC__) && defined(__ARM_ARCH_7EM__) && defined(__ARM_FEATURE_FMA) && defined(__thumb2__)
    #define NAM_M7_ASM 1
  #else
    #define NAM_M7_ASM 0
  #endif
#endif
#if NAM_M7_ASM
/* Arguments of the Cortex-M7 tile kernels. Offsets are hard-coded
   in the asm below; do not reorder. */
typedef struct {
    const float* const* tap;  /*  0: column pointer of frame 0 for each tap */
    int foff;                 /*  4: byte offset of the tile, f * C * 4 */
    const float* w;           /*  8: conv weights [K][C][B] */
    const float* cb;          /* 12: conv bias [B] */
    const float* cond;        /* 16: condition at frame f */
    const float* mx;          /* 20: mixin weights [IC][B] */
    float* act;               /* 24: activation scratch [T][B] */
    float* head;              /* 28: head accumulator at frame f */
    const float* lw;          /* 32: layer1x1 weights [B][C] */
    const float* lb;          /* 36: layer1x1 bias [C] */
    const float* xin;         /* 40: layer input at frame f (residual) */
    float* o;                 /* 44: output columns */
    float* om;                /* 48: mirror columns (== o when none) */
    float slope;              /* 52: LeakyReLU slope (0 for ReLU) */
} nam_tile_args_t;

#endif

/* The kernels below are written with every load run ahead of its FMAs.
   GCC's post-register-allocation scheduler would interleave them again,
   which on Cortex-M7 stalls each load behind the preceding MAC. */
#if defined(__GNUC__) && !defined(__clang__) && defined(__ARM_ARCH_7EM__)
  #pragma GCC optimize("no-schedule-insns2")
#endif

/* Per-block context shared by every layer call of a layer array. */
typedef struct {
    const float* cond;
    float* head;
    int nf;
} nam_blk_t;

#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("no-tree-loop-distribute-patterns")))
#endif
static void nam_la0_hshift(float* h, int nf) {
    const float* s = h + nf * 3;
    for (int i = 0; i < 44; i += 4) {
        const float a = s[i], b = s[i + 1], c = s[i + 2], e = s[i + 3];
        h[i] = a; h[i + 1] = b; h[i + 2] = c; h[i + 3] = e;
    }
    h[44] = s[44];
}

/* Layer array 0, kernel size 6: C=3 B=3.
 * Conv tile T=4 frames x O=3 outputs, J=2 input channels per load run;
 * residual 1x1 tile T=4 x O=3, J=2. */
#if !NAM_M7_ASM
static NAM_NOINLINE void nam_la0_layer_k6_c(
    const float* restrict w, const float* restrict rb, int wp, int cols, int dil,
    const float* restrict cond, float* restrict head,
    float* restrict out, int out_lin, int out_cols, int nf)
{
    const float* tap[6];
    for (int k = 0; k < 6; k++) {
        int c = wp - (5 - k) * dil;
        if (c < 0) c += cols;
        tap[k] = rb + c * 3;
    }
    const float* restrict cb = w + 54;
    const float* restrict mx = w + 57;
    const float* restrict lw = w + 60;
    const float* restrict lb = w + 69;
    int f = 0;
    for (; f + 4 <= nf; f += 4) {
        float act[12];
        const float cv0_0 = cond[(f + 0) * 1 + 0];
        const float cv1_0 = cond[(f + 1) * 1 + 0];
        const float cv2_0 = cond[(f + 2) * 1 + 0];
        const float cv3_0 = cond[(f + 3) * 1 + 0];
        float* restrict h = head + f * 3;
        {
            float a0_0 = cb[0];
            float a0_1 = cb[1];
            float a0_2 = cb[2];
            float a1_0 = cb[0];
            float a1_1 = cb[1];
            float a1_2 = cb[2];
            float a2_0 = cb[0];
            float a2_1 = cb[1];
            float a2_2 = cb[2];
            float a3_0 = cb[0];
            float a3_1 = cb[1];
            float a3_2 = cb[2];
            const float* restrict wk = w;
            for (int k = 0; k < 6; k++) {
                const float* restrict xk = tap[k] + f * 3;
                {
                    float x0_0 = xk[0];
                    float x0_1 = xk[1];
                    float x1_0 = xk[3];
                    float x1_1 = xk[4];
                    float x2_0 = xk[6];
                    float x2_1 = xk[7];
                    float x3_0 = xk[9];
                    float x3_1 = xk[10];
                    float w0_0 = wk[0];
                    float w0_1 = wk[1];
                    float w0_2 = wk[2];
                    float w1_0 = wk[3];
                    float w1_1 = wk[4];
                    float w1_2 = wk[5];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_0), "+w"(x0_1), "+w"(x1_0), "+w"(x1_1), "+w"(x2_0), "+w"(x2_1), "+w"(x3_0), "+w"(x3_1), "+w"(w0_0), "+w"(w0_1), "+w"(w0_2), "+w"(w1_0), "+w"(w1_1), "+w"(w1_2));
#endif
                    a0_0 = NAM_FMA(w0_0, x0_0, a0_0);
                    a1_0 = NAM_FMA(w0_0, x1_0, a1_0);
                    a2_0 = NAM_FMA(w0_0, x2_0, a2_0);
                    a3_0 = NAM_FMA(w0_0, x3_0, a3_0);
                    a0_1 = NAM_FMA(w0_1, x0_0, a0_1);
                    a1_1 = NAM_FMA(w0_1, x1_0, a1_1);
                    a2_1 = NAM_FMA(w0_1, x2_0, a2_1);
                    a3_1 = NAM_FMA(w0_1, x3_0, a3_1);
                    a0_2 = NAM_FMA(w0_2, x0_0, a0_2);
                    a1_2 = NAM_FMA(w0_2, x1_0, a1_2);
                    a2_2 = NAM_FMA(w0_2, x2_0, a2_2);
                    a3_2 = NAM_FMA(w0_2, x3_0, a3_2);
                    a0_0 = NAM_FMA(w1_0, x0_1, a0_0);
                    a1_0 = NAM_FMA(w1_0, x1_1, a1_0);
                    a2_0 = NAM_FMA(w1_0, x2_1, a2_0);
                    a3_0 = NAM_FMA(w1_0, x3_1, a3_0);
                    a0_1 = NAM_FMA(w1_1, x0_1, a0_1);
                    a1_1 = NAM_FMA(w1_1, x1_1, a1_1);
                    a2_1 = NAM_FMA(w1_1, x2_1, a2_1);
                    a3_1 = NAM_FMA(w1_1, x3_1, a3_1);
                    a0_2 = NAM_FMA(w1_2, x0_1, a0_2);
                    a1_2 = NAM_FMA(w1_2, x1_1, a1_2);
                    a2_2 = NAM_FMA(w1_2, x2_1, a2_2);
                    a3_2 = NAM_FMA(w1_2, x3_1, a3_2);
                }
                {
                    float x0_2 = xk[2];
                    float x1_2 = xk[5];
                    float x2_2 = xk[8];
                    float x3_2 = xk[11];
                    float w2_0 = wk[6];
                    float w2_1 = wk[7];
                    float w2_2 = wk[8];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_2), "+w"(x1_2), "+w"(x2_2), "+w"(x3_2), "+w"(w2_0), "+w"(w2_1), "+w"(w2_2));
#endif
                    a0_0 = NAM_FMA(w2_0, x0_2, a0_0);
                    a1_0 = NAM_FMA(w2_0, x1_2, a1_0);
                    a2_0 = NAM_FMA(w2_0, x2_2, a2_0);
                    a3_0 = NAM_FMA(w2_0, x3_2, a3_0);
                    a0_1 = NAM_FMA(w2_1, x0_2, a0_1);
                    a1_1 = NAM_FMA(w2_1, x1_2, a1_1);
                    a2_1 = NAM_FMA(w2_1, x2_2, a2_1);
                    a3_1 = NAM_FMA(w2_1, x3_2, a3_1);
                    a0_2 = NAM_FMA(w2_2, x0_2, a0_2);
                    a1_2 = NAM_FMA(w2_2, x1_2, a1_2);
                    a2_2 = NAM_FMA(w2_2, x2_2, a2_2);
                    a3_2 = NAM_FMA(w2_2, x3_2, a3_2);
                }
                wk += 9;
            }
            float m0_0 = mx[0];
            float m0_1 = mx[1];
            float m0_2 = mx[2];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(m0_0), "+w"(m0_1), "+w"(m0_2));
#endif
            a0_0 = NAM_FMA(m0_0, cv0_0, a0_0);
            a1_0 = NAM_FMA(m0_0, cv1_0, a1_0);
            a2_0 = NAM_FMA(m0_0, cv2_0, a2_0);
            a3_0 = NAM_FMA(m0_0, cv3_0, a3_0);
            a0_1 = NAM_FMA(m0_1, cv0_0, a0_1);
            a1_1 = NAM_FMA(m0_1, cv1_0, a1_1);
            a2_1 = NAM_FMA(m0_1, cv2_0, a2_1);
            a3_1 = NAM_FMA(m0_1, cv3_0, a3_1);
            a0_2 = NAM_FMA(m0_2, cv0_0, a0_2);
            a1_2 = NAM_FMA(m0_2, cv1_0, a1_2);
            a2_2 = NAM_FMA(m0_2, cv2_0, a2_2);
            a3_2 = NAM_FMA(m0_2, cv3_0, a3_2);
            const float s_a0_0 = a0_0 * 0.01f;
            const float s_a0_1 = a0_1 * 0.01f;
            const float s_a0_2 = a0_2 * 0.01f;
            const float s_a1_0 = a1_0 * 0.01f;
            const float s_a1_1 = a1_1 * 0.01f;
            const float s_a1_2 = a1_2 * 0.01f;
            const float s_a2_0 = a2_0 * 0.01f;
            const float s_a2_1 = a2_1 * 0.01f;
            a0_0 = fmaxf(a0_0, s_a0_0);
            a0_1 = fmaxf(a0_1, s_a0_1);
            a0_2 = fmaxf(a0_2, s_a0_2);
            a1_0 = fmaxf(a1_0, s_a1_0);
            a1_1 = fmaxf(a1_1, s_a1_1);
            a1_2 = fmaxf(a1_2, s_a1_2);
            a2_0 = fmaxf(a2_0, s_a2_0);
            a2_1 = fmaxf(a2_1, s_a2_1);
            act[0] = a0_0;
            act[1] = a0_1;
            act[2] = a0_2;
            act[3] = a1_0;
            act[4] = a1_1;
            act[5] = a1_2;
            act[6] = a2_0;
            act[7] = a2_1;
            float h0_0 = h[0];
            float h0_1 = h[1];
            float h0_2 = h[2];
            float h1_0 = h[3];
            float h1_1 = h[4];
            float h1_2 = h[5];
            float h2_0 = h[6];
            float h2_1 = h[7];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(h0_0), "+w"(h0_1), "+w"(h0_2), "+w"(h1_0), "+w"(h1_1), "+w"(h1_2), "+w"(h2_0), "+w"(h2_1));
#endif
            h0_0 += a0_0;
            h0_1 += a0_1;
            h0_2 += a0_2;
            h1_0 += a1_0;
            h1_1 += a1_1;
            h1_2 += a1_2;
            h2_0 += a2_0;
            h2_1 += a2_1;
            h[0] = h0_0;
            h[1] = h0_1;
            h[2] = h0_2;
            h[3] = h1_0;
            h[4] = h1_1;
            h[5] = h1_2;
            h[6] = h2_0;
            h[7] = h2_1;
            const float s_a2_2 = a2_2 * 0.01f;
            const float s_a3_0 = a3_0 * 0.01f;
            const float s_a3_1 = a3_1 * 0.01f;
            const float s_a3_2 = a3_2 * 0.01f;
            a2_2 = fmaxf(a2_2, s_a2_2);
            a3_0 = fmaxf(a3_0, s_a3_0);
            a3_1 = fmaxf(a3_1, s_a3_1);
            a3_2 = fmaxf(a3_2, s_a3_2);
            act[8] = a2_2;
            act[9] = a3_0;
            act[10] = a3_1;
            act[11] = a3_2;
            float h2_2 = h[8];
            float h3_0 = h[9];
            float h3_1 = h[10];
            float h3_2 = h[11];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(h2_2), "+w"(h3_0), "+w"(h3_1), "+w"(h3_2));
#endif
            h2_2 += a2_2;
            h3_0 += a3_0;
            h3_1 += a3_1;
            h3_2 += a3_2;
            h[8] = h2_2;
            h[9] = h3_0;
            h[10] = h3_1;
            h[11] = h3_2;
        }
        if (out) {
            const float* restrict xin = tap[5] + f * 3;
            float* restrict o = out + (out_lin + f) * 3;
            int l0 = out_lin + f, p0 = 0, p1 = 0;
            if (out_cols) {
                p0 = l0 < NAM_A2LITE_MAX_BUFFER_SIZE ? out_cols : (l0 >= out_cols ? -out_cols : 0);
                int l1 = l0 + 3;
                p1 = l1 < NAM_A2LITE_MAX_BUFFER_SIZE ? out_cols : (l1 >= out_cols ? -out_cols : 0);
            }
            float r[12];
            float* restrict om = o + p0 * 3;
            {
                float a0_0 = lb[0];
                float a0_1 = lb[1];
                float a0_2 = lb[2];
                float a1_0 = lb[0];
                float a1_1 = lb[1];
                float a1_2 = lb[2];
                float a2_0 = lb[0];
                float a2_1 = lb[1];
                float a2_2 = lb[2];
                float a3_0 = lb[0];
                float a3_1 = lb[1];
                float a3_2 = lb[2];
                {
                    float x0_0 = act[0];
                    float x0_1 = act[1];
                    float x1_0 = act[3];
                    float x1_1 = act[4];
                    float x2_0 = act[6];
                    float x2_1 = act[7];
                    float x3_0 = act[9];
                    float x3_1 = act[10];
                    float w0_0 = lw[0];
                    float w0_1 = lw[1];
                    float w0_2 = lw[2];
                    float w1_0 = lw[3];
                    float w1_1 = lw[4];
                    float w1_2 = lw[5];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_0), "+w"(x0_1), "+w"(x1_0), "+w"(x1_1), "+w"(x2_0), "+w"(x2_1), "+w"(x3_0), "+w"(x3_1), "+w"(w0_0), "+w"(w0_1), "+w"(w0_2), "+w"(w1_0), "+w"(w1_1), "+w"(w1_2));
#endif
                    a0_0 = NAM_FMA(w0_0, x0_0, a0_0);
                    a1_0 = NAM_FMA(w0_0, x1_0, a1_0);
                    a2_0 = NAM_FMA(w0_0, x2_0, a2_0);
                    a3_0 = NAM_FMA(w0_0, x3_0, a3_0);
                    a0_1 = NAM_FMA(w0_1, x0_0, a0_1);
                    a1_1 = NAM_FMA(w0_1, x1_0, a1_1);
                    a2_1 = NAM_FMA(w0_1, x2_0, a2_1);
                    a3_1 = NAM_FMA(w0_1, x3_0, a3_1);
                    a0_2 = NAM_FMA(w0_2, x0_0, a0_2);
                    a1_2 = NAM_FMA(w0_2, x1_0, a1_2);
                    a2_2 = NAM_FMA(w0_2, x2_0, a2_2);
                    a3_2 = NAM_FMA(w0_2, x3_0, a3_2);
                    a0_0 = NAM_FMA(w1_0, x0_1, a0_0);
                    a1_0 = NAM_FMA(w1_0, x1_1, a1_0);
                    a2_0 = NAM_FMA(w1_0, x2_1, a2_0);
                    a3_0 = NAM_FMA(w1_0, x3_1, a3_0);
                    a0_1 = NAM_FMA(w1_1, x0_1, a0_1);
                    a1_1 = NAM_FMA(w1_1, x1_1, a1_1);
                    a2_1 = NAM_FMA(w1_1, x2_1, a2_1);
                    a3_1 = NAM_FMA(w1_1, x3_1, a3_1);
                    a0_2 = NAM_FMA(w1_2, x0_1, a0_2);
                    a1_2 = NAM_FMA(w1_2, x1_1, a1_2);
                    a2_2 = NAM_FMA(w1_2, x2_1, a2_2);
                    a3_2 = NAM_FMA(w1_2, x3_1, a3_2);
                }
                {
                    float x0_2 = act[2];
                    float x1_2 = act[5];
                    float x2_2 = act[8];
                    float x3_2 = act[11];
                    float w2_0 = lw[6];
                    float w2_1 = lw[7];
                    float w2_2 = lw[8];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_2), "+w"(x1_2), "+w"(x2_2), "+w"(x3_2), "+w"(w2_0), "+w"(w2_1), "+w"(w2_2));
#endif
                    a0_0 = NAM_FMA(w2_0, x0_2, a0_0);
                    a1_0 = NAM_FMA(w2_0, x1_2, a1_0);
                    a2_0 = NAM_FMA(w2_0, x2_2, a2_0);
                    a3_0 = NAM_FMA(w2_0, x3_2, a3_0);
                    a0_1 = NAM_FMA(w2_1, x0_2, a0_1);
                    a1_1 = NAM_FMA(w2_1, x1_2, a1_1);
                    a2_1 = NAM_FMA(w2_1, x2_2, a2_1);
                    a3_1 = NAM_FMA(w2_1, x3_2, a3_1);
                    a0_2 = NAM_FMA(w2_2, x0_2, a0_2);
                    a1_2 = NAM_FMA(w2_2, x1_2, a1_2);
                    a2_2 = NAM_FMA(w2_2, x2_2, a2_2);
                    a3_2 = NAM_FMA(w2_2, x3_2, a3_2);
                }
                float xi0_0 = xin[0];
                float xi0_1 = xin[1];
                float xi0_2 = xin[2];
                float xi1_0 = xin[3];
                float xi1_1 = xin[4];
                float xi1_2 = xin[5];
                float xi2_0 = xin[6];
                float xi2_1 = xin[7];
#if NAM_PIN_FP
                __asm__ volatile("" : "+w"(xi0_0), "+w"(xi0_1), "+w"(xi0_2), "+w"(xi1_0), "+w"(xi1_1), "+w"(xi1_2), "+w"(xi2_0), "+w"(xi2_1));
#endif
                a0_0 += xi0_0;
                a0_1 += xi0_1;
                a0_2 += xi0_2;
                a1_0 += xi1_0;
                a1_1 += xi1_1;
                a1_2 += xi1_2;
                a2_0 += xi2_0;
                a2_1 += xi2_1;
                float xi2_2 = xin[8];
                float xi3_0 = xin[9];
                float xi3_1 = xin[10];
                float xi3_2 = xin[11];
#if NAM_PIN_FP
                __asm__ volatile("" : "+w"(xi2_2), "+w"(xi3_0), "+w"(xi3_1), "+w"(xi3_2));
#endif
                a2_2 += xi2_2;
                a3_0 += xi3_0;
                a3_1 += xi3_1;
                a3_2 += xi3_2;
                if (p0 == p1) {
                    o[0] = a0_0;
                    o[1] = a0_1;
                    o[2] = a0_2;
                    o[3] = a1_0;
                    o[4] = a1_1;
                    o[5] = a1_2;
                    o[6] = a2_0;
                    o[7] = a2_1;
                    o[8] = a2_2;
                    o[9] = a3_0;
                    o[10] = a3_1;
                    o[11] = a3_2;
                    if (p0) {
                        om[0] = a0_0;
                        om[1] = a0_1;
                        om[2] = a0_2;
                        om[3] = a1_0;
                        om[4] = a1_1;
                        om[5] = a1_2;
                        om[6] = a2_0;
                        om[7] = a2_1;
                        om[8] = a2_2;
                        om[9] = a3_0;
                        om[10] = a3_1;
                        om[11] = a3_2;
                    }
                } else {
                    r[0] = a0_0;
                    r[1] = a0_1;
                    r[2] = a0_2;
                    r[3] = a1_0;
                    r[4] = a1_1;
                    r[5] = a1_2;
                    r[6] = a2_0;
                    r[7] = a2_1;
                    r[8] = a2_2;
                    r[9] = a3_0;
                    r[10] = a3_1;
                    r[11] = a3_2;
                }
            }
            if (p0 != p1) {
                for (int t = 0; t < 4; t++) {
                    int l = l0 + t;
                    int p = l < NAM_A2LITE_MAX_BUFFER_SIZE ? out_cols : (l >= out_cols ? -out_cols : 0);
                    for (int i = 0; i < 3; i++) {
                        o[t * 3 + i] = r[t * 3 + i];
                        if (p) o[(t + p) * 3 + i] = r[t * 3 + i];
                    }
                }
            }
        }
    }
    for (; f < nf; f++) {
        float act[3];
        const float cv0_0 = cond[(f + 0) * 1 + 0];
        float* restrict h = head + f * 3;
        {
            float a0_0 = cb[0];
            float a0_1 = cb[1];
            float a0_2 = cb[2];
            const float* restrict wk = w;
            for (int k = 0; k < 6; k++) {
                const float* restrict xk = tap[k] + f * 3;
                {
                    float x0_0 = xk[0];
                    float x0_1 = xk[1];
                    float w0_0 = wk[0];
                    float w0_1 = wk[1];
                    float w0_2 = wk[2];
                    float w1_0 = wk[3];
                    float w1_1 = wk[4];
                    float w1_2 = wk[5];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_0), "+w"(x0_1), "+w"(w0_0), "+w"(w0_1), "+w"(w0_2), "+w"(w1_0), "+w"(w1_1), "+w"(w1_2));
#endif
                    a0_0 = NAM_FMA(w0_0, x0_0, a0_0);
                    a0_1 = NAM_FMA(w0_1, x0_0, a0_1);
                    a0_2 = NAM_FMA(w0_2, x0_0, a0_2);
                    a0_0 = NAM_FMA(w1_0, x0_1, a0_0);
                    a0_1 = NAM_FMA(w1_1, x0_1, a0_1);
                    a0_2 = NAM_FMA(w1_2, x0_1, a0_2);
                }
                {
                    float x0_2 = xk[2];
                    float w2_0 = wk[6];
                    float w2_1 = wk[7];
                    float w2_2 = wk[8];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_2), "+w"(w2_0), "+w"(w2_1), "+w"(w2_2));
#endif
                    a0_0 = NAM_FMA(w2_0, x0_2, a0_0);
                    a0_1 = NAM_FMA(w2_1, x0_2, a0_1);
                    a0_2 = NAM_FMA(w2_2, x0_2, a0_2);
                }
                wk += 9;
            }
            float m0_0 = mx[0];
            float m0_1 = mx[1];
            float m0_2 = mx[2];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(m0_0), "+w"(m0_1), "+w"(m0_2));
#endif
            a0_0 = NAM_FMA(m0_0, cv0_0, a0_0);
            a0_1 = NAM_FMA(m0_1, cv0_0, a0_1);
            a0_2 = NAM_FMA(m0_2, cv0_0, a0_2);
            const float s_a0_0 = a0_0 * 0.01f;
            const float s_a0_1 = a0_1 * 0.01f;
            const float s_a0_2 = a0_2 * 0.01f;
            a0_0 = fmaxf(a0_0, s_a0_0);
            a0_1 = fmaxf(a0_1, s_a0_1);
            a0_2 = fmaxf(a0_2, s_a0_2);
            act[0] = a0_0;
            act[1] = a0_1;
            act[2] = a0_2;
            float h0_0 = h[0];
            float h0_1 = h[1];
            float h0_2 = h[2];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(h0_0), "+w"(h0_1), "+w"(h0_2));
#endif
            h0_0 += a0_0;
            h0_1 += a0_1;
            h0_2 += a0_2;
            h[0] = h0_0;
            h[1] = h0_1;
            h[2] = h0_2;
        }
        if (out) {
            const float* restrict xin = tap[5] + f * 3;
            float* restrict o = out + (out_lin + f) * 3;
            int l0 = out_lin + f, p0 = 0, p1 = 0;
            if (out_cols) {
                p0 = l0 < NAM_A2LITE_MAX_BUFFER_SIZE ? out_cols : (l0 >= out_cols ? -out_cols : 0);
                int l1 = l0 + 0;
                p1 = l1 < NAM_A2LITE_MAX_BUFFER_SIZE ? out_cols : (l1 >= out_cols ? -out_cols : 0);
            }
            float r[3];
            float* restrict om = o + p0 * 3;
            {
                float a0_0 = lb[0];
                float a0_1 = lb[1];
                float a0_2 = lb[2];
                {
                    float x0_0 = act[0];
                    float x0_1 = act[1];
                    float w0_0 = lw[0];
                    float w0_1 = lw[1];
                    float w0_2 = lw[2];
                    float w1_0 = lw[3];
                    float w1_1 = lw[4];
                    float w1_2 = lw[5];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_0), "+w"(x0_1), "+w"(w0_0), "+w"(w0_1), "+w"(w0_2), "+w"(w1_0), "+w"(w1_1), "+w"(w1_2));
#endif
                    a0_0 = NAM_FMA(w0_0, x0_0, a0_0);
                    a0_1 = NAM_FMA(w0_1, x0_0, a0_1);
                    a0_2 = NAM_FMA(w0_2, x0_0, a0_2);
                    a0_0 = NAM_FMA(w1_0, x0_1, a0_0);
                    a0_1 = NAM_FMA(w1_1, x0_1, a0_1);
                    a0_2 = NAM_FMA(w1_2, x0_1, a0_2);
                }
                {
                    float x0_2 = act[2];
                    float w2_0 = lw[6];
                    float w2_1 = lw[7];
                    float w2_2 = lw[8];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_2), "+w"(w2_0), "+w"(w2_1), "+w"(w2_2));
#endif
                    a0_0 = NAM_FMA(w2_0, x0_2, a0_0);
                    a0_1 = NAM_FMA(w2_1, x0_2, a0_1);
                    a0_2 = NAM_FMA(w2_2, x0_2, a0_2);
                }
                float xi0_0 = xin[0];
                float xi0_1 = xin[1];
                float xi0_2 = xin[2];
#if NAM_PIN_FP
                __asm__ volatile("" : "+w"(xi0_0), "+w"(xi0_1), "+w"(xi0_2));
#endif
                a0_0 += xi0_0;
                a0_1 += xi0_1;
                a0_2 += xi0_2;
                if (p0 == p1) {
                    o[0] = a0_0;
                    o[1] = a0_1;
                    o[2] = a0_2;
                    if (p0) {
                        om[0] = a0_0;
                        om[1] = a0_1;
                        om[2] = a0_2;
                    }
                } else {
                    r[0] = a0_0;
                    r[1] = a0_1;
                    r[2] = a0_2;
                }
            }
            if (p0 != p1) {
                for (int t = 0; t < 1; t++) {
                    int l = l0 + t;
                    int p = l < NAM_A2LITE_MAX_BUFFER_SIZE ? out_cols : (l >= out_cols ? -out_cols : 0);
                    for (int i = 0; i < 3; i++) {
                        o[t * 3 + i] = r[t * 3 + i];
                        if (p) o[(t + p) * 3 + i] = r[t * 3 + i];
                    }
                }
            }
        }
    }
}
#endif

static NAM_NOINLINE void nam_la0_layer_k6(nam_a2lite_layer_t* restrict d, const nam_blk_t* restrict blk)
{
#if NAM_M7_ASM
    const float* restrict w = d->w;
    const float* restrict rb = d->rb;
    const int wp = d->wp, cols = d->cols, dil = d->dil;
    const float* tap[6];
    for (int k = 0; k < 6; k++) {
        int c = wp - (5 - k) * dil;
        if (c < 0) c += cols;
        tap[k] = rb + c * 3;
    }
    const float* restrict cb = w + 54;
    const float* restrict mx = w + 57;
    const float* restrict lw = w + 60;
    const float* restrict lb = w + 69;
    int f = 0;
#if NAM_M7_ASM
    /* Cortex-M7 asm tile: T=4; conv O=3 J=2; residual O=3 J=2 */
    {
        nam_tile_args_t ta;
        float act[12], r[12];
        int _rt, _rx, _rw, _rk, _rtmp;
        ta.tap = tap; ta.w = w; ta.cb = cb; ta.mx = mx; ta.act = act;
        ta.lw = lw; ta.lb = lb; ta.slope = 0.01f;
        for (; f + 4 <= blk->nf; f += 4) {
            ta.foff = f * 12;
            ta.cond = blk->cond + f * 1;
            ta.head = blk->head + f * 3;
            __asm__ volatile(
                "ldr %[rt], [%[a], #0]\n\t"
                "ldr %[rw], [%[a], #8]\n\t"
                "ldr %[rk], [%[a], #12]\n\t"
                "vldr d0, [%[rk], #0]\n\t"
                "vldr s2, [%[rk], #8]\n\t"
                "vldr s3, [%[rk], #0]\n\t"
                "vldr d2, [%[rk], #4]\n\t"
                "vldr d3, [%[rk], #0]\n\t"
                "vldr s8, [%[rk], #8]\n\t"
                "vldr s9, [%[rk], #0]\n\t"
                "vldr d5, [%[rk], #4]\n\t"
                "mov %[rk], #6\n\t"
                "1:\n\t"
                "ldr %[rx], [%[rt]], #4\n\t"
                "ldr %[rtmp], [%[a], #4]\n\t"
                "add %[rx], %[rx], %[rtmp]\n\t"
                "pld [%[rx], #48]\n\t"
                "vldr d6, [%[rx], #0]\n\t"
                "vldr d7, [%[rx], #12]\n\t"
                "vldr d8, [%[rx], #24]\n\t"
                "vldr d9, [%[rx], #36]\n\t"
                "vldr d10, [%[rw], #0]\n\t"
                "vldr d11, [%[rw], #8]\n\t"
                "vldr d12, [%[rw], #16]\n\t"
                "vfma.f32 s0, s20, s12\n\t"
                "vfma.f32 s3, s20, s14\n\t"
                "vfma.f32 s6, s20, s16\n\t"
                "vfma.f32 s9, s20, s18\n\t"
                "vfma.f32 s1, s21, s12\n\t"
                "vfma.f32 s4, s21, s14\n\t"
                "vfma.f32 s7, s21, s16\n\t"
                "vfma.f32 s10, s21, s18\n\t"
                "vfma.f32 s2, s22, s12\n\t"
                "vfma.f32 s5, s22, s14\n\t"
                "vfma.f32 s8, s22, s16\n\t"
                "vfma.f32 s11, s22, s18\n\t"
                "vfma.f32 s0, s23, s13\n\t"
                "vfma.f32 s3, s23, s15\n\t"
                "vfma.f32 s6, s23, s17\n\t"
                "vfma.f32 s9, s23, s19\n\t"
                "vfma.f32 s1, s24, s13\n\t"
                "vfma.f32 s4, s24, s15\n\t"
                "vfma.f32 s7, s24, s17\n\t"
                "vfma.f32 s10, s24, s19\n\t"
                "vfma.f32 s2, s25, s13\n\t"
                "vfma.f32 s5, s25, s15\n\t"
                "vfma.f32 s8, s25, s17\n\t"
                "vfma.f32 s11, s25, s19\n\t"
                "vldr s12, [%[rx], #8]\n\t"
                "vldr s14, [%[rx], #20]\n\t"
                "vldr s16, [%[rx], #32]\n\t"
                "vldr s18, [%[rx], #44]\n\t"
                "vldr d10, [%[rw], #24]\n\t"
                "vldr s22, [%[rw], #32]\n\t"
                "vfma.f32 s0, s20, s12\n\t"
                "vfma.f32 s3, s20, s14\n\t"
                "vfma.f32 s6, s20, s16\n\t"
                "vfma.f32 s9, s20, s18\n\t"
                "vfma.f32 s1, s21, s12\n\t"
                "vfma.f32 s4, s21, s14\n\t"
                "vfma.f32 s7, s21, s16\n\t"
                "vfma.f32 s10, s21, s18\n\t"
                "vfma.f32 s2, s22, s12\n\t"
                "vfma.f32 s5, s22, s14\n\t"
                "vfma.f32 s8, s22, s16\n\t"
                "vfma.f32 s11, s22, s18\n\t"
                "add %[rw], %[rw], #36\n\t"
                "subs %[rk], %[rk], #1\n\t"
                "bne 1b\n\t"
                "ldr %[rx], [%[a], #16]\n\t"
                "ldr %[rw], [%[a], #20]\n\t"
                "vldr s15, [%[rx], #0]\n\t"
                "vldr d8, [%[rx], #4]\n\t"
                "vldr s18, [%[rx], #12]\n\t"
                "vldr d6, [%[rw], #0]\n\t"
                "vldr s14, [%[rw], #8]\n\t"
                "vfma.f32 s0, s12, s15\n\t"
                "vfma.f32 s3, s12, s16\n\t"
                "vfma.f32 s6, s12, s17\n\t"
                "vfma.f32 s9, s12, s18\n\t"
                "vfma.f32 s1, s13, s15\n\t"
                "vfma.f32 s4, s13, s16\n\t"
                "vfma.f32 s7, s13, s17\n\t"
                "vfma.f32 s10, s13, s18\n\t"
                "vfma.f32 s2, s14, s15\n\t"
                "vfma.f32 s5, s14, s16\n\t"
                "vfma.f32 s8, s14, s17\n\t"
                "vfma.f32 s11, s14, s18\n\t"
                "vldr s12, [%[a], #52]\n\t"
                "vmul.f32 s13, s0, s12\n\t"
                "vmul.f32 s14, s1, s12\n\t"
                "vmul.f32 s15, s2, s12\n\t"
                "vmul.f32 s16, s3, s12\n\t"
                "vmul.f32 s17, s4, s12\n\t"
                "vmul.f32 s18, s5, s12\n\t"
                "vmul.f32 s19, s6, s12\n\t"
                "vmul.f32 s20, s7, s12\n\t"
                "vmul.f32 s21, s8, s12\n\t"
                "vmul.f32 s22, s9, s12\n\t"
                "vmul.f32 s23, s10, s12\n\t"
                "vmul.f32 s24, s11, s12\n\t"
                "vmaxnm.f32 s0, s0, s13\n\t"
                "vmaxnm.f32 s1, s1, s14\n\t"
                "vmaxnm.f32 s2, s2, s15\n\t"
                "vmaxnm.f32 s3, s3, s16\n\t"
                "vmaxnm.f32 s4, s4, s17\n\t"
                "vmaxnm.f32 s5, s5, s18\n\t"
                "vmaxnm.f32 s6, s6, s19\n\t"
                "vmaxnm.f32 s7, s7, s20\n\t"
                "vmaxnm.f32 s8, s8, s21\n\t"
                "vmaxnm.f32 s9, s9, s22\n\t"
                "vmaxnm.f32 s10, s10, s23\n\t"
                "vmaxnm.f32 s11, s11, s24\n\t"
                "ldr %[rx], [%[a], #24]\n\t"
                "vstr d0, [%[rx], #0]\n\t"
                "vstr d1, [%[rx], #8]\n\t"
                "vstr d2, [%[rx], #16]\n\t"
                "vstr d3, [%[rx], #24]\n\t"
                "vstr d4, [%[rx], #32]\n\t"
                "vstr d5, [%[rx], #40]\n\t"
                "ldr %[rw], [%[a], #28]\n\t"
                "vldr d6, [%[rw], #0]\n\t"
                "vldr d7, [%[rw], #8]\n\t"
                "vldr d8, [%[rw], #16]\n\t"
                "vldr d9, [%[rw], #24]\n\t"
                "vldr d10, [%[rw], #32]\n\t"
                "vldr d11, [%[rw], #40]\n\t"
                "vadd.f32 s12, s12, s0\n\t"
                "vadd.f32 s13, s13, s1\n\t"
                "vadd.f32 s14, s14, s2\n\t"
                "vadd.f32 s15, s15, s3\n\t"
                "vadd.f32 s16, s16, s4\n\t"
                "vadd.f32 s17, s17, s5\n\t"
                "vadd.f32 s18, s18, s6\n\t"
                "vadd.f32 s19, s19, s7\n\t"
                "vadd.f32 s20, s20, s8\n\t"
                "vadd.f32 s21, s21, s9\n\t"
                "vadd.f32 s22, s22, s10\n\t"
                "vadd.f32 s23, s23, s11\n\t"
                "vstr d6, [%[rw], #0]\n\t"
                "vstr d7, [%[rw], #8]\n\t"
                "vstr d8, [%[rw], #16]\n\t"
                "vstr d9, [%[rw], #24]\n\t"
                "vstr d10, [%[rw], #32]\n\t"
                "vstr d11, [%[rw], #40]\n\t"
                : [rt] "=&r"(_rt), [rx] "=&r"(_rx), [rw] "=&r"(_rw), [rk] "=&r"(_rk), [rtmp] "=&r"(_rtmp)
                : [a] "r"(&ta)
                : "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11", "s12", "s13", "s14", "s15", "s16", "s17", "s18", "s19", "s20", "s21", "s22", "s23", "s24", "s25", "s26", "s27", "s28", "s29", "s30", "s31", "cc", "memory");
            if (d->out) {
                int l0 = d[1].wp + f, p0 = 0, p1 = 0;
                if (d->out_cols) {
                    p0 = l0 < NAM_A2LITE_MAX_BUFFER_SIZE ? d->out_cols : (l0 >= d->out_cols ? -d->out_cols : 0);
                    int l1 = l0 + 3;
                    p1 = l1 < NAM_A2LITE_MAX_BUFFER_SIZE ? d->out_cols : (l1 >= d->out_cols ? -d->out_cols : 0);
                }
                ta.xin = tap[5] + f * 3;
                if (p0 == p1) {
                    ta.o = d->out + l0 * 3;
                    ta.om = ta.o + p0 * 3;
                } else {
                    ta.o = ta.om = r;
                }
                __asm__ volatile(
                    "ldr %[rx], [%[a], #24]\n\t"
                    "ldr %[rw], [%[a], #32]\n\t"
                    "ldr %[rt], [%[a], #36]\n\t"
                    "ldr %[rk], [%[a], #40]\n\t"
                    "vldr d0, [%[rt], #0]\n\t"
                    "vldr s2, [%[rt], #8]\n\t"
                    "vldr s3, [%[rt], #0]\n\t"
                    "vldr d2, [%[rt], #4]\n\t"
                    "vldr d3, [%[rt], #0]\n\t"
                    "vldr s8, [%[rt], #8]\n\t"
                    "vldr s9, [%[rt], #0]\n\t"
                    "vldr d5, [%[rt], #4]\n\t"
                    "vldr d6, [%[rx], #0]\n\t"
                    "vldr d7, [%[rx], #12]\n\t"
                    "vldr d8, [%[rx], #24]\n\t"
                    "vldr d9, [%[rx], #36]\n\t"
                    "vldr d10, [%[rw], #0]\n\t"
                    "vldr d11, [%[rw], #8]\n\t"
                    "vldr d12, [%[rw], #16]\n\t"
                    "vfma.f32 s0, s20, s12\n\t"
                    "vfma.f32 s3, s20, s14\n\t"
                    "vfma.f32 s6, s20, s16\n\t"
                    "vfma.f32 s9, s20, s18\n\t"
                    "vfma.f32 s1, s21, s12\n\t"
                    "vfma.f32 s4, s21, s14\n\t"
                    "vfma.f32 s7, s21, s16\n\t"
                    "vfma.f32 s10, s21, s18\n\t"
                    "vfma.f32 s2, s22, s12\n\t"
                    "vfma.f32 s5, s22, s14\n\t"
                    "vfma.f32 s8, s22, s16\n\t"
                    "vfma.f32 s11, s22, s18\n\t"
                    "vfma.f32 s0, s23, s13\n\t"
                    "vfma.f32 s3, s23, s15\n\t"
                    "vfma.f32 s6, s23, s17\n\t"
                    "vfma.f32 s9, s23, s19\n\t"
                    "vfma.f32 s1, s24, s13\n\t"
                    "vfma.f32 s4, s24, s15\n\t"
                    "vfma.f32 s7, s24, s17\n\t"
                    "vfma.f32 s10, s24, s19\n\t"
                    "vfma.f32 s2, s25, s13\n\t"
                    "vfma.f32 s5, s25, s15\n\t"
                    "vfma.f32 s8, s25, s17\n\t"
                    "vfma.f32 s11, s25, s19\n\t"
                    "vldr s12, [%[rx], #8]\n\t"
                    "vldr s14, [%[rx], #20]\n\t"
                    "vldr s16, [%[rx], #32]\n\t"
                    "vldr s18, [%[rx], #44]\n\t"
                    "vldr d10, [%[rw], #24]\n\t"
                    "vldr s22, [%[rw], #32]\n\t"
                    "vfma.f32 s0, s20, s12\n\t"
                    "vfma.f32 s3, s20, s14\n\t"
                    "vfma.f32 s6, s20, s16\n\t"
                    "vfma.f32 s9, s20, s18\n\t"
                    "vfma.f32 s1, s21, s12\n\t"
                    "vfma.f32 s4, s21, s14\n\t"
                    "vfma.f32 s7, s21, s16\n\t"
                    "vfma.f32 s10, s21, s18\n\t"
                    "vfma.f32 s2, s22, s12\n\t"
                    "vfma.f32 s5, s22, s14\n\t"
                    "vfma.f32 s8, s22, s16\n\t"
                    "vfma.f32 s11, s22, s18\n\t"
                    "vldr d6, [%[rk], #0]\n\t"
                    "vldr d7, [%[rk], #8]\n\t"
                    "vldr d8, [%[rk], #16]\n\t"
                    "vldr d9, [%[rk], #24]\n\t"
                    "vldr d10, [%[rk], #32]\n\t"
                    "vldr d11, [%[rk], #40]\n\t"
                    "vadd.f32 s0, s0, s12\n\t"
                    "vadd.f32 s1, s1, s13\n\t"
                    "vadd.f32 s2, s2, s14\n\t"
                    "vadd.f32 s3, s3, s15\n\t"
                    "vadd.f32 s4, s4, s16\n\t"
                    "vadd.f32 s5, s5, s17\n\t"
                    "vadd.f32 s6, s6, s18\n\t"
                    "vadd.f32 s7, s7, s19\n\t"
                    "vadd.f32 s8, s8, s20\n\t"
                    "vadd.f32 s9, s9, s21\n\t"
                    "vadd.f32 s10, s10, s22\n\t"
                    "vadd.f32 s11, s11, s23\n\t"
                    "ldr %[rtmp], [%[a], #44]\n\t"
                    "vstr d0, [%[rtmp], #0]\n\t"
                    "vstr d1, [%[rtmp], #8]\n\t"
                    "vstr d2, [%[rtmp], #16]\n\t"
                    "vstr d3, [%[rtmp], #24]\n\t"
                    "vstr d4, [%[rtmp], #32]\n\t"
                    "vstr d5, [%[rtmp], #40]\n\t"
                    "ldr %[rt], [%[a], #48]\n\t"
                    "cmp %[rt], %[rtmp]\n\t"
                    "beq 2f\n\t"
                    "vstr d0, [%[rt], #0]\n\t"
                    "vstr d1, [%[rt], #8]\n\t"
                    "vstr d2, [%[rt], #16]\n\t"
                    "vstr d3, [%[rt], #24]\n\t"
                    "vstr d4, [%[rt], #32]\n\t"
                    "vstr d5, [%[rt], #40]\n\t"
                    "2:\n\t"
                    "ldr %[rt], [%[a], #36]\n\t"
                    : [rt] "=&r"(_rt), [rx] "=&r"(_rx), [rw] "=&r"(_rw), [rk] "=&r"(_rk), [rtmp] "=&r"(_rtmp)
                    : [a] "r"(&ta)
                    : "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11", "s12", "s13", "s14", "s15", "s16", "s17", "s18", "s19", "s20", "s21", "s22", "s23", "s24", "s25", "s26", "s27", "s28", "s29", "s30", "s31", "cc", "memory");
                if (p0 != p1) {
                    for (int t = 0; t < 4; t++) {
                        int l = l0 + t;
                        int p = l < NAM_A2LITE_MAX_BUFFER_SIZE ? d->out_cols : (l >= d->out_cols ? -d->out_cols : 0);
                        for (int i = 0; i < 3; i++) {
                            d->out[l * 3 + i] = r[t * 3 + i];
                            if (p) d->out[(l + p) * 3 + i] = r[t * 3 + i];
                        }
                    }
                }
            }
        }
        (void)_rt; (void)_rx; (void)_rw; (void)_rk; (void)_rtmp;
    }
#endif
    for (; f + 4 <= blk->nf; f += 4) {
        float act[12];
        const float cv0_0 = blk->cond[(f + 0) * 1 + 0];
        const float cv1_0 = blk->cond[(f + 1) * 1 + 0];
        const float cv2_0 = blk->cond[(f + 2) * 1 + 0];
        const float cv3_0 = blk->cond[(f + 3) * 1 + 0];
        float* restrict h = blk->head + f * 3;
        {
            float a0_0 = cb[0];
            float a0_1 = cb[1];
            float a0_2 = cb[2];
            float a1_0 = cb[0];
            float a1_1 = cb[1];
            float a1_2 = cb[2];
            float a2_0 = cb[0];
            float a2_1 = cb[1];
            float a2_2 = cb[2];
            float a3_0 = cb[0];
            float a3_1 = cb[1];
            float a3_2 = cb[2];
            const float* restrict wk = w;
            for (int k = 0; k < 6; k++) {
                const float* restrict xk = tap[k] + f * 3;
                {
                    float x0_0 = xk[0];
                    float x0_1 = xk[1];
                    float x1_0 = xk[3];
                    float x1_1 = xk[4];
                    float x2_0 = xk[6];
                    float x2_1 = xk[7];
                    float x3_0 = xk[9];
                    float x3_1 = xk[10];
                    float w0_0 = wk[0];
                    float w0_1 = wk[1];
                    float w0_2 = wk[2];
                    float w1_0 = wk[3];
                    float w1_1 = wk[4];
                    float w1_2 = wk[5];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_0), "+w"(x0_1), "+w"(x1_0), "+w"(x1_1), "+w"(x2_0), "+w"(x2_1), "+w"(x3_0), "+w"(x3_1), "+w"(w0_0), "+w"(w0_1), "+w"(w0_2), "+w"(w1_0), "+w"(w1_1), "+w"(w1_2));
#endif
                    a0_0 = NAM_FMA(w0_0, x0_0, a0_0);
                    a1_0 = NAM_FMA(w0_0, x1_0, a1_0);
                    a2_0 = NAM_FMA(w0_0, x2_0, a2_0);
                    a3_0 = NAM_FMA(w0_0, x3_0, a3_0);
                    a0_1 = NAM_FMA(w0_1, x0_0, a0_1);
                    a1_1 = NAM_FMA(w0_1, x1_0, a1_1);
                    a2_1 = NAM_FMA(w0_1, x2_0, a2_1);
                    a3_1 = NAM_FMA(w0_1, x3_0, a3_1);
                    a0_2 = NAM_FMA(w0_2, x0_0, a0_2);
                    a1_2 = NAM_FMA(w0_2, x1_0, a1_2);
                    a2_2 = NAM_FMA(w0_2, x2_0, a2_2);
                    a3_2 = NAM_FMA(w0_2, x3_0, a3_2);
                    a0_0 = NAM_FMA(w1_0, x0_1, a0_0);
                    a1_0 = NAM_FMA(w1_0, x1_1, a1_0);
                    a2_0 = NAM_FMA(w1_0, x2_1, a2_0);
                    a3_0 = NAM_FMA(w1_0, x3_1, a3_0);
                    a0_1 = NAM_FMA(w1_1, x0_1, a0_1);
                    a1_1 = NAM_FMA(w1_1, x1_1, a1_1);
                    a2_1 = NAM_FMA(w1_1, x2_1, a2_1);
                    a3_1 = NAM_FMA(w1_1, x3_1, a3_1);
                    a0_2 = NAM_FMA(w1_2, x0_1, a0_2);
                    a1_2 = NAM_FMA(w1_2, x1_1, a1_2);
                    a2_2 = NAM_FMA(w1_2, x2_1, a2_2);
                    a3_2 = NAM_FMA(w1_2, x3_1, a3_2);
                }
                {
                    float x0_2 = xk[2];
                    float x1_2 = xk[5];
                    float x2_2 = xk[8];
                    float x3_2 = xk[11];
                    float w2_0 = wk[6];
                    float w2_1 = wk[7];
                    float w2_2 = wk[8];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_2), "+w"(x1_2), "+w"(x2_2), "+w"(x3_2), "+w"(w2_0), "+w"(w2_1), "+w"(w2_2));
#endif
                    a0_0 = NAM_FMA(w2_0, x0_2, a0_0);
                    a1_0 = NAM_FMA(w2_0, x1_2, a1_0);
                    a2_0 = NAM_FMA(w2_0, x2_2, a2_0);
                    a3_0 = NAM_FMA(w2_0, x3_2, a3_0);
                    a0_1 = NAM_FMA(w2_1, x0_2, a0_1);
                    a1_1 = NAM_FMA(w2_1, x1_2, a1_1);
                    a2_1 = NAM_FMA(w2_1, x2_2, a2_1);
                    a3_1 = NAM_FMA(w2_1, x3_2, a3_1);
                    a0_2 = NAM_FMA(w2_2, x0_2, a0_2);
                    a1_2 = NAM_FMA(w2_2, x1_2, a1_2);
                    a2_2 = NAM_FMA(w2_2, x2_2, a2_2);
                    a3_2 = NAM_FMA(w2_2, x3_2, a3_2);
                }
                wk += 9;
            }
            float m0_0 = mx[0];
            float m0_1 = mx[1];
            float m0_2 = mx[2];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(m0_0), "+w"(m0_1), "+w"(m0_2));
#endif
            a0_0 = NAM_FMA(m0_0, cv0_0, a0_0);
            a1_0 = NAM_FMA(m0_0, cv1_0, a1_0);
            a2_0 = NAM_FMA(m0_0, cv2_0, a2_0);
            a3_0 = NAM_FMA(m0_0, cv3_0, a3_0);
            a0_1 = NAM_FMA(m0_1, cv0_0, a0_1);
            a1_1 = NAM_FMA(m0_1, cv1_0, a1_1);
            a2_1 = NAM_FMA(m0_1, cv2_0, a2_1);
            a3_1 = NAM_FMA(m0_1, cv3_0, a3_1);
            a0_2 = NAM_FMA(m0_2, cv0_0, a0_2);
            a1_2 = NAM_FMA(m0_2, cv1_0, a1_2);
            a2_2 = NAM_FMA(m0_2, cv2_0, a2_2);
            a3_2 = NAM_FMA(m0_2, cv3_0, a3_2);
            const float s_a0_0 = a0_0 * 0.01f;
            const float s_a0_1 = a0_1 * 0.01f;
            const float s_a0_2 = a0_2 * 0.01f;
            const float s_a1_0 = a1_0 * 0.01f;
            const float s_a1_1 = a1_1 * 0.01f;
            const float s_a1_2 = a1_2 * 0.01f;
            const float s_a2_0 = a2_0 * 0.01f;
            const float s_a2_1 = a2_1 * 0.01f;
            a0_0 = fmaxf(a0_0, s_a0_0);
            a0_1 = fmaxf(a0_1, s_a0_1);
            a0_2 = fmaxf(a0_2, s_a0_2);
            a1_0 = fmaxf(a1_0, s_a1_0);
            a1_1 = fmaxf(a1_1, s_a1_1);
            a1_2 = fmaxf(a1_2, s_a1_2);
            a2_0 = fmaxf(a2_0, s_a2_0);
            a2_1 = fmaxf(a2_1, s_a2_1);
            act[0] = a0_0;
            act[1] = a0_1;
            act[2] = a0_2;
            act[3] = a1_0;
            act[4] = a1_1;
            act[5] = a1_2;
            act[6] = a2_0;
            act[7] = a2_1;
            float h0_0 = h[0];
            float h0_1 = h[1];
            float h0_2 = h[2];
            float h1_0 = h[3];
            float h1_1 = h[4];
            float h1_2 = h[5];
            float h2_0 = h[6];
            float h2_1 = h[7];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(h0_0), "+w"(h0_1), "+w"(h0_2), "+w"(h1_0), "+w"(h1_1), "+w"(h1_2), "+w"(h2_0), "+w"(h2_1));
#endif
            h0_0 += a0_0;
            h0_1 += a0_1;
            h0_2 += a0_2;
            h1_0 += a1_0;
            h1_1 += a1_1;
            h1_2 += a1_2;
            h2_0 += a2_0;
            h2_1 += a2_1;
            h[0] = h0_0;
            h[1] = h0_1;
            h[2] = h0_2;
            h[3] = h1_0;
            h[4] = h1_1;
            h[5] = h1_2;
            h[6] = h2_0;
            h[7] = h2_1;
            const float s_a2_2 = a2_2 * 0.01f;
            const float s_a3_0 = a3_0 * 0.01f;
            const float s_a3_1 = a3_1 * 0.01f;
            const float s_a3_2 = a3_2 * 0.01f;
            a2_2 = fmaxf(a2_2, s_a2_2);
            a3_0 = fmaxf(a3_0, s_a3_0);
            a3_1 = fmaxf(a3_1, s_a3_1);
            a3_2 = fmaxf(a3_2, s_a3_2);
            act[8] = a2_2;
            act[9] = a3_0;
            act[10] = a3_1;
            act[11] = a3_2;
            float h2_2 = h[8];
            float h3_0 = h[9];
            float h3_1 = h[10];
            float h3_2 = h[11];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(h2_2), "+w"(h3_0), "+w"(h3_1), "+w"(h3_2));
#endif
            h2_2 += a2_2;
            h3_0 += a3_0;
            h3_1 += a3_1;
            h3_2 += a3_2;
            h[8] = h2_2;
            h[9] = h3_0;
            h[10] = h3_1;
            h[11] = h3_2;
        }
        if (d->out) {
            const float* restrict xin = tap[5] + f * 3;
            float* restrict o = d->out + (d[1].wp + f) * 3;
            int l0 = d[1].wp + f, p0 = 0, p1 = 0;
            if (d->out_cols) {
                p0 = l0 < NAM_A2LITE_MAX_BUFFER_SIZE ? d->out_cols : (l0 >= d->out_cols ? -d->out_cols : 0);
                int l1 = l0 + 3;
                p1 = l1 < NAM_A2LITE_MAX_BUFFER_SIZE ? d->out_cols : (l1 >= d->out_cols ? -d->out_cols : 0);
            }
            float r[12];
            float* restrict om = o + p0 * 3;
            {
                float a0_0 = lb[0];
                float a0_1 = lb[1];
                float a0_2 = lb[2];
                float a1_0 = lb[0];
                float a1_1 = lb[1];
                float a1_2 = lb[2];
                float a2_0 = lb[0];
                float a2_1 = lb[1];
                float a2_2 = lb[2];
                float a3_0 = lb[0];
                float a3_1 = lb[1];
                float a3_2 = lb[2];
                {
                    float x0_0 = act[0];
                    float x0_1 = act[1];
                    float x1_0 = act[3];
                    float x1_1 = act[4];
                    float x2_0 = act[6];
                    float x2_1 = act[7];
                    float x3_0 = act[9];
                    float x3_1 = act[10];
                    float w0_0 = lw[0];
                    float w0_1 = lw[1];
                    float w0_2 = lw[2];
                    float w1_0 = lw[3];
                    float w1_1 = lw[4];
                    float w1_2 = lw[5];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_0), "+w"(x0_1), "+w"(x1_0), "+w"(x1_1), "+w"(x2_0), "+w"(x2_1), "+w"(x3_0), "+w"(x3_1), "+w"(w0_0), "+w"(w0_1), "+w"(w0_2), "+w"(w1_0), "+w"(w1_1), "+w"(w1_2));
#endif
                    a0_0 = NAM_FMA(w0_0, x0_0, a0_0);
                    a1_0 = NAM_FMA(w0_0, x1_0, a1_0);
                    a2_0 = NAM_FMA(w0_0, x2_0, a2_0);
                    a3_0 = NAM_FMA(w0_0, x3_0, a3_0);
                    a0_1 = NAM_FMA(w0_1, x0_0, a0_1);
                    a1_1 = NAM_FMA(w0_1, x1_0, a1_1);
                    a2_1 = NAM_FMA(w0_1, x2_0, a2_1);
                    a3_1 = NAM_FMA(w0_1, x3_0, a3_1);
                    a0_2 = NAM_FMA(w0_2, x0_0, a0_2);
                    a1_2 = NAM_FMA(w0_2, x1_0, a1_2);
                    a2_2 = NAM_FMA(w0_2, x2_0, a2_2);
                    a3_2 = NAM_FMA(w0_2, x3_0, a3_2);
                    a0_0 = NAM_FMA(w1_0, x0_1, a0_0);
                    a1_0 = NAM_FMA(w1_0, x1_1, a1_0);
                    a2_0 = NAM_FMA(w1_0, x2_1, a2_0);
                    a3_0 = NAM_FMA(w1_0, x3_1, a3_0);
                    a0_1 = NAM_FMA(w1_1, x0_1, a0_1);
                    a1_1 = NAM_FMA(w1_1, x1_1, a1_1);
                    a2_1 = NAM_FMA(w1_1, x2_1, a2_1);
                    a3_1 = NAM_FMA(w1_1, x3_1, a3_1);
                    a0_2 = NAM_FMA(w1_2, x0_1, a0_2);
                    a1_2 = NAM_FMA(w1_2, x1_1, a1_2);
                    a2_2 = NAM_FMA(w1_2, x2_1, a2_2);
                    a3_2 = NAM_FMA(w1_2, x3_1, a3_2);
                }
                {
                    float x0_2 = act[2];
                    float x1_2 = act[5];
                    float x2_2 = act[8];
                    float x3_2 = act[11];
                    float w2_0 = lw[6];
                    float w2_1 = lw[7];
                    float w2_2 = lw[8];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_2), "+w"(x1_2), "+w"(x2_2), "+w"(x3_2), "+w"(w2_0), "+w"(w2_1), "+w"(w2_2));
#endif
                    a0_0 = NAM_FMA(w2_0, x0_2, a0_0);
                    a1_0 = NAM_FMA(w2_0, x1_2, a1_0);
                    a2_0 = NAM_FMA(w2_0, x2_2, a2_0);
                    a3_0 = NAM_FMA(w2_0, x3_2, a3_0);
                    a0_1 = NAM_FMA(w2_1, x0_2, a0_1);
                    a1_1 = NAM_FMA(w2_1, x1_2, a1_1);
                    a2_1 = NAM_FMA(w2_1, x2_2, a2_1);
                    a3_1 = NAM_FMA(w2_1, x3_2, a3_1);
                    a0_2 = NAM_FMA(w2_2, x0_2, a0_2);
                    a1_2 = NAM_FMA(w2_2, x1_2, a1_2);
                    a2_2 = NAM_FMA(w2_2, x2_2, a2_2);
                    a3_2 = NAM_FMA(w2_2, x3_2, a3_2);
                }
                float xi0_0 = xin[0];
                float xi0_1 = xin[1];
                float xi0_2 = xin[2];
                float xi1_0 = xin[3];
                float xi1_1 = xin[4];
                float xi1_2 = xin[5];
                float xi2_0 = xin[6];
                float xi2_1 = xin[7];
#if NAM_PIN_FP
                __asm__ volatile("" : "+w"(xi0_0), "+w"(xi0_1), "+w"(xi0_2), "+w"(xi1_0), "+w"(xi1_1), "+w"(xi1_2), "+w"(xi2_0), "+w"(xi2_1));
#endif
                a0_0 += xi0_0;
                a0_1 += xi0_1;
                a0_2 += xi0_2;
                a1_0 += xi1_0;
                a1_1 += xi1_1;
                a1_2 += xi1_2;
                a2_0 += xi2_0;
                a2_1 += xi2_1;
                float xi2_2 = xin[8];
                float xi3_0 = xin[9];
                float xi3_1 = xin[10];
                float xi3_2 = xin[11];
#if NAM_PIN_FP
                __asm__ volatile("" : "+w"(xi2_2), "+w"(xi3_0), "+w"(xi3_1), "+w"(xi3_2));
#endif
                a2_2 += xi2_2;
                a3_0 += xi3_0;
                a3_1 += xi3_1;
                a3_2 += xi3_2;
                if (p0 == p1) {
                    o[0] = a0_0;
                    o[1] = a0_1;
                    o[2] = a0_2;
                    o[3] = a1_0;
                    o[4] = a1_1;
                    o[5] = a1_2;
                    o[6] = a2_0;
                    o[7] = a2_1;
                    o[8] = a2_2;
                    o[9] = a3_0;
                    o[10] = a3_1;
                    o[11] = a3_2;
                    if (p0) {
                        om[0] = a0_0;
                        om[1] = a0_1;
                        om[2] = a0_2;
                        om[3] = a1_0;
                        om[4] = a1_1;
                        om[5] = a1_2;
                        om[6] = a2_0;
                        om[7] = a2_1;
                        om[8] = a2_2;
                        om[9] = a3_0;
                        om[10] = a3_1;
                        om[11] = a3_2;
                    }
                } else {
                    r[0] = a0_0;
                    r[1] = a0_1;
                    r[2] = a0_2;
                    r[3] = a1_0;
                    r[4] = a1_1;
                    r[5] = a1_2;
                    r[6] = a2_0;
                    r[7] = a2_1;
                    r[8] = a2_2;
                    r[9] = a3_0;
                    r[10] = a3_1;
                    r[11] = a3_2;
                }
            }
            if (p0 != p1) {
                for (int t = 0; t < 4; t++) {
                    int l = l0 + t;
                    int p = l < NAM_A2LITE_MAX_BUFFER_SIZE ? d->out_cols : (l >= d->out_cols ? -d->out_cols : 0);
                    for (int i = 0; i < 3; i++) {
                        o[t * 3 + i] = r[t * 3 + i];
                        if (p) o[(t + p) * 3 + i] = r[t * 3 + i];
                    }
                }
            }
        }
    }
    for (; f < blk->nf; f++) {
        float act[3];
        const float cv0_0 = blk->cond[(f + 0) * 1 + 0];
        float* restrict h = blk->head + f * 3;
        {
            float a0_0 = cb[0];
            float a0_1 = cb[1];
            float a0_2 = cb[2];
            const float* restrict wk = w;
            for (int k = 0; k < 6; k++) {
                const float* restrict xk = tap[k] + f * 3;
                {
                    float x0_0 = xk[0];
                    float x0_1 = xk[1];
                    float w0_0 = wk[0];
                    float w0_1 = wk[1];
                    float w0_2 = wk[2];
                    float w1_0 = wk[3];
                    float w1_1 = wk[4];
                    float w1_2 = wk[5];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_0), "+w"(x0_1), "+w"(w0_0), "+w"(w0_1), "+w"(w0_2), "+w"(w1_0), "+w"(w1_1), "+w"(w1_2));
#endif
                    a0_0 = NAM_FMA(w0_0, x0_0, a0_0);
                    a0_1 = NAM_FMA(w0_1, x0_0, a0_1);
                    a0_2 = NAM_FMA(w0_2, x0_0, a0_2);
                    a0_0 = NAM_FMA(w1_0, x0_1, a0_0);
                    a0_1 = NAM_FMA(w1_1, x0_1, a0_1);
                    a0_2 = NAM_FMA(w1_2, x0_1, a0_2);
                }
                {
                    float x0_2 = xk[2];
                    float w2_0 = wk[6];
                    float w2_1 = wk[7];
                    float w2_2 = wk[8];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_2), "+w"(w2_0), "+w"(w2_1), "+w"(w2_2));
#endif
                    a0_0 = NAM_FMA(w2_0, x0_2, a0_0);
                    a0_1 = NAM_FMA(w2_1, x0_2, a0_1);
                    a0_2 = NAM_FMA(w2_2, x0_2, a0_2);
                }
                wk += 9;
            }
            float m0_0 = mx[0];
            float m0_1 = mx[1];
            float m0_2 = mx[2];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(m0_0), "+w"(m0_1), "+w"(m0_2));
#endif
            a0_0 = NAM_FMA(m0_0, cv0_0, a0_0);
            a0_1 = NAM_FMA(m0_1, cv0_0, a0_1);
            a0_2 = NAM_FMA(m0_2, cv0_0, a0_2);
            const float s_a0_0 = a0_0 * 0.01f;
            const float s_a0_1 = a0_1 * 0.01f;
            const float s_a0_2 = a0_2 * 0.01f;
            a0_0 = fmaxf(a0_0, s_a0_0);
            a0_1 = fmaxf(a0_1, s_a0_1);
            a0_2 = fmaxf(a0_2, s_a0_2);
            act[0] = a0_0;
            act[1] = a0_1;
            act[2] = a0_2;
            float h0_0 = h[0];
            float h0_1 = h[1];
            float h0_2 = h[2];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(h0_0), "+w"(h0_1), "+w"(h0_2));
#endif
            h0_0 += a0_0;
            h0_1 += a0_1;
            h0_2 += a0_2;
            h[0] = h0_0;
            h[1] = h0_1;
            h[2] = h0_2;
        }
        if (d->out) {
            const float* restrict xin = tap[5] + f * 3;
            float* restrict o = d->out + (d[1].wp + f) * 3;
            int l0 = d[1].wp + f, p0 = 0, p1 = 0;
            if (d->out_cols) {
                p0 = l0 < NAM_A2LITE_MAX_BUFFER_SIZE ? d->out_cols : (l0 >= d->out_cols ? -d->out_cols : 0);
                int l1 = l0 + 0;
                p1 = l1 < NAM_A2LITE_MAX_BUFFER_SIZE ? d->out_cols : (l1 >= d->out_cols ? -d->out_cols : 0);
            }
            float r[3];
            float* restrict om = o + p0 * 3;
            {
                float a0_0 = lb[0];
                float a0_1 = lb[1];
                float a0_2 = lb[2];
                {
                    float x0_0 = act[0];
                    float x0_1 = act[1];
                    float w0_0 = lw[0];
                    float w0_1 = lw[1];
                    float w0_2 = lw[2];
                    float w1_0 = lw[3];
                    float w1_1 = lw[4];
                    float w1_2 = lw[5];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_0), "+w"(x0_1), "+w"(w0_0), "+w"(w0_1), "+w"(w0_2), "+w"(w1_0), "+w"(w1_1), "+w"(w1_2));
#endif
                    a0_0 = NAM_FMA(w0_0, x0_0, a0_0);
                    a0_1 = NAM_FMA(w0_1, x0_0, a0_1);
                    a0_2 = NAM_FMA(w0_2, x0_0, a0_2);
                    a0_0 = NAM_FMA(w1_0, x0_1, a0_0);
                    a0_1 = NAM_FMA(w1_1, x0_1, a0_1);
                    a0_2 = NAM_FMA(w1_2, x0_1, a0_2);
                }
                {
                    float x0_2 = act[2];
                    float w2_0 = lw[6];
                    float w2_1 = lw[7];
                    float w2_2 = lw[8];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_2), "+w"(w2_0), "+w"(w2_1), "+w"(w2_2));
#endif
                    a0_0 = NAM_FMA(w2_0, x0_2, a0_0);
                    a0_1 = NAM_FMA(w2_1, x0_2, a0_1);
                    a0_2 = NAM_FMA(w2_2, x0_2, a0_2);
                }
                float xi0_0 = xin[0];
                float xi0_1 = xin[1];
                float xi0_2 = xin[2];
#if NAM_PIN_FP
                __asm__ volatile("" : "+w"(xi0_0), "+w"(xi0_1), "+w"(xi0_2));
#endif
                a0_0 += xi0_0;
                a0_1 += xi0_1;
                a0_2 += xi0_2;
                if (p0 == p1) {
                    o[0] = a0_0;
                    o[1] = a0_1;
                    o[2] = a0_2;
                    if (p0) {
                        om[0] = a0_0;
                        om[1] = a0_1;
                        om[2] = a0_2;
                    }
                } else {
                    r[0] = a0_0;
                    r[1] = a0_1;
                    r[2] = a0_2;
                }
            }
            if (p0 != p1) {
                for (int t = 0; t < 1; t++) {
                    int l = l0 + t;
                    int p = l < NAM_A2LITE_MAX_BUFFER_SIZE ? d->out_cols : (l >= d->out_cols ? -d->out_cols : 0);
                    for (int i = 0; i < 3; i++) {
                        o[t * 3 + i] = r[t * 3 + i];
                        if (p) o[(t + p) * 3 + i] = r[t * 3 + i];
                    }
                }
            }
        }
    }
#else
    nam_la0_layer_k6_c(d->w, d->rb, d->wp, d->cols, d->dil, blk->cond, blk->head,
        d->out, d[1].wp, d->out_cols, blk->nf);
#endif
    { const int n = d->wp + blk->nf; d->wp = n >= d->cols ? n - d->cols : n; }
}

/* Layer array 0, kernel size 15: C=3 B=3.
 * Conv tile T=4 frames x O=3 outputs, J=2 input channels per load run;
 * residual 1x1 tile T=4 x O=3, J=2. */
#if !NAM_M7_ASM
static NAM_NOINLINE void nam_la0_layer_k15_c(
    const float* restrict w, const float* restrict rb, int wp, int cols, int dil,
    const float* restrict cond, float* restrict head,
    float* restrict out, int out_lin, int out_cols, int nf)
{
    const float* tap[15];
    for (int k = 0; k < 15; k++) {
        int c = wp - (14 - k) * dil;
        if (c < 0) c += cols;
        tap[k] = rb + c * 3;
    }
    const float* restrict cb = w + 135;
    const float* restrict mx = w + 138;
    const float* restrict lw = w + 141;
    const float* restrict lb = w + 150;
    int f = 0;
    for (; f + 4 <= nf; f += 4) {
        float act[12];
        const float cv0_0 = cond[(f + 0) * 1 + 0];
        const float cv1_0 = cond[(f + 1) * 1 + 0];
        const float cv2_0 = cond[(f + 2) * 1 + 0];
        const float cv3_0 = cond[(f + 3) * 1 + 0];
        float* restrict h = head + f * 3;
        {
            float a0_0 = cb[0];
            float a0_1 = cb[1];
            float a0_2 = cb[2];
            float a1_0 = cb[0];
            float a1_1 = cb[1];
            float a1_2 = cb[2];
            float a2_0 = cb[0];
            float a2_1 = cb[1];
            float a2_2 = cb[2];
            float a3_0 = cb[0];
            float a3_1 = cb[1];
            float a3_2 = cb[2];
            const float* restrict wk = w;
            for (int k = 0; k < 15; k++) {
                const float* restrict xk = tap[k] + f * 3;
                {
                    float x0_0 = xk[0];
                    float x0_1 = xk[1];
                    float x1_0 = xk[3];
                    float x1_1 = xk[4];
                    float x2_0 = xk[6];
                    float x2_1 = xk[7];
                    float x3_0 = xk[9];
                    float x3_1 = xk[10];
                    float w0_0 = wk[0];
                    float w0_1 = wk[1];
                    float w0_2 = wk[2];
                    float w1_0 = wk[3];
                    float w1_1 = wk[4];
                    float w1_2 = wk[5];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_0), "+w"(x0_1), "+w"(x1_0), "+w"(x1_1), "+w"(x2_0), "+w"(x2_1), "+w"(x3_0), "+w"(x3_1), "+w"(w0_0), "+w"(w0_1), "+w"(w0_2), "+w"(w1_0), "+w"(w1_1), "+w"(w1_2));
#endif
                    a0_0 = NAM_FMA(w0_0, x0_0, a0_0);
                    a1_0 = NAM_FMA(w0_0, x1_0, a1_0);
                    a2_0 = NAM_FMA(w0_0, x2_0, a2_0);
                    a3_0 = NAM_FMA(w0_0, x3_0, a3_0);
                    a0_1 = NAM_FMA(w0_1, x0_0, a0_1);
                    a1_1 = NAM_FMA(w0_1, x1_0, a1_1);
                    a2_1 = NAM_FMA(w0_1, x2_0, a2_1);
                    a3_1 = NAM_FMA(w0_1, x3_0, a3_1);
                    a0_2 = NAM_FMA(w0_2, x0_0, a0_2);
                    a1_2 = NAM_FMA(w0_2, x1_0, a1_2);
                    a2_2 = NAM_FMA(w0_2, x2_0, a2_2);
                    a3_2 = NAM_FMA(w0_2, x3_0, a3_2);
                    a0_0 = NAM_FMA(w1_0, x0_1, a0_0);
                    a1_0 = NAM_FMA(w1_0, x1_1, a1_0);
                    a2_0 = NAM_FMA(w1_0, x2_1, a2_0);
                    a3_0 = NAM_FMA(w1_0, x3_1, a3_0);
                    a0_1 = NAM_FMA(w1_1, x0_1, a0_1);
                    a1_1 = NAM_FMA(w1_1, x1_1, a1_1);
                    a2_1 = NAM_FMA(w1_1, x2_1, a2_1);
                    a3_1 = NAM_FMA(w1_1, x3_1, a3_1);
                    a0_2 = NAM_FMA(w1_2, x0_1, a0_2);
                    a1_2 = NAM_FMA(w1_2, x1_1, a1_2);
                    a2_2 = NAM_FMA(w1_2, x2_1, a2_2);
                    a3_2 = NAM_FMA(w1_2, x3_1, a3_2);
                }
                {
                    float x0_2 = xk[2];
                    float x1_2 = xk[5];
                    float x2_2 = xk[8];
                    float x3_2 = xk[11];
                    float w2_0 = wk[6];
                    float w2_1 = wk[7];
                    float w2_2 = wk[8];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_2), "+w"(x1_2), "+w"(x2_2), "+w"(x3_2), "+w"(w2_0), "+w"(w2_1), "+w"(w2_2));
#endif
                    a0_0 = NAM_FMA(w2_0, x0_2, a0_0);
                    a1_0 = NAM_FMA(w2_0, x1_2, a1_0);
                    a2_0 = NAM_FMA(w2_0, x2_2, a2_0);
                    a3_0 = NAM_FMA(w2_0, x3_2, a3_0);
                    a0_1 = NAM_FMA(w2_1, x0_2, a0_1);
                    a1_1 = NAM_FMA(w2_1, x1_2, a1_1);
                    a2_1 = NAM_FMA(w2_1, x2_2, a2_1);
                    a3_1 = NAM_FMA(w2_1, x3_2, a3_1);
                    a0_2 = NAM_FMA(w2_2, x0_2, a0_2);
                    a1_2 = NAM_FMA(w2_2, x1_2, a1_2);
                    a2_2 = NAM_FMA(w2_2, x2_2, a2_2);
                    a3_2 = NAM_FMA(w2_2, x3_2, a3_2);
                }
                wk += 9;
            }
            float m0_0 = mx[0];
            float m0_1 = mx[1];
            float m0_2 = mx[2];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(m0_0), "+w"(m0_1), "+w"(m0_2));
#endif
            a0_0 = NAM_FMA(m0_0, cv0_0, a0_0);
            a1_0 = NAM_FMA(m0_0, cv1_0, a1_0);
            a2_0 = NAM_FMA(m0_0, cv2_0, a2_0);
            a3_0 = NAM_FMA(m0_0, cv3_0, a3_0);
            a0_1 = NAM_FMA(m0_1, cv0_0, a0_1);
            a1_1 = NAM_FMA(m0_1, cv1_0, a1_1);
            a2_1 = NAM_FMA(m0_1, cv2_0, a2_1);
            a3_1 = NAM_FMA(m0_1, cv3_0, a3_1);
            a0_2 = NAM_FMA(m0_2, cv0_0, a0_2);
            a1_2 = NAM_FMA(m0_2, cv1_0, a1_2);
            a2_2 = NAM_FMA(m0_2, cv2_0, a2_2);
            a3_2 = NAM_FMA(m0_2, cv3_0, a3_2);
            const float s_a0_0 = a0_0 * 0.01f;
            const float s_a0_1 = a0_1 * 0.01f;
            const float s_a0_2 = a0_2 * 0.01f;
            const float s_a1_0 = a1_0 * 0.01f;
            const float s_a1_1 = a1_1 * 0.01f;
            const float s_a1_2 = a1_2 * 0.01f;
            const float s_a2_0 = a2_0 * 0.01f;
            const float s_a2_1 = a2_1 * 0.01f;
            a0_0 = fmaxf(a0_0, s_a0_0);
            a0_1 = fmaxf(a0_1, s_a0_1);
            a0_2 = fmaxf(a0_2, s_a0_2);
            a1_0 = fmaxf(a1_0, s_a1_0);
            a1_1 = fmaxf(a1_1, s_a1_1);
            a1_2 = fmaxf(a1_2, s_a1_2);
            a2_0 = fmaxf(a2_0, s_a2_0);
            a2_1 = fmaxf(a2_1, s_a2_1);
            act[0] = a0_0;
            act[1] = a0_1;
            act[2] = a0_2;
            act[3] = a1_0;
            act[4] = a1_1;
            act[5] = a1_2;
            act[6] = a2_0;
            act[7] = a2_1;
            float h0_0 = h[0];
            float h0_1 = h[1];
            float h0_2 = h[2];
            float h1_0 = h[3];
            float h1_1 = h[4];
            float h1_2 = h[5];
            float h2_0 = h[6];
            float h2_1 = h[7];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(h0_0), "+w"(h0_1), "+w"(h0_2), "+w"(h1_0), "+w"(h1_1), "+w"(h1_2), "+w"(h2_0), "+w"(h2_1));
#endif
            h0_0 += a0_0;
            h0_1 += a0_1;
            h0_2 += a0_2;
            h1_0 += a1_0;
            h1_1 += a1_1;
            h1_2 += a1_2;
            h2_0 += a2_0;
            h2_1 += a2_1;
            h[0] = h0_0;
            h[1] = h0_1;
            h[2] = h0_2;
            h[3] = h1_0;
            h[4] = h1_1;
            h[5] = h1_2;
            h[6] = h2_0;
            h[7] = h2_1;
            const float s_a2_2 = a2_2 * 0.01f;
            const float s_a3_0 = a3_0 * 0.01f;
            const float s_a3_1 = a3_1 * 0.01f;
            const float s_a3_2 = a3_2 * 0.01f;
            a2_2 = fmaxf(a2_2, s_a2_2);
            a3_0 = fmaxf(a3_0, s_a3_0);
            a3_1 = fmaxf(a3_1, s_a3_1);
            a3_2 = fmaxf(a3_2, s_a3_2);
            act[8] = a2_2;
            act[9] = a3_0;
            act[10] = a3_1;
            act[11] = a3_2;
            float h2_2 = h[8];
            float h3_0 = h[9];
            float h3_1 = h[10];
            float h3_2 = h[11];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(h2_2), "+w"(h3_0), "+w"(h3_1), "+w"(h3_2));
#endif
            h2_2 += a2_2;
            h3_0 += a3_0;
            h3_1 += a3_1;
            h3_2 += a3_2;
            h[8] = h2_2;
            h[9] = h3_0;
            h[10] = h3_1;
            h[11] = h3_2;
        }
        if (out) {
            const float* restrict xin = tap[14] + f * 3;
            float* restrict o = out + (out_lin + f) * 3;
            int l0 = out_lin + f, p0 = 0, p1 = 0;
            if (out_cols) {
                p0 = l0 < NAM_A2LITE_MAX_BUFFER_SIZE ? out_cols : (l0 >= out_cols ? -out_cols : 0);
                int l1 = l0 + 3;
                p1 = l1 < NAM_A2LITE_MAX_BUFFER_SIZE ? out_cols : (l1 >= out_cols ? -out_cols : 0);
            }
            float r[12];
            float* restrict om = o + p0 * 3;
            {
                float a0_0 = lb[0];
                float a0_1 = lb[1];
                float a0_2 = lb[2];
                float a1_0 = lb[0];
                float a1_1 = lb[1];
                float a1_2 = lb[2];
                float a2_0 = lb[0];
                float a2_1 = lb[1];
                float a2_2 = lb[2];
                float a3_0 = lb[0];
                float a3_1 = lb[1];
                float a3_2 = lb[2];
                {
                    float x0_0 = act[0];
                    float x0_1 = act[1];
                    float x1_0 = act[3];
                    float x1_1 = act[4];
                    float x2_0 = act[6];
                    float x2_1 = act[7];
                    float x3_0 = act[9];
                    float x3_1 = act[10];
                    float w0_0 = lw[0];
                    float w0_1 = lw[1];
                    float w0_2 = lw[2];
                    float w1_0 = lw[3];
                    float w1_1 = lw[4];
                    float w1_2 = lw[5];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_0), "+w"(x0_1), "+w"(x1_0), "+w"(x1_1), "+w"(x2_0), "+w"(x2_1), "+w"(x3_0), "+w"(x3_1), "+w"(w0_0), "+w"(w0_1), "+w"(w0_2), "+w"(w1_0), "+w"(w1_1), "+w"(w1_2));
#endif
                    a0_0 = NAM_FMA(w0_0, x0_0, a0_0);
                    a1_0 = NAM_FMA(w0_0, x1_0, a1_0);
                    a2_0 = NAM_FMA(w0_0, x2_0, a2_0);
                    a3_0 = NAM_FMA(w0_0, x3_0, a3_0);
                    a0_1 = NAM_FMA(w0_1, x0_0, a0_1);
                    a1_1 = NAM_FMA(w0_1, x1_0, a1_1);
                    a2_1 = NAM_FMA(w0_1, x2_0, a2_1);
                    a3_1 = NAM_FMA(w0_1, x3_0, a3_1);
                    a0_2 = NAM_FMA(w0_2, x0_0, a0_2);
                    a1_2 = NAM_FMA(w0_2, x1_0, a1_2);
                    a2_2 = NAM_FMA(w0_2, x2_0, a2_2);
                    a3_2 = NAM_FMA(w0_2, x3_0, a3_2);
                    a0_0 = NAM_FMA(w1_0, x0_1, a0_0);
                    a1_0 = NAM_FMA(w1_0, x1_1, a1_0);
                    a2_0 = NAM_FMA(w1_0, x2_1, a2_0);
                    a3_0 = NAM_FMA(w1_0, x3_1, a3_0);
                    a0_1 = NAM_FMA(w1_1, x0_1, a0_1);
                    a1_1 = NAM_FMA(w1_1, x1_1, a1_1);
                    a2_1 = NAM_FMA(w1_1, x2_1, a2_1);
                    a3_1 = NAM_FMA(w1_1, x3_1, a3_1);
                    a0_2 = NAM_FMA(w1_2, x0_1, a0_2);
                    a1_2 = NAM_FMA(w1_2, x1_1, a1_2);
                    a2_2 = NAM_FMA(w1_2, x2_1, a2_2);
                    a3_2 = NAM_FMA(w1_2, x3_1, a3_2);
                }
                {
                    float x0_2 = act[2];
                    float x1_2 = act[5];
                    float x2_2 = act[8];
                    float x3_2 = act[11];
                    float w2_0 = lw[6];
                    float w2_1 = lw[7];
                    float w2_2 = lw[8];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_2), "+w"(x1_2), "+w"(x2_2), "+w"(x3_2), "+w"(w2_0), "+w"(w2_1), "+w"(w2_2));
#endif
                    a0_0 = NAM_FMA(w2_0, x0_2, a0_0);
                    a1_0 = NAM_FMA(w2_0, x1_2, a1_0);
                    a2_0 = NAM_FMA(w2_0, x2_2, a2_0);
                    a3_0 = NAM_FMA(w2_0, x3_2, a3_0);
                    a0_1 = NAM_FMA(w2_1, x0_2, a0_1);
                    a1_1 = NAM_FMA(w2_1, x1_2, a1_1);
                    a2_1 = NAM_FMA(w2_1, x2_2, a2_1);
                    a3_1 = NAM_FMA(w2_1, x3_2, a3_1);
                    a0_2 = NAM_FMA(w2_2, x0_2, a0_2);
                    a1_2 = NAM_FMA(w2_2, x1_2, a1_2);
                    a2_2 = NAM_FMA(w2_2, x2_2, a2_2);
                    a3_2 = NAM_FMA(w2_2, x3_2, a3_2);
                }
                float xi0_0 = xin[0];
                float xi0_1 = xin[1];
                float xi0_2 = xin[2];
                float xi1_0 = xin[3];
                float xi1_1 = xin[4];
                float xi1_2 = xin[5];
                float xi2_0 = xin[6];
                float xi2_1 = xin[7];
#if NAM_PIN_FP
                __asm__ volatile("" : "+w"(xi0_0), "+w"(xi0_1), "+w"(xi0_2), "+w"(xi1_0), "+w"(xi1_1), "+w"(xi1_2), "+w"(xi2_0), "+w"(xi2_1));
#endif
                a0_0 += xi0_0;
                a0_1 += xi0_1;
                a0_2 += xi0_2;
                a1_0 += xi1_0;
                a1_1 += xi1_1;
                a1_2 += xi1_2;
                a2_0 += xi2_0;
                a2_1 += xi2_1;
                float xi2_2 = xin[8];
                float xi3_0 = xin[9];
                float xi3_1 = xin[10];
                float xi3_2 = xin[11];
#if NAM_PIN_FP
                __asm__ volatile("" : "+w"(xi2_2), "+w"(xi3_0), "+w"(xi3_1), "+w"(xi3_2));
#endif
                a2_2 += xi2_2;
                a3_0 += xi3_0;
                a3_1 += xi3_1;
                a3_2 += xi3_2;
                if (p0 == p1) {
                    o[0] = a0_0;
                    o[1] = a0_1;
                    o[2] = a0_2;
                    o[3] = a1_0;
                    o[4] = a1_1;
                    o[5] = a1_2;
                    o[6] = a2_0;
                    o[7] = a2_1;
                    o[8] = a2_2;
                    o[9] = a3_0;
                    o[10] = a3_1;
                    o[11] = a3_2;
                    if (p0) {
                        om[0] = a0_0;
                        om[1] = a0_1;
                        om[2] = a0_2;
                        om[3] = a1_0;
                        om[4] = a1_1;
                        om[5] = a1_2;
                        om[6] = a2_0;
                        om[7] = a2_1;
                        om[8] = a2_2;
                        om[9] = a3_0;
                        om[10] = a3_1;
                        om[11] = a3_2;
                    }
                } else {
                    r[0] = a0_0;
                    r[1] = a0_1;
                    r[2] = a0_2;
                    r[3] = a1_0;
                    r[4] = a1_1;
                    r[5] = a1_2;
                    r[6] = a2_0;
                    r[7] = a2_1;
                    r[8] = a2_2;
                    r[9] = a3_0;
                    r[10] = a3_1;
                    r[11] = a3_2;
                }
            }
            if (p0 != p1) {
                for (int t = 0; t < 4; t++) {
                    int l = l0 + t;
                    int p = l < NAM_A2LITE_MAX_BUFFER_SIZE ? out_cols : (l >= out_cols ? -out_cols : 0);
                    for (int i = 0; i < 3; i++) {
                        o[t * 3 + i] = r[t * 3 + i];
                        if (p) o[(t + p) * 3 + i] = r[t * 3 + i];
                    }
                }
            }
        }
    }
    for (; f < nf; f++) {
        float act[3];
        const float cv0_0 = cond[(f + 0) * 1 + 0];
        float* restrict h = head + f * 3;
        {
            float a0_0 = cb[0];
            float a0_1 = cb[1];
            float a0_2 = cb[2];
            const float* restrict wk = w;
            for (int k = 0; k < 15; k++) {
                const float* restrict xk = tap[k] + f * 3;
                {
                    float x0_0 = xk[0];
                    float x0_1 = xk[1];
                    float w0_0 = wk[0];
                    float w0_1 = wk[1];
                    float w0_2 = wk[2];
                    float w1_0 = wk[3];
                    float w1_1 = wk[4];
                    float w1_2 = wk[5];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_0), "+w"(x0_1), "+w"(w0_0), "+w"(w0_1), "+w"(w0_2), "+w"(w1_0), "+w"(w1_1), "+w"(w1_2));
#endif
                    a0_0 = NAM_FMA(w0_0, x0_0, a0_0);
                    a0_1 = NAM_FMA(w0_1, x0_0, a0_1);
                    a0_2 = NAM_FMA(w0_2, x0_0, a0_2);
                    a0_0 = NAM_FMA(w1_0, x0_1, a0_0);
                    a0_1 = NAM_FMA(w1_1, x0_1, a0_1);
                    a0_2 = NAM_FMA(w1_2, x0_1, a0_2);
                }
                {
                    float x0_2 = xk[2];
                    float w2_0 = wk[6];
                    float w2_1 = wk[7];
                    float w2_2 = wk[8];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_2), "+w"(w2_0), "+w"(w2_1), "+w"(w2_2));
#endif
                    a0_0 = NAM_FMA(w2_0, x0_2, a0_0);
                    a0_1 = NAM_FMA(w2_1, x0_2, a0_1);
                    a0_2 = NAM_FMA(w2_2, x0_2, a0_2);
                }
                wk += 9;
            }
            float m0_0 = mx[0];
            float m0_1 = mx[1];
            float m0_2 = mx[2];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(m0_0), "+w"(m0_1), "+w"(m0_2));
#endif
            a0_0 = NAM_FMA(m0_0, cv0_0, a0_0);
            a0_1 = NAM_FMA(m0_1, cv0_0, a0_1);
            a0_2 = NAM_FMA(m0_2, cv0_0, a0_2);
            const float s_a0_0 = a0_0 * 0.01f;
            const float s_a0_1 = a0_1 * 0.01f;
            const float s_a0_2 = a0_2 * 0.01f;
            a0_0 = fmaxf(a0_0, s_a0_0);
            a0_1 = fmaxf(a0_1, s_a0_1);
            a0_2 = fmaxf(a0_2, s_a0_2);
            act[0] = a0_0;
            act[1] = a0_1;
            act[2] = a0_2;
            float h0_0 = h[0];
            float h0_1 = h[1];
            float h0_2 = h[2];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(h0_0), "+w"(h0_1), "+w"(h0_2));
#endif
            h0_0 += a0_0;
            h0_1 += a0_1;
            h0_2 += a0_2;
            h[0] = h0_0;
            h[1] = h0_1;
            h[2] = h0_2;
        }
        if (out) {
            const float* restrict xin = tap[14] + f * 3;
            float* restrict o = out + (out_lin + f) * 3;
            int l0 = out_lin + f, p0 = 0, p1 = 0;
            if (out_cols) {
                p0 = l0 < NAM_A2LITE_MAX_BUFFER_SIZE ? out_cols : (l0 >= out_cols ? -out_cols : 0);
                int l1 = l0 + 0;
                p1 = l1 < NAM_A2LITE_MAX_BUFFER_SIZE ? out_cols : (l1 >= out_cols ? -out_cols : 0);
            }
            float r[3];
            float* restrict om = o + p0 * 3;
            {
                float a0_0 = lb[0];
                float a0_1 = lb[1];
                float a0_2 = lb[2];
                {
                    float x0_0 = act[0];
                    float x0_1 = act[1];
                    float w0_0 = lw[0];
                    float w0_1 = lw[1];
                    float w0_2 = lw[2];
                    float w1_0 = lw[3];
                    float w1_1 = lw[4];
                    float w1_2 = lw[5];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_0), "+w"(x0_1), "+w"(w0_0), "+w"(w0_1), "+w"(w0_2), "+w"(w1_0), "+w"(w1_1), "+w"(w1_2));
#endif
                    a0_0 = NAM_FMA(w0_0, x0_0, a0_0);
                    a0_1 = NAM_FMA(w0_1, x0_0, a0_1);
                    a0_2 = NAM_FMA(w0_2, x0_0, a0_2);
                    a0_0 = NAM_FMA(w1_0, x0_1, a0_0);
                    a0_1 = NAM_FMA(w1_1, x0_1, a0_1);
                    a0_2 = NAM_FMA(w1_2, x0_1, a0_2);
                }
                {
                    float x0_2 = act[2];
                    float w2_0 = lw[6];
                    float w2_1 = lw[7];
                    float w2_2 = lw[8];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_2), "+w"(w2_0), "+w"(w2_1), "+w"(w2_2));
#endif
                    a0_0 = NAM_FMA(w2_0, x0_2, a0_0);
                    a0_1 = NAM_FMA(w2_1, x0_2, a0_1);
                    a0_2 = NAM_FMA(w2_2, x0_2, a0_2);
                }
                float xi0_0 = xin[0];
                float xi0_1 = xin[1];
                float xi0_2 = xin[2];
#if NAM_PIN_FP
                __asm__ volatile("" : "+w"(xi0_0), "+w"(xi0_1), "+w"(xi0_2));
#endif
                a0_0 += xi0_0;
                a0_1 += xi0_1;
                a0_2 += xi0_2;
                if (p0 == p1) {
                    o[0] = a0_0;
                    o[1] = a0_1;
                    o[2] = a0_2;
                    if (p0) {
                        om[0] = a0_0;
                        om[1] = a0_1;
                        om[2] = a0_2;
                    }
                } else {
                    r[0] = a0_0;
                    r[1] = a0_1;
                    r[2] = a0_2;
                }
            }
            if (p0 != p1) {
                for (int t = 0; t < 1; t++) {
                    int l = l0 + t;
                    int p = l < NAM_A2LITE_MAX_BUFFER_SIZE ? out_cols : (l >= out_cols ? -out_cols : 0);
                    for (int i = 0; i < 3; i++) {
                        o[t * 3 + i] = r[t * 3 + i];
                        if (p) o[(t + p) * 3 + i] = r[t * 3 + i];
                    }
                }
            }
        }
    }
}
#endif

static NAM_NOINLINE void nam_la0_layer_k15(nam_a2lite_layer_t* restrict d, const nam_blk_t* restrict blk)
{
#if NAM_M7_ASM
    const float* restrict w = d->w;
    const float* restrict rb = d->rb;
    const int wp = d->wp, cols = d->cols, dil = d->dil;
    const float* tap[15];
    for (int k = 0; k < 15; k++) {
        int c = wp - (14 - k) * dil;
        if (c < 0) c += cols;
        tap[k] = rb + c * 3;
    }
    const float* restrict cb = w + 135;
    const float* restrict mx = w + 138;
    const float* restrict lw = w + 141;
    const float* restrict lb = w + 150;
    int f = 0;
#if NAM_M7_ASM
    /* Cortex-M7 asm tile: T=4; conv O=3 J=2; residual O=3 J=2 */
    {
        nam_tile_args_t ta;
        float act[12], r[12];
        int _rt, _rx, _rw, _rk, _rtmp;
        ta.tap = tap; ta.w = w; ta.cb = cb; ta.mx = mx; ta.act = act;
        ta.lw = lw; ta.lb = lb; ta.slope = 0.01f;
        for (; f + 4 <= blk->nf; f += 4) {
            ta.foff = f * 12;
            ta.cond = blk->cond + f * 1;
            ta.head = blk->head + f * 3;
            __asm__ volatile(
                "ldr %[rt], [%[a], #0]\n\t"
                "ldr %[rw], [%[a], #8]\n\t"
                "ldr %[rk], [%[a], #12]\n\t"
                "vldr d0, [%[rk], #0]\n\t"
                "vldr s2, [%[rk], #8]\n\t"
                "vldr s3, [%[rk], #0]\n\t"
                "vldr d2, [%[rk], #4]\n\t"
                "vldr d3, [%[rk], #0]\n\t"
                "vldr s8, [%[rk], #8]\n\t"
                "vldr s9, [%[rk], #0]\n\t"
                "vldr d5, [%[rk], #4]\n\t"
                "mov %[rk], #15\n\t"
                "1:\n\t"
                "ldr %[rx], [%[rt]], #4\n\t"
                "ldr %[rtmp], [%[a], #4]\n\t"
                "add %[rx], %[rx], %[rtmp]\n\t"
                "pld [%[rx], #48]\n\t"
                "vldr d6, [%[rx], #0]\n\t"
                "vldr d7, [%[rx], #12]\n\t"
                "vldr d8, [%[rx], #24]\n\t"
                "vldr d9, [%[rx], #36]\n\t"
                "vldr d10, [%[rw], #0]\n\t"
                "vldr d11, [%[rw], #8]\n\t"
                "vldr d12, [%[rw], #16]\n\t"
                "vfma.f32 s0, s20, s12\n\t"
                "vfma.f32 s3, s20, s14\n\t"
                "vfma.f32 s6, s20, s16\n\t"
                "vfma.f32 s9, s20, s18\n\t"
                "vfma.f32 s1, s21, s12\n\t"
                "vfma.f32 s4, s21, s14\n\t"
                "vfma.f32 s7, s21, s16\n\t"
                "vfma.f32 s10, s21, s18\n\t"
                "vfma.f32 s2, s22, s12\n\t"
                "vfma.f32 s5, s22, s14\n\t"
                "vfma.f32 s8, s22, s16\n\t"
                "vfma.f32 s11, s22, s18\n\t"
                "vfma.f32 s0, s23, s13\n\t"
                "vfma.f32 s3, s23, s15\n\t"
                "vfma.f32 s6, s23, s17\n\t"
                "vfma.f32 s9, s23, s19\n\t"
                "vfma.f32 s1, s24, s13\n\t"
                "vfma.f32 s4, s24, s15\n\t"
                "vfma.f32 s7, s24, s17\n\t"
                "vfma.f32 s10, s24, s19\n\t"
                "vfma.f32 s2, s25, s13\n\t"
                "vfma.f32 s5, s25, s15\n\t"
                "vfma.f32 s8, s25, s17\n\t"
                "vfma.f32 s11, s25, s19\n\t"
                "vldr s12, [%[rx], #8]\n\t"
                "vldr s14, [%[rx], #20]\n\t"
                "vldr s16, [%[rx], #32]\n\t"
                "vldr s18, [%[rx], #44]\n\t"
                "vldr d10, [%[rw], #24]\n\t"
                "vldr s22, [%[rw], #32]\n\t"
                "vfma.f32 s0, s20, s12\n\t"
                "vfma.f32 s3, s20, s14\n\t"
                "vfma.f32 s6, s20, s16\n\t"
                "vfma.f32 s9, s20, s18\n\t"
                "vfma.f32 s1, s21, s12\n\t"
                "vfma.f32 s4, s21, s14\n\t"
                "vfma.f32 s7, s21, s16\n\t"
                "vfma.f32 s10, s21, s18\n\t"
                "vfma.f32 s2, s22, s12\n\t"
                "vfma.f32 s5, s22, s14\n\t"
                "vfma.f32 s8, s22, s16\n\t"
                "vfma.f32 s11, s22, s18\n\t"
                "add %[rw], %[rw], #36\n\t"
                "subs %[rk], %[rk], #1\n\t"
                "bne 1b\n\t"
                "ldr %[rx], [%[a], #16]\n\t"
                "ldr %[rw], [%[a], #20]\n\t"
                "vldr s15, [%[rx], #0]\n\t"
                "vldr d8, [%[rx], #4]\n\t"
                "vldr s18, [%[rx], #12]\n\t"
                "vldr d6, [%[rw], #0]\n\t"
                "vldr s14, [%[rw], #8]\n\t"
                "vfma.f32 s0, s12, s15\n\t"
                "vfma.f32 s3, s12, s16\n\t"
                "vfma.f32 s6, s12, s17\n\t"
                "vfma.f32 s9, s12, s18\n\t"
                "vfma.f32 s1, s13, s15\n\t"
                "vfma.f32 s4, s13, s16\n\t"
                "vfma.f32 s7, s13, s17\n\t"
                "vfma.f32 s10, s13, s18\n\t"
                "vfma.f32 s2, s14, s15\n\t"
                "vfma.f32 s5, s14, s16\n\t"
                "vfma.f32 s8, s14, s17\n\t"
                "vfma.f32 s11, s14, s18\n\t"
                "vldr s12, [%[a], #52]\n\t"
                "vmul.f32 s13, s0, s12\n\t"
                "vmul.f32 s14, s1, s12\n\t"
                "vmul.f32 s15, s2, s12\n\t"
                "vmul.f32 s16, s3, s12\n\t"
                "vmul.f32 s17, s4, s12\n\t"
                "vmul.f32 s18, s5, s12\n\t"
                "vmul.f32 s19, s6, s12\n\t"
                "vmul.f32 s20, s7, s12\n\t"
                "vmul.f32 s21, s8, s12\n\t"
                "vmul.f32 s22, s9, s12\n\t"
                "vmul.f32 s23, s10, s12\n\t"
                "vmul.f32 s24, s11, s12\n\t"
                "vmaxnm.f32 s0, s0, s13\n\t"
                "vmaxnm.f32 s1, s1, s14\n\t"
                "vmaxnm.f32 s2, s2, s15\n\t"
                "vmaxnm.f32 s3, s3, s16\n\t"
                "vmaxnm.f32 s4, s4, s17\n\t"
                "vmaxnm.f32 s5, s5, s18\n\t"
                "vmaxnm.f32 s6, s6, s19\n\t"
                "vmaxnm.f32 s7, s7, s20\n\t"
                "vmaxnm.f32 s8, s8, s21\n\t"
                "vmaxnm.f32 s9, s9, s22\n\t"
                "vmaxnm.f32 s10, s10, s23\n\t"
                "vmaxnm.f32 s11, s11, s24\n\t"
                "ldr %[rx], [%[a], #24]\n\t"
                "vstr d0, [%[rx], #0]\n\t"
                "vstr d1, [%[rx], #8]\n\t"
                "vstr d2, [%[rx], #16]\n\t"
                "vstr d3, [%[rx], #24]\n\t"
                "vstr d4, [%[rx], #32]\n\t"
                "vstr d5, [%[rx], #40]\n\t"
                "ldr %[rw], [%[a], #28]\n\t"
                "vldr d6, [%[rw], #0]\n\t"
                "vldr d7, [%[rw], #8]\n\t"
                "vldr d8, [%[rw], #16]\n\t"
                "vldr d9, [%[rw], #24]\n\t"
                "vldr d10, [%[rw], #32]\n\t"
                "vldr d11, [%[rw], #40]\n\t"
                "vadd.f32 s12, s12, s0\n\t"
                "vadd.f32 s13, s13, s1\n\t"
                "vadd.f32 s14, s14, s2\n\t"
                "vadd.f32 s15, s15, s3\n\t"
                "vadd.f32 s16, s16, s4\n\t"
                "vadd.f32 s17, s17, s5\n\t"
                "vadd.f32 s18, s18, s6\n\t"
                "vadd.f32 s19, s19, s7\n\t"
                "vadd.f32 s20, s20, s8\n\t"
                "vadd.f32 s21, s21, s9\n\t"
                "vadd.f32 s22, s22, s10\n\t"
                "vadd.f32 s23, s23, s11\n\t"
                "vstr d6, [%[rw], #0]\n\t"
                "vstr d7, [%[rw], #8]\n\t"
                "vstr d8, [%[rw], #16]\n\t"
                "vstr d9, [%[rw], #24]\n\t"
                "vstr d10, [%[rw], #32]\n\t"
                "vstr d11, [%[rw], #40]\n\t"
                : [rt] "=&r"(_rt), [rx] "=&r"(_rx), [rw] "=&r"(_rw), [rk] "=&r"(_rk), [rtmp] "=&r"(_rtmp)
                : [a] "r"(&ta)
                : "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11", "s12", "s13", "s14", "s15", "s16", "s17", "s18", "s19", "s20", "s21", "s22", "s23", "s24", "s25", "s26", "s27", "s28", "s29", "s30", "s31", "cc", "memory");
            if (d->out) {
                int l0 = d[1].wp + f, p0 = 0, p1 = 0;
                if (d->out_cols) {
                    p0 = l0 < NAM_A2LITE_MAX_BUFFER_SIZE ? d->out_cols : (l0 >= d->out_cols ? -d->out_cols : 0);
                    int l1 = l0 + 3;
                    p1 = l1 < NAM_A2LITE_MAX_BUFFER_SIZE ? d->out_cols : (l1 >= d->out_cols ? -d->out_cols : 0);
                }
                ta.xin = tap[14] + f * 3;
                if (p0 == p1) {
                    ta.o = d->out + l0 * 3;
                    ta.om = ta.o + p0 * 3;
                } else {
                    ta.o = ta.om = r;
                }
                __asm__ volatile(
                    "ldr %[rx], [%[a], #24]\n\t"
                    "ldr %[rw], [%[a], #32]\n\t"
                    "ldr %[rt], [%[a], #36]\n\t"
                    "ldr %[rk], [%[a], #40]\n\t"
                    "vldr d0, [%[rt], #0]\n\t"
                    "vldr s2, [%[rt], #8]\n\t"
                    "vldr s3, [%[rt], #0]\n\t"
                    "vldr d2, [%[rt], #4]\n\t"
                    "vldr d3, [%[rt], #0]\n\t"
                    "vldr s8, [%[rt], #8]\n\t"
                    "vldr s9, [%[rt], #0]\n\t"
                    "vldr d5, [%[rt], #4]\n\t"
                    "vldr d6, [%[rx], #0]\n\t"
                    "vldr d7, [%[rx], #12]\n\t"
                    "vldr d8, [%[rx], #24]\n\t"
                    "vldr d9, [%[rx], #36]\n\t"
                    "vldr d10, [%[rw], #0]\n\t"
                    "vldr d11, [%[rw], #8]\n\t"
                    "vldr d12, [%[rw], #16]\n\t"
                    "vfma.f32 s0, s20, s12\n\t"
                    "vfma.f32 s3, s20, s14\n\t"
                    "vfma.f32 s6, s20, s16\n\t"
                    "vfma.f32 s9, s20, s18\n\t"
                    "vfma.f32 s1, s21, s12\n\t"
                    "vfma.f32 s4, s21, s14\n\t"
                    "vfma.f32 s7, s21, s16\n\t"
                    "vfma.f32 s10, s21, s18\n\t"
                    "vfma.f32 s2, s22, s12\n\t"
                    "vfma.f32 s5, s22, s14\n\t"
                    "vfma.f32 s8, s22, s16\n\t"
                    "vfma.f32 s11, s22, s18\n\t"
                    "vfma.f32 s0, s23, s13\n\t"
                    "vfma.f32 s3, s23, s15\n\t"
                    "vfma.f32 s6, s23, s17\n\t"
                    "vfma.f32 s9, s23, s19\n\t"
                    "vfma.f32 s1, s24, s13\n\t"
                    "vfma.f32 s4, s24, s15\n\t"
                    "vfma.f32 s7, s24, s17\n\t"
                    "vfma.f32 s10, s24, s19\n\t"
                    "vfma.f32 s2, s25, s13\n\t"
                    "vfma.f32 s5, s25, s15\n\t"
                    "vfma.f32 s8, s25, s17\n\t"
                    "vfma.f32 s11, s25, s19\n\t"
                    "vldr s12, [%[rx], #8]\n\t"
                    "vldr s14, [%[rx], #20]\n\t"
                    "vldr s16, [%[rx], #32]\n\t"
                    "vldr s18, [%[rx], #44]\n\t"
                    "vldr d10, [%[rw], #24]\n\t"
                    "vldr s22, [%[rw], #32]\n\t"
                    "vfma.f32 s0, s20, s12\n\t"
                    "vfma.f32 s3, s20, s14\n\t"
                    "vfma.f32 s6, s20, s16\n\t"
                    "vfma.f32 s9, s20, s18\n\t"
                    "vfma.f32 s1, s21, s12\n\t"
                    "vfma.f32 s4, s21, s14\n\t"
                    "vfma.f32 s7, s21, s16\n\t"
                    "vfma.f32 s10, s21, s18\n\t"
                    "vfma.f32 s2, s22, s12\n\t"
                    "vfma.f32 s5, s22, s14\n\t"
                    "vfma.f32 s8, s22, s16\n\t"
                    "vfma.f32 s11, s22, s18\n\t"
                    "vldr d6, [%[rk], #0]\n\t"
                    "vldr d7, [%[rk], #8]\n\t"
                    "vldr d8, [%[rk], #16]\n\t"
                    "vldr d9, [%[rk], #24]\n\t"
                    "vldr d10, [%[rk], #32]\n\t"
                    "vldr d11, [%[rk], #40]\n\t"
                    "vadd.f32 s0, s0, s12\n\t"
                    "vadd.f32 s1, s1, s13\n\t"
                    "vadd.f32 s2, s2, s14\n\t"
                    "vadd.f32 s3, s3, s15\n\t"
                    "vadd.f32 s4, s4, s16\n\t"
                    "vadd.f32 s5, s5, s17\n\t"
                    "vadd.f32 s6, s6, s18\n\t"
                    "vadd.f32 s7, s7, s19\n\t"
                    "vadd.f32 s8, s8, s20\n\t"
                    "vadd.f32 s9, s9, s21\n\t"
                    "vadd.f32 s10, s10, s22\n\t"
                    "vadd.f32 s11, s11, s23\n\t"
                    "ldr %[rtmp], [%[a], #44]\n\t"
                    "vstr d0, [%[rtmp], #0]\n\t"
                    "vstr d1, [%[rtmp], #8]\n\t"
                    "vstr d2, [%[rtmp], #16]\n\t"
                    "vstr d3, [%[rtmp], #24]\n\t"
                    "vstr d4, [%[rtmp], #32]\n\t"
                    "vstr d5, [%[rtmp], #40]\n\t"
                    "ldr %[rt], [%[a], #48]\n\t"
                    "cmp %[rt], %[rtmp]\n\t"
                    "beq 2f\n\t"
                    "vstr d0, [%[rt], #0]\n\t"
                    "vstr d1, [%[rt], #8]\n\t"
                    "vstr d2, [%[rt], #16]\n\t"
                    "vstr d3, [%[rt], #24]\n\t"
                    "vstr d4, [%[rt], #32]\n\t"
                    "vstr d5, [%[rt], #40]\n\t"
                    "2:\n\t"
                    "ldr %[rt], [%[a], #36]\n\t"
                    : [rt] "=&r"(_rt), [rx] "=&r"(_rx), [rw] "=&r"(_rw), [rk] "=&r"(_rk), [rtmp] "=&r"(_rtmp)
                    : [a] "r"(&ta)
                    : "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11", "s12", "s13", "s14", "s15", "s16", "s17", "s18", "s19", "s20", "s21", "s22", "s23", "s24", "s25", "s26", "s27", "s28", "s29", "s30", "s31", "cc", "memory");
                if (p0 != p1) {
                    for (int t = 0; t < 4; t++) {
                        int l = l0 + t;
                        int p = l < NAM_A2LITE_MAX_BUFFER_SIZE ? d->out_cols : (l >= d->out_cols ? -d->out_cols : 0);
                        for (int i = 0; i < 3; i++) {
                            d->out[l * 3 + i] = r[t * 3 + i];
                            if (p) d->out[(l + p) * 3 + i] = r[t * 3 + i];
                        }
                    }
                }
            }
        }
        (void)_rt; (void)_rx; (void)_rw; (void)_rk; (void)_rtmp;
    }
#endif
    for (; f + 4 <= blk->nf; f += 4) {
        float act[12];
        const float cv0_0 = blk->cond[(f + 0) * 1 + 0];
        const float cv1_0 = blk->cond[(f + 1) * 1 + 0];
        const float cv2_0 = blk->cond[(f + 2) * 1 + 0];
        const float cv3_0 = blk->cond[(f + 3) * 1 + 0];
        float* restrict h = blk->head + f * 3;
        {
            float a0_0 = cb[0];
            float a0_1 = cb[1];
            float a0_2 = cb[2];
            float a1_0 = cb[0];
            float a1_1 = cb[1];
            float a1_2 = cb[2];
            float a2_0 = cb[0];
            float a2_1 = cb[1];
            float a2_2 = cb[2];
            float a3_0 = cb[0];
            float a3_1 = cb[1];
            float a3_2 = cb[2];
            const float* restrict wk = w;
            for (int k = 0; k < 15; k++) {
                const float* restrict xk = tap[k] + f * 3;
                {
                    float x0_0 = xk[0];
                    float x0_1 = xk[1];
                    float x1_0 = xk[3];
                    float x1_1 = xk[4];
                    float x2_0 = xk[6];
                    float x2_1 = xk[7];
                    float x3_0 = xk[9];
                    float x3_1 = xk[10];
                    float w0_0 = wk[0];
                    float w0_1 = wk[1];
                    float w0_2 = wk[2];
                    float w1_0 = wk[3];
                    float w1_1 = wk[4];
                    float w1_2 = wk[5];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_0), "+w"(x0_1), "+w"(x1_0), "+w"(x1_1), "+w"(x2_0), "+w"(x2_1), "+w"(x3_0), "+w"(x3_1), "+w"(w0_0), "+w"(w0_1), "+w"(w0_2), "+w"(w1_0), "+w"(w1_1), "+w"(w1_2));
#endif
                    a0_0 = NAM_FMA(w0_0, x0_0, a0_0);
                    a1_0 = NAM_FMA(w0_0, x1_0, a1_0);
                    a2_0 = NAM_FMA(w0_0, x2_0, a2_0);
                    a3_0 = NAM_FMA(w0_0, x3_0, a3_0);
                    a0_1 = NAM_FMA(w0_1, x0_0, a0_1);
                    a1_1 = NAM_FMA(w0_1, x1_0, a1_1);
                    a2_1 = NAM_FMA(w0_1, x2_0, a2_1);
                    a3_1 = NAM_FMA(w0_1, x3_0, a3_1);
                    a0_2 = NAM_FMA(w0_2, x0_0, a0_2);
                    a1_2 = NAM_FMA(w0_2, x1_0, a1_2);
                    a2_2 = NAM_FMA(w0_2, x2_0, a2_2);
                    a3_2 = NAM_FMA(w0_2, x3_0, a3_2);
                    a0_0 = NAM_FMA(w1_0, x0_1, a0_0);
                    a1_0 = NAM_FMA(w1_0, x1_1, a1_0);
                    a2_0 = NAM_FMA(w1_0, x2_1, a2_0);
                    a3_0 = NAM_FMA(w1_0, x3_1, a3_0);
                    a0_1 = NAM_FMA(w1_1, x0_1, a0_1);
                    a1_1 = NAM_FMA(w1_1, x1_1, a1_1);
                    a2_1 = NAM_FMA(w1_1, x2_1, a2_1);
                    a3_1 = NAM_FMA(w1_1, x3_1, a3_1);
                    a0_2 = NAM_FMA(w1_2, x0_1, a0_2);
                    a1_2 = NAM_FMA(w1_2, x1_1, a1_2);
                    a2_2 = NAM_FMA(w1_2, x2_1, a2_2);
                    a3_2 = NAM_FMA(w1_2, x3_1, a3_2);
                }
                {
                    float x0_2 = xk[2];
                    float x1_2 = xk[5];
                    float x2_2 = xk[8];
                    float x3_2 = xk[11];
                    float w2_0 = wk[6];
                    float w2_1 = wk[7];
                    float w2_2 = wk[8];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_2), "+w"(x1_2), "+w"(x2_2), "+w"(x3_2), "+w"(w2_0), "+w"(w2_1), "+w"(w2_2));
#endif
                    a0_0 = NAM_FMA(w2_0, x0_2, a0_0);
                    a1_0 = NAM_FMA(w2_0, x1_2, a1_0);
                    a2_0 = NAM_FMA(w2_0, x2_2, a2_0);
                    a3_0 = NAM_FMA(w2_0, x3_2, a3_0);
                    a0_1 = NAM_FMA(w2_1, x0_2, a0_1);
                    a1_1 = NAM_FMA(w2_1, x1_2, a1_1);
                    a2_1 = NAM_FMA(w2_1, x2_2, a2_1);
                    a3_1 = NAM_FMA(w2_1, x3_2, a3_1);
                    a0_2 = NAM_FMA(w2_2, x0_2, a0_2);
                    a1_2 = NAM_FMA(w2_2, x1_2, a1_2);
                    a2_2 = NAM_FMA(w2_2, x2_2, a2_2);
                    a3_2 = NAM_FMA(w2_2, x3_2, a3_2);
                }
                wk += 9;
            }
            float m0_0 = mx[0];
            float m0_1 = mx[1];
            float m0_2 = mx[2];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(m0_0), "+w"(m0_1), "+w"(m0_2));
#endif
            a0_0 = NAM_FMA(m0_0, cv0_0, a0_0);
            a1_0 = NAM_FMA(m0_0, cv1_0, a1_0);
            a2_0 = NAM_FMA(m0_0, cv2_0, a2_0);
            a3_0 = NAM_FMA(m0_0, cv3_0, a3_0);
            a0_1 = NAM_FMA(m0_1, cv0_0, a0_1);
            a1_1 = NAM_FMA(m0_1, cv1_0, a1_1);
            a2_1 = NAM_FMA(m0_1, cv2_0, a2_1);
            a3_1 = NAM_FMA(m0_1, cv3_0, a3_1);
            a0_2 = NAM_FMA(m0_2, cv0_0, a0_2);
            a1_2 = NAM_FMA(m0_2, cv1_0, a1_2);
            a2_2 = NAM_FMA(m0_2, cv2_0, a2_2);
            a3_2 = NAM_FMA(m0_2, cv3_0, a3_2);
            const float s_a0_0 = a0_0 * 0.01f;
            const float s_a0_1 = a0_1 * 0.01f;
            const float s_a0_2 = a0_2 * 0.01f;
            const float s_a1_0 = a1_0 * 0.01f;
            const float s_a1_1 = a1_1 * 0.01f;
            const float s_a1_2 = a1_2 * 0.01f;
            const float s_a2_0 = a2_0 * 0.01f;
            const float s_a2_1 = a2_1 * 0.01f;
            a0_0 = fmaxf(a0_0, s_a0_0);
            a0_1 = fmaxf(a0_1, s_a0_1);
            a0_2 = fmaxf(a0_2, s_a0_2);
            a1_0 = fmaxf(a1_0, s_a1_0);
            a1_1 = fmaxf(a1_1, s_a1_1);
            a1_2 = fmaxf(a1_2, s_a1_2);
            a2_0 = fmaxf(a2_0, s_a2_0);
            a2_1 = fmaxf(a2_1, s_a2_1);
            act[0] = a0_0;
            act[1] = a0_1;
            act[2] = a0_2;
            act[3] = a1_0;
            act[4] = a1_1;
            act[5] = a1_2;
            act[6] = a2_0;
            act[7] = a2_1;
            float h0_0 = h[0];
            float h0_1 = h[1];
            float h0_2 = h[2];
            float h1_0 = h[3];
            float h1_1 = h[4];
            float h1_2 = h[5];
            float h2_0 = h[6];
            float h2_1 = h[7];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(h0_0), "+w"(h0_1), "+w"(h0_2), "+w"(h1_0), "+w"(h1_1), "+w"(h1_2), "+w"(h2_0), "+w"(h2_1));
#endif
            h0_0 += a0_0;
            h0_1 += a0_1;
            h0_2 += a0_2;
            h1_0 += a1_0;
            h1_1 += a1_1;
            h1_2 += a1_2;
            h2_0 += a2_0;
            h2_1 += a2_1;
            h[0] = h0_0;
            h[1] = h0_1;
            h[2] = h0_2;
            h[3] = h1_0;
            h[4] = h1_1;
            h[5] = h1_2;
            h[6] = h2_0;
            h[7] = h2_1;
            const float s_a2_2 = a2_2 * 0.01f;
            const float s_a3_0 = a3_0 * 0.01f;
            const float s_a3_1 = a3_1 * 0.01f;
            const float s_a3_2 = a3_2 * 0.01f;
            a2_2 = fmaxf(a2_2, s_a2_2);
            a3_0 = fmaxf(a3_0, s_a3_0);
            a3_1 = fmaxf(a3_1, s_a3_1);
            a3_2 = fmaxf(a3_2, s_a3_2);
            act[8] = a2_2;
            act[9] = a3_0;
            act[10] = a3_1;
            act[11] = a3_2;
            float h2_2 = h[8];
            float h3_0 = h[9];
            float h3_1 = h[10];
            float h3_2 = h[11];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(h2_2), "+w"(h3_0), "+w"(h3_1), "+w"(h3_2));
#endif
            h2_2 += a2_2;
            h3_0 += a3_0;
            h3_1 += a3_1;
            h3_2 += a3_2;
            h[8] = h2_2;
            h[9] = h3_0;
            h[10] = h3_1;
            h[11] = h3_2;
        }
        if (d->out) {
            const float* restrict xin = tap[14] + f * 3;
            float* restrict o = d->out + (d[1].wp + f) * 3;
            int l0 = d[1].wp + f, p0 = 0, p1 = 0;
            if (d->out_cols) {
                p0 = l0 < NAM_A2LITE_MAX_BUFFER_SIZE ? d->out_cols : (l0 >= d->out_cols ? -d->out_cols : 0);
                int l1 = l0 + 3;
                p1 = l1 < NAM_A2LITE_MAX_BUFFER_SIZE ? d->out_cols : (l1 >= d->out_cols ? -d->out_cols : 0);
            }
            float r[12];
            float* restrict om = o + p0 * 3;
            {
                float a0_0 = lb[0];
                float a0_1 = lb[1];
                float a0_2 = lb[2];
                float a1_0 = lb[0];
                float a1_1 = lb[1];
                float a1_2 = lb[2];
                float a2_0 = lb[0];
                float a2_1 = lb[1];
                float a2_2 = lb[2];
                float a3_0 = lb[0];
                float a3_1 = lb[1];
                float a3_2 = lb[2];
                {
                    float x0_0 = act[0];
                    float x0_1 = act[1];
                    float x1_0 = act[3];
                    float x1_1 = act[4];
                    float x2_0 = act[6];
                    float x2_1 = act[7];
                    float x3_0 = act[9];
                    float x3_1 = act[10];
                    float w0_0 = lw[0];
                    float w0_1 = lw[1];
                    float w0_2 = lw[2];
                    float w1_0 = lw[3];
                    float w1_1 = lw[4];
                    float w1_2 = lw[5];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_0), "+w"(x0_1), "+w"(x1_0), "+w"(x1_1), "+w"(x2_0), "+w"(x2_1), "+w"(x3_0), "+w"(x3_1), "+w"(w0_0), "+w"(w0_1), "+w"(w0_2), "+w"(w1_0), "+w"(w1_1), "+w"(w1_2));
#endif
                    a0_0 = NAM_FMA(w0_0, x0_0, a0_0);
                    a1_0 = NAM_FMA(w0_0, x1_0, a1_0);
                    a2_0 = NAM_FMA(w0_0, x2_0, a2_0);
                    a3_0 = NAM_FMA(w0_0, x3_0, a3_0);
                    a0_1 = NAM_FMA(w0_1, x0_0, a0_1);
                    a1_1 = NAM_FMA(w0_1, x1_0, a1_1);
                    a2_1 = NAM_FMA(w0_1, x2_0, a2_1);
                    a3_1 = NAM_FMA(w0_1, x3_0, a3_1);
                    a0_2 = NAM_FMA(w0_2, x0_0, a0_2);
                    a1_2 = NAM_FMA(w0_2, x1_0, a1_2);
                    a2_2 = NAM_FMA(w0_2, x2_0, a2_2);
                    a3_2 = NAM_FMA(w0_2, x3_0, a3_2);
                    a0_0 = NAM_FMA(w1_0, x0_1, a0_0);
                    a1_0 = NAM_FMA(w1_0, x1_1, a1_0);
                    a2_0 = NAM_FMA(w1_0, x2_1, a2_0);
                    a3_0 = NAM_FMA(w1_0, x3_1, a3_0);
                    a0_1 = NAM_FMA(w1_1, x0_1, a0_1);
                    a1_1 = NAM_FMA(w1_1, x1_1, a1_1);
                    a2_1 = NAM_FMA(w1_1, x2_1, a2_1);
                    a3_1 = NAM_FMA(w1_1, x3_1, a3_1);
                    a0_2 = NAM_FMA(w1_2, x0_1, a0_2);
                    a1_2 = NAM_FMA(w1_2, x1_1, a1_2);
                    a2_2 = NAM_FMA(w1_2, x2_1, a2_2);
                    a3_2 = NAM_FMA(w1_2, x3_1, a3_2);
                }
                {
                    float x0_2 = act[2];
                    float x1_2 = act[5];
                    float x2_2 = act[8];
                    float x3_2 = act[11];
                    float w2_0 = lw[6];
                    float w2_1 = lw[7];
                    float w2_2 = lw[8];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_2), "+w"(x1_2), "+w"(x2_2), "+w"(x3_2), "+w"(w2_0), "+w"(w2_1), "+w"(w2_2));
#endif
                    a0_0 = NAM_FMA(w2_0, x0_2, a0_0);
                    a1_0 = NAM_FMA(w2_0, x1_2, a1_0);
                    a2_0 = NAM_FMA(w2_0, x2_2, a2_0);
                    a3_0 = NAM_FMA(w2_0, x3_2, a3_0);
                    a0_1 = NAM_FMA(w2_1, x0_2, a0_1);
                    a1_1 = NAM_FMA(w2_1, x1_2, a1_1);
                    a2_1 = NAM_FMA(w2_1, x2_2, a2_1);
                    a3_1 = NAM_FMA(w2_1, x3_2, a3_1);
                    a0_2 = NAM_FMA(w2_2, x0_2, a0_2);
                    a1_2 = NAM_FMA(w2_2, x1_2, a1_2);
                    a2_2 = NAM_FMA(w2_2, x2_2, a2_2);
                    a3_2 = NAM_FMA(w2_2, x3_2, a3_2);
                }
                float xi0_0 = xin[0];
                float xi0_1 = xin[1];
                float xi0_2 = xin[2];
                float xi1_0 = xin[3];
                float xi1_1 = xin[4];
                float xi1_2 = xin[5];
                float xi2_0 = xin[6];
                float xi2_1 = xin[7];
#if NAM_PIN_FP
                __asm__ volatile("" : "+w"(xi0_0), "+w"(xi0_1), "+w"(xi0_2), "+w"(xi1_0), "+w"(xi1_1), "+w"(xi1_2), "+w"(xi2_0), "+w"(xi2_1));
#endif
                a0_0 += xi0_0;
                a0_1 += xi0_1;
                a0_2 += xi0_2;
                a1_0 += xi1_0;
                a1_1 += xi1_1;
                a1_2 += xi1_2;
                a2_0 += xi2_0;
                a2_1 += xi2_1;
                float xi2_2 = xin[8];
                float xi3_0 = xin[9];
                float xi3_1 = xin[10];
                float xi3_2 = xin[11];
#if NAM_PIN_FP
                __asm__ volatile("" : "+w"(xi2_2), "+w"(xi3_0), "+w"(xi3_1), "+w"(xi3_2));
#endif
                a2_2 += xi2_2;
                a3_0 += xi3_0;
                a3_1 += xi3_1;
                a3_2 += xi3_2;
                if (p0 == p1) {
                    o[0] = a0_0;
                    o[1] = a0_1;
                    o[2] = a0_2;
                    o[3] = a1_0;
                    o[4] = a1_1;
                    o[5] = a1_2;
                    o[6] = a2_0;
                    o[7] = a2_1;
                    o[8] = a2_2;
                    o[9] = a3_0;
                    o[10] = a3_1;
                    o[11] = a3_2;
                    if (p0) {
                        om[0] = a0_0;
                        om[1] = a0_1;
                        om[2] = a0_2;
                        om[3] = a1_0;
                        om[4] = a1_1;
                        om[5] = a1_2;
                        om[6] = a2_0;
                        om[7] = a2_1;
                        om[8] = a2_2;
                        om[9] = a3_0;
                        om[10] = a3_1;
                        om[11] = a3_2;
                    }
                } else {
                    r[0] = a0_0;
                    r[1] = a0_1;
                    r[2] = a0_2;
                    r[3] = a1_0;
                    r[4] = a1_1;
                    r[5] = a1_2;
                    r[6] = a2_0;
                    r[7] = a2_1;
                    r[8] = a2_2;
                    r[9] = a3_0;
                    r[10] = a3_1;
                    r[11] = a3_2;
                }
            }
            if (p0 != p1) {
                for (int t = 0; t < 4; t++) {
                    int l = l0 + t;
                    int p = l < NAM_A2LITE_MAX_BUFFER_SIZE ? d->out_cols : (l >= d->out_cols ? -d->out_cols : 0);
                    for (int i = 0; i < 3; i++) {
                        o[t * 3 + i] = r[t * 3 + i];
                        if (p) o[(t + p) * 3 + i] = r[t * 3 + i];
                    }
                }
            }
        }
    }
    for (; f < blk->nf; f++) {
        float act[3];
        const float cv0_0 = blk->cond[(f + 0) * 1 + 0];
        float* restrict h = blk->head + f * 3;
        {
            float a0_0 = cb[0];
            float a0_1 = cb[1];
            float a0_2 = cb[2];
            const float* restrict wk = w;
            for (int k = 0; k < 15; k++) {
                const float* restrict xk = tap[k] + f * 3;
                {
                    float x0_0 = xk[0];
                    float x0_1 = xk[1];
                    float w0_0 = wk[0];
                    float w0_1 = wk[1];
                    float w0_2 = wk[2];
                    float w1_0 = wk[3];
                    float w1_1 = wk[4];
                    float w1_2 = wk[5];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_0), "+w"(x0_1), "+w"(w0_0), "+w"(w0_1), "+w"(w0_2), "+w"(w1_0), "+w"(w1_1), "+w"(w1_2));
#endif
                    a0_0 = NAM_FMA(w0_0, x0_0, a0_0);
                    a0_1 = NAM_FMA(w0_1, x0_0, a0_1);
                    a0_2 = NAM_FMA(w0_2, x0_0, a0_2);
                    a0_0 = NAM_FMA(w1_0, x0_1, a0_0);
                    a0_1 = NAM_FMA(w1_1, x0_1, a0_1);
                    a0_2 = NAM_FMA(w1_2, x0_1, a0_2);
                }
                {
                    float x0_2 = xk[2];
                    float w2_0 = wk[6];
                    float w2_1 = wk[7];
                    float w2_2 = wk[8];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_2), "+w"(w2_0), "+w"(w2_1), "+w"(w2_2));
#endif
                    a0_0 = NAM_FMA(w2_0, x0_2, a0_0);
                    a0_1 = NAM_FMA(w2_1, x0_2, a0_1);
                    a0_2 = NAM_FMA(w2_2, x0_2, a0_2);
                }
                wk += 9;
            }
            float m0_0 = mx[0];
            float m0_1 = mx[1];
            float m0_2 = mx[2];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(m0_0), "+w"(m0_1), "+w"(m0_2));
#endif
            a0_0 = NAM_FMA(m0_0, cv0_0, a0_0);
            a0_1 = NAM_FMA(m0_1, cv0_0, a0_1);
            a0_2 = NAM_FMA(m0_2, cv0_0, a0_2);
            const float s_a0_0 = a0_0 * 0.01f;
            const float s_a0_1 = a0_1 * 0.01f;
            const float s_a0_2 = a0_2 * 0.01f;
            a0_0 = fmaxf(a0_0, s_a0_0);
            a0_1 = fmaxf(a0_1, s_a0_1);
            a0_2 = fmaxf(a0_2, s_a0_2);
            act[0] = a0_0;
            act[1] = a0_1;
            act[2] = a0_2;
            float h0_0 = h[0];
            float h0_1 = h[1];
            float h0_2 = h[2];
#if NAM_PIN_FP
            __asm__ volatile("" : "+w"(h0_0), "+w"(h0_1), "+w"(h0_2));
#endif
            h0_0 += a0_0;
            h0_1 += a0_1;
            h0_2 += a0_2;
            h[0] = h0_0;
            h[1] = h0_1;
            h[2] = h0_2;
        }
        if (d->out) {
            const float* restrict xin = tap[14] + f * 3;
            float* restrict o = d->out + (d[1].wp + f) * 3;
            int l0 = d[1].wp + f, p0 = 0, p1 = 0;
            if (d->out_cols) {
                p0 = l0 < NAM_A2LITE_MAX_BUFFER_SIZE ? d->out_cols : (l0 >= d->out_cols ? -d->out_cols : 0);
                int l1 = l0 + 0;
                p1 = l1 < NAM_A2LITE_MAX_BUFFER_SIZE ? d->out_cols : (l1 >= d->out_cols ? -d->out_cols : 0);
            }
            float r[3];
            float* restrict om = o + p0 * 3;
            {
                float a0_0 = lb[0];
                float a0_1 = lb[1];
                float a0_2 = lb[2];
                {
                    float x0_0 = act[0];
                    float x0_1 = act[1];
                    float w0_0 = lw[0];
                    float w0_1 = lw[1];
                    float w0_2 = lw[2];
                    float w1_0 = lw[3];
                    float w1_1 = lw[4];
                    float w1_2 = lw[5];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_0), "+w"(x0_1), "+w"(w0_0), "+w"(w0_1), "+w"(w0_2), "+w"(w1_0), "+w"(w1_1), "+w"(w1_2));
#endif
                    a0_0 = NAM_FMA(w0_0, x0_0, a0_0);
                    a0_1 = NAM_FMA(w0_1, x0_0, a0_1);
                    a0_2 = NAM_FMA(w0_2, x0_0, a0_2);
                    a0_0 = NAM_FMA(w1_0, x0_1, a0_0);
                    a0_1 = NAM_FMA(w1_1, x0_1, a0_1);
                    a0_2 = NAM_FMA(w1_2, x0_1, a0_2);
                }
                {
                    float x0_2 = act[2];
                    float w2_0 = lw[6];
                    float w2_1 = lw[7];
                    float w2_2 = lw[8];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_2), "+w"(w2_0), "+w"(w2_1), "+w"(w2_2));
#endif
                    a0_0 = NAM_FMA(w2_0, x0_2, a0_0);
                    a0_1 = NAM_FMA(w2_1, x0_2, a0_1);
                    a0_2 = NAM_FMA(w2_2, x0_2, a0_2);
                }
                float xi0_0 = xin[0];
                float xi0_1 = xin[1];
                float xi0_2 = xin[2];
#if NAM_PIN_FP
                __asm__ volatile("" : "+w"(xi0_0), "+w"(xi0_1), "+w"(xi0_2));
#endif
                a0_0 += xi0_0;
                a0_1 += xi0_1;
                a0_2 += xi0_2;
                if (p0 == p1) {
                    o[0] = a0_0;
                    o[1] = a0_1;
                    o[2] = a0_2;
                    if (p0) {
                        om[0] = a0_0;
                        om[1] = a0_1;
                        om[2] = a0_2;
                    }
                } else {
                    r[0] = a0_0;
                    r[1] = a0_1;
                    r[2] = a0_2;
                }
            }
            if (p0 != p1) {
                for (int t = 0; t < 1; t++) {
                    int l = l0 + t;
                    int p = l < NAM_A2LITE_MAX_BUFFER_SIZE ? d->out_cols : (l >= d->out_cols ? -d->out_cols : 0);
                    for (int i = 0; i < 3; i++) {
                        o[t * 3 + i] = r[t * 3 + i];
                        if (p) o[(t + p) * 3 + i] = r[t * 3 + i];
                    }
                }
            }
        }
    }
#else
    nam_la0_layer_k15_c(d->w, d->rb, d->wp, d->cols, d->dil, blk->cond, blk->head,
        d->out, d[1].wp, d->out_cols, blk->nf);
#endif
    { const int n = d->wp + blk->nf; d->wp = n >= d->cols ? n - d->cols : n; }
}

/* Layer array 0 head: 16-tap conv 3 -> 1 over the linear head buffer.
 * Tile T=8 x O=1, J=2. */
static NAM_NOINLINE void nam_la0_head(const float* restrict hw,
    const float* restrict hbuf, float* restrict y, int nf)
{
    const float* restrict hbias = hw + 48;
    int f = 0;
    for (; f + 8 <= nf; f += 8) {
        {
            float a0_0 = hbias[0];
            float a1_0 = hbias[0];
            float a2_0 = hbias[0];
            float a3_0 = hbias[0];
            float a4_0 = hbias[0];
            float a5_0 = hbias[0];
            float a6_0 = hbias[0];
            float a7_0 = hbias[0];
            const float* restrict wk = hw;
            for (int k = 0; k < 16; k++) {
                const float* restrict xk = hbuf + (f + k) * 3;
                {
                    float x0_0 = xk[0];
                    float x0_1 = xk[1];
                    float x1_0 = xk[3];
                    float x1_1 = xk[4];
                    float x2_0 = xk[6];
                    float x2_1 = xk[7];
                    float x3_0 = xk[9];
                    float x3_1 = xk[10];
                    float x4_0 = xk[12];
                    float x4_1 = xk[13];
                    float x5_0 = xk[15];
                    float x5_1 = xk[16];
                    float x6_0 = xk[18];
                    float x6_1 = xk[19];
                    float x7_0 = xk[21];
                    float x7_1 = xk[22];
                    float w0_0 = wk[0];
                    float w1_0 = wk[1];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_0), "+w"(x0_1), "+w"(x1_0), "+w"(x1_1), "+w"(x2_0), "+w"(x2_1), "+w"(x3_0), "+w"(x3_1), "+w"(x4_0), "+w"(x4_1), "+w"(x5_0), "+w"(x5_1), "+w"(x6_0), "+w"(x6_1));
                    __asm__ volatile("" : "+w"(x7_0), "+w"(x7_1), "+w"(w0_0), "+w"(w1_0));
#endif
                    a0_0 = NAM_FMA(w0_0, x0_0, a0_0);
                    a1_0 = NAM_FMA(w0_0, x1_0, a1_0);
                    a2_0 = NAM_FMA(w0_0, x2_0, a2_0);
                    a3_0 = NAM_FMA(w0_0, x3_0, a3_0);
                    a4_0 = NAM_FMA(w0_0, x4_0, a4_0);
                    a5_0 = NAM_FMA(w0_0, x5_0, a5_0);
                    a6_0 = NAM_FMA(w0_0, x6_0, a6_0);
                    a7_0 = NAM_FMA(w0_0, x7_0, a7_0);
                    a0_0 = NAM_FMA(w1_0, x0_1, a0_0);
                    a1_0 = NAM_FMA(w1_0, x1_1, a1_0);
                    a2_0 = NAM_FMA(w1_0, x2_1, a2_0);
                    a3_0 = NAM_FMA(w1_0, x3_1, a3_0);
                    a4_0 = NAM_FMA(w1_0, x4_1, a4_0);
                    a5_0 = NAM_FMA(w1_0, x5_1, a5_0);
                    a6_0 = NAM_FMA(w1_0, x6_1, a6_0);
                    a7_0 = NAM_FMA(w1_0, x7_1, a7_0);
                }
                {
                    float x0_2 = xk[2];
                    float x1_2 = xk[5];
                    float x2_2 = xk[8];
                    float x3_2 = xk[11];
                    float x4_2 = xk[14];
                    float x5_2 = xk[17];
                    float x6_2 = xk[20];
                    float x7_2 = xk[23];
                    float w2_0 = wk[2];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_2), "+w"(x1_2), "+w"(x2_2), "+w"(x3_2), "+w"(x4_2), "+w"(x5_2), "+w"(x6_2), "+w"(x7_2), "+w"(w2_0));
#endif
                    a0_0 = NAM_FMA(w2_0, x0_2, a0_0);
                    a1_0 = NAM_FMA(w2_0, x1_2, a1_0);
                    a2_0 = NAM_FMA(w2_0, x2_2, a2_0);
                    a3_0 = NAM_FMA(w2_0, x3_2, a3_0);
                    a4_0 = NAM_FMA(w2_0, x4_2, a4_0);
                    a5_0 = NAM_FMA(w2_0, x5_2, a5_0);
                    a6_0 = NAM_FMA(w2_0, x6_2, a6_0);
                    a7_0 = NAM_FMA(w2_0, x7_2, a7_0);
                }
                wk += 3;
            }
            y[(f + 0) * 1 + 0] = a0_0;
            y[(f + 1) * 1 + 0] = a1_0;
            y[(f + 2) * 1 + 0] = a2_0;
            y[(f + 3) * 1 + 0] = a3_0;
            y[(f + 4) * 1 + 0] = a4_0;
            y[(f + 5) * 1 + 0] = a5_0;
            y[(f + 6) * 1 + 0] = a6_0;
            y[(f + 7) * 1 + 0] = a7_0;
        }
    }
    for (; f < nf; f++) {
        {
            float a0_0 = hbias[0];
            const float* restrict wk = hw;
            for (int k = 0; k < 16; k++) {
                const float* restrict xk = hbuf + (f + k) * 3;
                {
                    float x0_0 = xk[0];
                    float x0_1 = xk[1];
                    float w0_0 = wk[0];
                    float w1_0 = wk[1];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_0), "+w"(x0_1), "+w"(w0_0), "+w"(w1_0));
#endif
                    a0_0 = NAM_FMA(w0_0, x0_0, a0_0);
                    a0_0 = NAM_FMA(w1_0, x0_1, a0_0);
                }
                {
                    float x0_2 = xk[2];
                    float w2_0 = wk[2];
#if NAM_PIN_FP
                    __asm__ volatile("" : "+w"(x0_2), "+w"(w2_0));
#endif
                    a0_0 = NAM_FMA(w2_0, x0_2, a0_0);
                }
                wk += 3;
            }
            y[(f + 0) * 1 + 0] = a0_0;
        }
    }
}

/* Point the layer descriptors at the instance's capture and ring state. */
static void nam_bind(nam_a2lite_t* inst) {
    nam_a2lite_state_t* const state = inst->state;
    const nam_a2lite_weights_t* const wt = inst->weights;
    (void)state; (void)wt;
    { nam_a2lite_layer_t* const d = inst->la0_layers;
        d[0].w = wt->la0_w + 3; d[0].rb = state->la0_l0_rb; d[0].out = state->la0_l1_rb; d[0].cols = 5 + NAM_A2LITE_MAX_BUFFER_SIZE; d[0].dil = 1; d[0].out_cols = 15 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[1].w = wt->la0_w + 75; d[1].rb = state->la0_l1_rb; d[1].out = state->la0_l2_rb; d[1].cols = 15 + NAM_A2LITE_MAX_BUFFER_SIZE; d[1].dil = 3; d[1].out_cols = 35 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[2].w = wt->la0_w + 147; d[2].rb = state->la0_l2_rb; d[2].out = state->la0_l3_rb; d[2].cols = 35 + NAM_A2LITE_MAX_BUFFER_SIZE; d[2].dil = 7; d[2].out_cols = 85 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[3].w = wt->la0_w + 219; d[3].rb = state->la0_l3_rb; d[3].out = state->la0_l4_rb; d[3].cols = 85 + NAM_A2LITE_MAX_BUFFER_SIZE; d[3].dil = 17; d[3].out_cols = 205 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[4].w = wt->la0_w + 291; d[4].rb = state->la0_l4_rb; d[4].out = state->la0_l5_rb; d[4].cols = 205 + NAM_A2LITE_MAX_BUFFER_SIZE; d[4].dil = 41; d[4].out_cols = 505 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[5].w = wt->la0_w + 363; d[5].rb = state->la0_l5_rb; d[5].out = state->la0_l6_rb; d[5].cols = 505 + NAM_A2LITE_MAX_BUFFER_SIZE; d[5].dil = 101; d[5].out_cols = 1195 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[6].w = wt->la0_w + 435; d[6].rb = state->la0_l6_rb; d[6].out = state->la0_l7_rb; d[6].cols = 1195 + NAM_A2LITE_MAX_BUFFER_SIZE; d[6].dil = 239; d[6].out_cols = 5 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[7].w = wt->la0_w + 507; d[7].rb = state->la0_l7_rb; d[7].out = state->la0_l8_rb; d[7].cols = 5 + NAM_A2LITE_MAX_BUFFER_SIZE; d[7].dil = 1; d[7].out_cols = 15 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[8].w = wt->la0_w + 579; d[8].rb = state->la0_l8_rb; d[8].out = state->la0_l9_rb; d[8].cols = 15 + NAM_A2LITE_MAX_BUFFER_SIZE; d[8].dil = 3; d[8].out_cols = 35 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[9].w = wt->la0_w + 651; d[9].rb = state->la0_l9_rb; d[9].out = state->la0_l10_rb; d[9].cols = 35 + NAM_A2LITE_MAX_BUFFER_SIZE; d[9].dil = 7; d[9].out_cols = 85 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[10].w = wt->la0_w + 723; d[10].rb = state->la0_l10_rb; d[10].out = state->la0_l11_rb; d[10].cols = 85 + NAM_A2LITE_MAX_BUFFER_SIZE; d[10].dil = 17; d[10].out_cols = 205 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[11].w = wt->la0_w + 795; d[11].rb = state->la0_l11_rb; d[11].out = state->la0_l12_rb; d[11].cols = 205 + NAM_A2LITE_MAX_BUFFER_SIZE; d[11].dil = 41; d[11].out_cols = 505 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[12].w = wt->la0_w + 867; d[12].rb = state->la0_l12_rb; d[12].out = state->la0_l13_rb; d[12].cols = 505 + NAM_A2LITE_MAX_BUFFER_SIZE; d[12].dil = 101; d[12].out_cols = 1195 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[13].w = wt->la0_w + 939; d[13].rb = state->la0_l13_rb; d[13].out = state->la0_l14_rb; d[13].cols = 1195 + NAM_A2LITE_MAX_BUFFER_SIZE; d[13].dil = 239; d[13].out_cols = 14 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[14].w = wt->la0_w + 1011; d[14].rb = state->la0_l14_rb; d[14].out = state->la0_l15_rb; d[14].cols = 14 + NAM_A2LITE_MAX_BUFFER_SIZE; d[14].dil = 1; d[14].out_cols = 182 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[15].w = wt->la0_w + 1164; d[15].rb = state->la0_l15_rb; d[15].out = state->la0_l16_rb; d[15].cols = 182 + NAM_A2LITE_MAX_BUFFER_SIZE; d[15].dil = 13; d[15].out_cols = 5 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[16].w = wt->la0_w + 1317; d[16].rb = state->la0_l16_rb; d[16].out = state->la0_l17_rb; d[16].cols = 5 + NAM_A2LITE_MAX_BUFFER_SIZE; d[16].dil = 1; d[16].out_cols = 15 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[17].w = wt->la0_w + 1389; d[17].rb = state->la0_l17_rb; d[17].out = state->la0_l18_rb; d[17].cols = 15 + NAM_A2LITE_MAX_BUFFER_SIZE; d[17].dil = 3; d[17].out_cols = 35 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[18].w = wt->la0_w + 1461; d[18].rb = state->la0_l18_rb; d[18].out = state->la0_l19_rb; d[18].cols = 35 + NAM_A2LITE_MAX_BUFFER_SIZE; d[18].dil = 7; d[18].out_cols = 85 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[19].w = wt->la0_w + 1533; d[19].rb = state->la0_l19_rb; d[19].out = state->la0_l20_rb; d[19].cols = 85 + NAM_A2LITE_MAX_BUFFER_SIZE; d[19].dil = 17; d[19].out_cols = 205 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[20].w = wt->la0_w + 1605; d[20].rb = state->la0_l20_rb; d[20].out = state->la0_l21_rb; d[20].cols = 205 + NAM_A2LITE_MAX_BUFFER_SIZE; d[20].dil = 41; d[20].out_cols = 505 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[21].w = wt->la0_w + 1677; d[21].rb = state->la0_l21_rb; d[21].out = state->la0_l22_rb; d[21].cols = 505 + NAM_A2LITE_MAX_BUFFER_SIZE; d[21].dil = 101; d[21].out_cols = 1195 + NAM_A2LITE_MAX_BUFFER_SIZE;
        d[22].w = wt->la0_w + 1749; d[22].rb = state->la0_l22_rb; d[22].out = 0; d[22].cols = 1195 + NAM_A2LITE_MAX_BUFFER_SIZE; d[22].dil = 239; d[22].out_cols = 0;
        memset(&d[23], 0, sizeof(d[23]));
    }
}

void nam_a2lite_reset(nam_a2lite_t* inst) {
    memset(inst->state, 0, sizeof(*inst->state));
    memset(inst->la0_hbuf, 0, sizeof(inst->la0_hbuf));
    for (int l = 0; l < 23; l++) inst->la0_layers[l].wp = 0;
}

void nam_a2lite_set_weights(nam_a2lite_t* inst, const nam_a2lite_weights_t* weights) {
    inst->weights = weights;
    nam_bind(inst);
}

void nam_a2lite_init(nam_a2lite_t* inst, const nam_a2lite_weights_t* weights, nam_a2lite_state_t* state) {
    inst->weights = weights;
    inst->state = state;
    nam_bind(inst);
    nam_a2lite_reset(inst);
}

void nam_a2lite_process(nam_a2lite_t* inst, const float* const* input, float* const* output, int num_frames) {
    nam_a2lite_state_t* const state = inst->state;
    const nam_a2lite_weights_t* const wt = inst->weights;
    const int nf = num_frames;
    const float* restrict cond = input[0];
    nam_blk_t blk;
    blk.cond = cond;
    blk.nf = nf;

    /* ===== Layer array 0 ===== */
    {
        const float* restrict W = wt->la0_w;
        NAM_OPAQUE(W);
        /* Rechannel 1 -> 3 into layer 0's ring */
        {
            float* restrict rb = state->la0_l0_rb;
            const int cols = (5 + NAM_A2LITE_MAX_BUFFER_SIZE);
            int col = inst->la0_layers[0].wp;
            for (int f = 0; f < nf; f++) {
                const float* s = &cond[f * 1];
                const float v0 = W[0] * s[0];
                const float v1 = W[1] * s[0];
                const float v2 = W[2] * s[0];
                rb[col * 3 + 0] = v0;
                rb[col * 3 + 1] = v1;
                rb[col * 3 + 2] = v2;
                if (col < NAM_A2LITE_MAX_BUFFER_SIZE) {
                    rb[(col + cols) * 3 + 0] = v0;
                    rb[(col + cols) * 3 + 1] = v1;
                    rb[(col + cols) * 3 + 2] = v2;
                }
                if (++col == cols) col = 0;
            }
        }
        memset(inst->la0_hbuf + 45, 0, (size_t)nf * 3 * sizeof(float));
        blk.head = inst->la0_hbuf + 45;
        nam_la0_layer_k6(&inst->la0_layers[0], &blk);
        nam_la0_layer_k6(&inst->la0_layers[1], &blk);
        nam_la0_layer_k6(&inst->la0_layers[2], &blk);
        nam_la0_layer_k6(&inst->la0_layers[3], &blk);
        nam_la0_layer_k6(&inst->la0_layers[4], &blk);
        nam_la0_layer_k6(&inst->la0_layers[5], &blk);
        nam_la0_layer_k6(&inst->la0_layers[6], &blk);
        nam_la0_layer_k6(&inst->la0_layers[7], &blk);
        nam_la0_layer_k6(&inst->la0_layers[8], &blk);
        nam_la0_layer_k6(&inst->la0_layers[9], &blk);
        nam_la0_layer_k6(&inst->la0_layers[10], &blk);
        nam_la0_layer_k6(&inst->la0_layers[11], &blk);
        nam_la0_layer_k6(&inst->la0_layers[12], &blk);
        nam_la0_layer_k6(&inst->la0_layers[13], &blk);
        nam_la0_layer_k15(&inst->la0_layers[14], &blk);
        nam_la0_layer_k15(&inst->la0_layers[15], &blk);
        nam_la0_layer_k6(&inst->la0_layers[16], &blk);
        nam_la0_layer_k6(&inst->la0_layers[17], &blk);
        nam_la0_layer_k6(&inst->la0_layers[18], &blk);
        nam_la0_layer_k6(&inst->la0_layers[19], &blk);
        nam_la0_layer_k6(&inst->la0_layers[20], &blk);
        nam_la0_layer_k6(&inst->la0_layers[21], &blk);
        nam_la0_layer_k6(&inst->la0_layers[22], &blk);
        nam_la0_head(W + 1821, inst->la0_hbuf, inst->la0_hout, nf);
        nam_la0_hshift(inst->la0_hbuf, nf);
    }

    {
        const float hs = wt->head_scale;
        const float* restrict hout = inst->la0_hout;
        for (int f = 0; f < nf; f++)
            output[0][f] = hs * hout[f * 1 + 0];
    }
}

void nam_a2lite_prewarm(nam_a2lite_t* inst) {
    float zero[NAM_A2LITE_MAX_BUFFER_SIZE], out[NAM_A2LITE_MAX_BUFFER_SIZE];
    const float* in_ptrs[1];
    float* out_ptrs[1];
    memset(zero, 0, sizeof(zero));
    for (int c = 0; c < 1; c++) in_ptrs[c] = zero;
    for (int c = 0; c < 1; c++) out_ptrs[c] = out;
    for (int done = 0; done < NAM_A2LITE_PREWARM_SAMPLES;) {
        const int n = NAM_A2LITE_PREWARM_SAMPLES - done < NAM_A2LITE_MAX_BUFFER_SIZE
            ? NAM_A2LITE_PREWARM_SAMPLES - done : NAM_A2LITE_MAX_BUFFER_SIZE;
        nam_a2lite_process(inst, in_ptrs, out_ptrs, n);
        done += n;
    }
}

/* ===== Dynamic weight loader (C++ set_weights_ order) ===== */
/* conv: for out i, for in j, for tap k -> dst[(k * cin + j) * cout + i] */
static void nam_ld_conv(float* dst, const float** src, int cin, int cout, int taps) {
    const float* w = *src;
    for (int i = 0; i < cout; i++)
        for (int j = 0; j < cin; j++)
            for (int k = 0; k < taps; k++)
                dst[(k * cin + j) * cout + i] = *w++;
    *src = w;
}
static void nam_ld_copy(float* dst, const float** src, int n) {
    memcpy(dst, *src, (size_t)n * sizeof(float));
    *src += n;
}

int nam_a2lite_load_weights(nam_a2lite_weights_t* dst, const float* weights, int num_weights) {
    if (num_weights != 1871) return -1;
    const float* w = weights;
    nam_ld_conv(dst->la0_w + 0, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 3, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 57, &w, 3);
    nam_ld_conv(dst->la0_w + 60, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 63, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 72, &w, 3);
    nam_ld_conv(dst->la0_w + 75, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 129, &w, 3);
    nam_ld_conv(dst->la0_w + 132, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 135, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 144, &w, 3);
    nam_ld_conv(dst->la0_w + 147, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 201, &w, 3);
    nam_ld_conv(dst->la0_w + 204, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 207, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 216, &w, 3);
    nam_ld_conv(dst->la0_w + 219, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 273, &w, 3);
    nam_ld_conv(dst->la0_w + 276, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 279, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 288, &w, 3);
    nam_ld_conv(dst->la0_w + 291, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 345, &w, 3);
    nam_ld_conv(dst->la0_w + 348, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 351, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 360, &w, 3);
    nam_ld_conv(dst->la0_w + 363, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 417, &w, 3);
    nam_ld_conv(dst->la0_w + 420, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 423, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 432, &w, 3);
    nam_ld_conv(dst->la0_w + 435, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 489, &w, 3);
    nam_ld_conv(dst->la0_w + 492, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 495, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 504, &w, 3);
    nam_ld_conv(dst->la0_w + 507, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 561, &w, 3);
    nam_ld_conv(dst->la0_w + 564, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 567, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 576, &w, 3);
    nam_ld_conv(dst->la0_w + 579, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 633, &w, 3);
    nam_ld_conv(dst->la0_w + 636, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 639, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 648, &w, 3);
    nam_ld_conv(dst->la0_w + 651, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 705, &w, 3);
    nam_ld_conv(dst->la0_w + 708, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 711, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 720, &w, 3);
    nam_ld_conv(dst->la0_w + 723, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 777, &w, 3);
    nam_ld_conv(dst->la0_w + 780, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 783, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 792, &w, 3);
    nam_ld_conv(dst->la0_w + 795, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 849, &w, 3);
    nam_ld_conv(dst->la0_w + 852, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 855, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 864, &w, 3);
    nam_ld_conv(dst->la0_w + 867, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 921, &w, 3);
    nam_ld_conv(dst->la0_w + 924, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 927, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 936, &w, 3);
    nam_ld_conv(dst->la0_w + 939, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 993, &w, 3);
    nam_ld_conv(dst->la0_w + 996, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 999, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 1008, &w, 3);
    nam_ld_conv(dst->la0_w + 1011, &w, 3, 3, 15);
    nam_ld_copy(dst->la0_w + 1146, &w, 3);
    nam_ld_conv(dst->la0_w + 1149, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 1152, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 1161, &w, 3);
    nam_ld_conv(dst->la0_w + 1164, &w, 3, 3, 15);
    nam_ld_copy(dst->la0_w + 1299, &w, 3);
    nam_ld_conv(dst->la0_w + 1302, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 1305, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 1314, &w, 3);
    nam_ld_conv(dst->la0_w + 1317, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 1371, &w, 3);
    nam_ld_conv(dst->la0_w + 1374, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 1377, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 1386, &w, 3);
    nam_ld_conv(dst->la0_w + 1389, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 1443, &w, 3);
    nam_ld_conv(dst->la0_w + 1446, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 1449, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 1458, &w, 3);
    nam_ld_conv(dst->la0_w + 1461, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 1515, &w, 3);
    nam_ld_conv(dst->la0_w + 1518, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 1521, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 1530, &w, 3);
    nam_ld_conv(dst->la0_w + 1533, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 1587, &w, 3);
    nam_ld_conv(dst->la0_w + 1590, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 1593, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 1602, &w, 3);
    nam_ld_conv(dst->la0_w + 1605, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 1659, &w, 3);
    nam_ld_conv(dst->la0_w + 1662, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 1665, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 1674, &w, 3);
    nam_ld_conv(dst->la0_w + 1677, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 1731, &w, 3);
    nam_ld_conv(dst->la0_w + 1734, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 1737, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 1746, &w, 3);
    nam_ld_conv(dst->la0_w + 1749, &w, 3, 3, 6);
    nam_ld_copy(dst->la0_w + 1803, &w, 3);
    nam_ld_conv(dst->la0_w + 1806, &w, 1, 3, 1);
    nam_ld_conv(dst->la0_w + 1809, &w, 3, 3, 1);
    nam_ld_copy(dst->la0_w + 1818, &w, 3);
    nam_ld_conv(dst->la0_w + 1821, &w, 3, 1, 16);
    nam_ld_copy(dst->la0_w + 1869, &w, 1);
    dst->head_scale = *w++;
    return 0;
}
