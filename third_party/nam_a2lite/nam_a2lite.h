#ifndef NAM_A2LITE_H
#define NAM_A2LITE_H

#include <stdint.h>

/* 2: caller-owned instances (nam_a2lite_t, nam_a2lite_state_t, nam_a2lite_weights_t). */
#define NAM_A2LITE_API_VERSION 2

#ifndef NAM_A2LITE_MAX_BUFFER_SIZE
#define NAM_A2LITE_MAX_BUFFER_SIZE 64
#endif

/* NAM_WEIGHTS: section for the baked const capture (nam_a2lite_builtin_weights). */
#ifndef NAM_WEIGHTS
#define NAM_WEIGHTS
#endif
#ifndef NAM_ALIGNED
  #if defined(__GNUC__)
    #define NAM_ALIGNED(n) __attribute__((aligned(n)))
  #else
    #define NAM_ALIGNED(n)
  #endif
#endif

#define NAM_A2LITE_IN_CHANNELS 1
#define NAM_A2LITE_OUT_CHANNELS 1
#define NAM_A2LITE_SAMPLE_RATE 48000.0f
/* Receptive field: samples of silence nam_a2lite_prewarm() runs after a reset,
   as NeuralAmpModelerCore does (its WaveNet prewarm formula). */
#define NAM_A2LITE_PREWARM_SAMPLES 6347

/* A capture, packed into the kernels' layout. Read-only while processing,
   so any number of instances can share one. Hot: e.g. DTCM on Cortex-M7. */
typedef struct NAM_ALIGNED(32) nam_a2lite_weights_t {
    float la0_w[1870];
    float head_scale;
} nam_a2lite_weights_t;

/* Ring buffers: (lookback + NAM_A2LITE_MAX_BUFFER_SIZE) live columns plus a
   NAM_A2LITE_MAX_BUFFER_SIZE-column mirror, C floats per column. */
typedef struct nam_a2lite_state_t {
    float la0_l0_rb[3 * (5 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l1_rb[3 * (15 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l2_rb[3 * (35 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l3_rb[3 * (85 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l4_rb[3 * (205 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l5_rb[3 * (505 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l6_rb[3 * (1195 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l7_rb[3 * (5 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l8_rb[3 * (15 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l9_rb[3 * (35 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l10_rb[3 * (85 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l11_rb[3 * (205 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l12_rb[3 * (505 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l13_rb[3 * (1195 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l14_rb[3 * (14 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l15_rb[3 * (182 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l16_rb[3 * (5 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l17_rb[3 * (15 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l18_rb[3 * (35 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l19_rb[3 * (85 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l20_rb[3 * (205 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l21_rb[3 * (505 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    float la0_l22_rb[3 * (1195 + 2 * NAM_A2LITE_MAX_BUFFER_SIZE)];
    int _unused;
} nam_a2lite_state_t;

/* Per-layer call descriptor (private; set up by nam_a2lite_init). */
typedef struct nam_a2lite_layer_t {
    const float* w; /* this layer's weights */
    const float* rb; /* input ring */
    float* out; /* output: next layer's ring, next array's input, or 0 */
    int cols; /* input ring live columns */
    int dil; /* dilation */
    int out_cols; /* output ring live columns (0: linear output) */
    int wp; /* input ring write position */
} nam_a2lite_layer_t;

/* One running engine: its hot buffers, plus the capture and ring state it
   uses. Hot: e.g. DTCM on Cortex-M7. Fields are private. */
typedef struct NAM_ALIGNED(32) nam_a2lite_t {
    nam_a2lite_layer_t la0_layers[24]; /* + a zero sentinel */
    float la0_hbuf[3 * (15 + NAM_A2LITE_MAX_BUFFER_SIZE)] NAM_ALIGNED(32); /* head accumulator + 15 history columns */
    float la0_hout[1 * NAM_A2LITE_MAX_BUFFER_SIZE];
    const nam_a2lite_weights_t* weights;
    nam_a2lite_state_t* state;
} nam_a2lite_t;

/* Bind an instance to a capture and a ring state, and reset it. */
void nam_a2lite_init(nam_a2lite_t* inst, const nam_a2lite_weights_t* weights, nam_a2lite_state_t* state);

/* Switch the capture an instance uses; call nam_a2lite_reset and prewarm afterwards. */
void nam_a2lite_set_weights(nam_a2lite_t* inst, const nam_a2lite_weights_t* weights);

/* Clear the instance's signal state (ring buffers and head history). */
void nam_a2lite_reset(nam_a2lite_t* inst);

/* Run NAM_A2LITE_PREWARM_SAMPLES of silence through the instance, so its output
   starts without a transient. Call after nam_a2lite_init or nam_a2lite_reset, once the
   capture is loaded; not real-time (~NAM_A2LITE_PREWARM_SAMPLES samples of work). */
void nam_a2lite_prewarm(nam_a2lite_t* inst);

/* Process num_frames (<= NAM_A2LITE_MAX_BUFFER_SIZE) of audio */
void nam_a2lite_process(nam_a2lite_t* inst, const float* const* input, float* const* output, int num_frames);

/* Pack a flat weight array (C++ set_weights_ order) into dst.
   Returns 0 on success, -1 on weight count mismatch (dst untouched). */
int nam_a2lite_load_weights(nam_a2lite_weights_t* dst, const float* weights, int num_weights);

#endif /* NAM_A2LITE_H */