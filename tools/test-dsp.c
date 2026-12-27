// Copyright (C) 2026 Robert Amstadt
// SPDX-License-Identifier: GPL-3.0-only

// Offline checks for the Stereo A/B. Drives the real LV2 entry points of the
// native .so; nothing here is built for or run on the device.
//
//     make test
//
// "No click" is checked on the gain itself. With a constant 1.0 at the input
// each output IS its gain, so a click would show up as a large step between
// samples (a jump) or a large change of step (a corner). Both are bounded, for
// single switches and for a selector toggled at random in the middle of fades.

#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <lv2/core/lv2.h>

enum { ENABLED, SELECT, IN_L, IN_R, A_L, A_R, B_L, B_R };

#define LEN 96000

static const LV2_Descriptor* d;
static int failures = 0;

static float inl[LEN], inr[LEN], out[4][LEN], ref[4][LEN];
static float enabled, sel;

static void
check(int ok, const char* what)
{
    printf("  %s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) failures++;
}

static LV2_Handle
start(double rate, float e, float s)
{
    LV2_Handle h = d->instantiate(d, rate, "", NULL);
    if (!h) { puts("instantiate failed"); exit(1); }
    enabled = e;
    sel = s;
    d->connect_port(h, ENABLED, &enabled);
    d->connect_port(h, SELECT, &sel);
    if (d->activate) d->activate(h);
    return h;
}

static void
run(LV2_Handle h, int at, int n)
{
    d->connect_port(h, IN_L, inl + at);
    d->connect_port(h, IN_R, inr + at);
    for (int c = 0; c < 4; c++) d->connect_port(h, A_L + c, out[c] + at);
    d->run(h, n);
}

static void
signal_noise(void)
{
    for (int i = 0; i < LEN; i++) {
        inl[i] = 2.0f * rand() / (float)RAND_MAX - 1.0f;
        inr[i] = 2.0f * rand() / (float)RAND_MAX - 1.0f;
    }
}

static void
signal_dc(void)
{
    for (int i = 0; i < LEN; i++) inl[i] = inr[i] = 1.0f;
}

// 0 = A carries the input and B is silent, 1 = the reverse. Exact.
static int
routed(int to_b, int from, int to)
{
    for (int i = from; i < to; i++) {
        const int on = to_b ? 2 : 0, off = to_b ? 0 : 2;
        if (memcmp(&out[on][i], &inl[i], 4) || memcmp(&out[on + 1][i], &inr[i], 4))
            return 0;
        if (out[off][i] != 0.0f || out[off + 1][i] != 0.0f) return 0;
    }
    return 1;
}

static void
smoothness(int from, int to, double* step, double* corner)
{
    *step = *corner = 0.0;
    for (int c = 0; c < 4; c++)
        for (int i = from + 2; i < to; i++) {
            const double s1 = (double)out[c][i] - out[c][i - 1];
            const double s0 = (double)out[c][i - 1] - out[c][i - 2];
            if (fabs(s1) > *step) *step = fabs(s1);
            if (fabs(s1 - s0) > *corner) *corner = fabs(s1 - s0);
        }
}

static void
at_rate(double rate)
{
    const int fade = (int)(rate * 0.020);
    char what[160];
    double step, corner;
    LV2_Handle h;

    printf("\n  %g Hz\n", rate);

    signal_noise();
    h = start(rate, 1, 0);
    run(h, 0, 1000);
    check(routed(0, 0, 1000), "A selected: A is bit-exact, B is zero, from sample 0");
    sel = 1;
    run(h, 1000, fade + 1000);
    check(!routed(1, 1000, 1000 + fade / 2), "the switch is not instantaneous");
    check(routed(1, 1000 + fade, 2000 + fade), "A to B is complete in 20 ms, exactly");
    sel = 0;
    run(h, 2000 + fade, fade + 1000);
    check(routed(0, 2000 + 2 * fade, 3000 + 2 * fade), "B to A is complete in 20 ms, exactly");
    sel = 1;
    run(h, 3000 + 2 * fade, fade + 1000);
    enabled = 0;
    run(h, 4000 + 3 * fade, fade + 1000);
    check(routed(0, 4000 + 4 * fade, 5000 + 4 * fade), "bypass sends the input to A");
    d->cleanup(h);

    h = start(rate, 1, 1);
    run(h, 0, 1000);
    check(routed(1, 0, 1000), "starting on B: no signal ever leaks to A");
    d->cleanup(h);

    // One average is fade/2 samples, so the ideal curve's steepest step is
    // 1/(fade/2) and its sharpest corner 1/(fade/2)^2. A reversal at worst
    // doubles the corner. 1e-6 is float rounding.
    const double n = fade / 2;
    signal_dc();
    h = start(rate, 1, 0);
    run(h, 0, 100);
    sel = 1;
    run(h, 100, 2 * fade);
    smoothness(0, 100 + 2 * fade, &step, &corner);
    snprintf(what, sizeof what, "one switch: max step %.6f, max corner %.8f", step, corner);
    check(step <= 1.0 / n + 1e-6 && corner <= 1.0 / (n * n) + 1e-6, what);
    d->cleanup(h);

    h = start(rate, 1, 0);
    int at = 0, sums = 1;
    while (at < LEN) {
        int k = 1 + rand() % fade;
        if (k > LEN - at) k = LEN - at;
        run(h, at, k);
        at += k;
        if (rand() % 4) sel = !sel;
        else enabled = !enabled;
    }
    smoothness(0, LEN, &step, &corner);
    snprintf(what, sizeof what, "toggled mid-fade: max step %.6f, max corner %.8f", step, corner);
    check(step <= 1.0 / n + 1e-6 && corner <= 2.0 / (n * n) + 1e-6, what);
    for (int i = 0; i < LEN; i++)
        if (fabsf(out[0][i] + out[2][i] - 1.0f) > 1e-6f) sums = 0;
    check(sums, "A + B equals the input throughout");
    d->cleanup(h);
}

int
main(int argc, char** argv)
{
    void* lib = dlopen(argc > 1 ? argv[1] : "./ab_switch.so", RTLD_NOW);
    if (!lib) { puts(dlerror()); return 1; }
    const LV2_Descriptor* (*get)(uint32_t) =
        (const LV2_Descriptor* (*)(uint32_t))dlsym(lib, "lv2_descriptor");
    if (!get || !(d = get(0))) { puts("no descriptor"); return 1; }
    check(get(1) == NULL, "exactly one plugin in the binary");

    at_rate(44100);
    at_rate(48000);
    at_rate(96000);

    puts("\n  host behaviour");

    // Same input, different block sizes.
    signal_noise();
    LV2_Handle h = start(48000, 1, 0);
    run(h, 0, 4096);
    sel = 1;
    run(h, 4096, 4096);
    memcpy(ref, out, sizeof ref);
    d->cleanup(h);
    h = start(48000, 1, 0);
    for (int i = 0; i < 8192; i += 64) { sel = i >= 4096; run(h, i, 64); }
    int same = 1;
    for (int c = 0; c < 4; c++) same &= !memcmp(ref[c], out[c], 8192 * sizeof(float));
    check(same, "output does not depend on the block size");
    d->cleanup(h);

    // In-place: outputs B share the input buffers.
    static float l[8192], r[8192];
    memcpy(l, inl, sizeof l);
    memcpy(r, inr, sizeof r);
    h = start(48000, 1, 0);
    for (int i = 0; i < 8192; i += 64) {
        sel = i >= 4096;
        d->connect_port(h, IN_L, l + i);
        d->connect_port(h, IN_R, r + i);
        d->connect_port(h, A_L, out[0] + i);
        d->connect_port(h, A_R, out[1] + i);
        d->connect_port(h, B_L, l + i);
        d->connect_port(h, B_R, r + i);
        d->run(h, 64);
    }
    check(!memcmp(ref[0], out[0], sizeof l) && !memcmp(ref[1], out[1], sizeof l) &&
          !memcmp(ref[2], l, sizeof l) && !memcmp(ref[3], r, sizeof l),
          "works in place");
    d->cleanup(h);

    // A broken pedal upstream must not reach the silent output.
    for (int i = 0; i < 64; i++) { inl[i] = NAN; inr[i] = INFINITY; }
    h = start(48000, 1, 0);
    run(h, 0, 64);
    int zero = 1;
    for (int i = 0; i < 64; i++) zero &= out[2][i] == 0.0f && out[3][i] == 0.0f;
    check(zero, "the silent output stays zero with NaN / inf at the input");
    d->cleanup(h);

    printf("\n%s\n", failures ? "FAILED" : "all checks passed");
    return failures != 0;
}
