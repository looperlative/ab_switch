// Copyright (C) 2026 Robert Amstadt
// SPDX-License-Identifier: GPL-3.0-only

// Looperlative Stereo A/B - one stereo input, sent to one of two stereo
// outputs. The other output is silent: exact zeros, not merely quiet.
//
// HOW IT AVOIDS CLICKS. The selection (0 for A, 1 for B) goes through two
// moving averages of N samples each, and the result is B's gain; A's gain is
// whatever is left. Two cascaded averages of a step make an S-curve, so the
// gain has no jumps and no corners. Compared with a one-pole smoother or a
// linear ramp:
//
//   * It finishes. 2N samples after the switch the gains are exactly 0 and 1.
//   * Switching back in the middle of a fade is smooth too. A ramp would
//     reverse with a corner; an average cannot.
//
// The averages are kept as integer sums, so they cannot drift however long the
// pedal runs, and "exactly 0 and 1" is meant literally.
//
// The two gains always add up to 1. Both outputs carry the same signal, so if
// the two paths are mixed back together later there is no dip or bump in level
// during the switch. An equal-power crossfade would give a 3 dB bump there.

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include <lv2/core/lv2.h>

#define AB_SWITCH_URI "http://looperlative.com/plugins/ab_switch"

// Length of one average. The whole crossfade takes twice this, 20 ms.
#define AVERAGE_SECONDS 0.010

// N * N has to fit a float's 24-bit mantissa for the gains to stay exact.
#define MAX_AVERAGE 4096

typedef enum {
    PORT_ENABLED = 0,
    PORT_SELECT  = 1,
    PORT_IN_L    = 2,
    PORT_IN_R    = 3,
    PORT_OUT_A_L = 4,
    PORT_OUT_A_R = 5,
    PORT_OUT_B_L = 6,
    PORT_OUT_B_R = 7,
    NUM_PORTS    = 8
} PortIndex;

typedef struct {
    void* port[NUM_PORTS];

    uint32_t  n;        // samples per average
    uint32_t  pos;      // shared write position in both histories
    uint32_t* target;   // last n selections, each 0 or 1
    uint32_t* first;    // last n values of first_sum
    uint32_t  first_sum;    // 0 .. n
    uint32_t  second_sum;   // 0 .. n * n, B's gain before scaling
    bool      settled;      // false until the first run() after activate()
} ABSwitch;

static LV2_Handle
instantiate(const LV2_Descriptor* descriptor, double rate,
            const char* bundle_path, const LV2_Feature* const* features)
{
    (void)descriptor;
    (void)bundle_path;
    (void)features;

    ABSwitch* self = calloc(1, sizeof(*self));
    if (!self) return NULL;

    double n = rate * AVERAGE_SECONDS;
    if (n < 1.0) n = 1.0;
    if (n > MAX_AVERAGE) n = MAX_AVERAGE;
    self->n = (uint32_t)n;

    self->target = calloc(self->n, sizeof(*self->target));
    self->first  = calloc(self->n, sizeof(*self->first));
    if (!self->target || !self->first) {
        free(self->target);
        free(self->first);
        free(self);
        return NULL;
    }
    return self;
}

static void
connect_port(LV2_Handle instance, uint32_t port, void* data)
{
    ABSwitch* self = instance;
    if (port < NUM_PORTS) self->port[port] = data;
}

static void
activate(LV2_Handle instance)
{
    ((ABSwitch*)instance)->settled = false;
}

// Behave as if the selection had always been this one.
static void
settle(ABSwitch* self, uint32_t to_b)
{
    for (uint32_t i = 0; i < self->n; i++) {
        self->target[i] = to_b;
        self->first[i]  = to_b * self->n;
    }
    self->first_sum  = to_b * self->n;
    self->second_sum = to_b * self->n * self->n;
    self->pos        = 0;
    self->settled    = true;
}

static void
run(LV2_Handle instance, uint32_t n_samples)
{
    ABSwitch* self = instance;

    // Bypassed means A, whatever is selected, so that bypass never mutes the
    // rig. It is just another reason to choose A and gets the same crossfade.
    const bool     enabled = *(const float*)self->port[PORT_ENABLED] > 0.5f;
    const uint32_t to_b    = enabled && *(const float*)self->port[PORT_SELECT] > 0.5f;

    const float* in_l  = self->port[PORT_IN_L];
    const float* in_r  = self->port[PORT_IN_R];
    float*       a_l   = self->port[PORT_OUT_A_L];
    float*       a_r   = self->port[PORT_OUT_A_R];
    float*       b_l   = self->port[PORT_OUT_B_L];
    float*       b_r   = self->port[PORT_OUT_B_R];

    if (!self->settled) settle(self, to_b);

    const uint32_t full  = self->n * self->n;
    const float    scale = 1.0f / (float)full;

    for (uint32_t i = 0; i < n_samples; i++) {
        const uint32_t pos = self->pos;

        self->first_sum += to_b - self->target[pos];
        self->target[pos] = to_b;
        self->second_sum += self->first_sum - self->first[pos];
        self->first[pos] = self->first_sum;
        self->pos = (pos + 1 == self->n) ? 0 : pos + 1;

        // Both inputs are read before anything is written: LV2 lets a host use
        // the same buffer for an input and an output.
        const float    l = in_l[i];
        const float    r = in_r[i];
        const uint32_t b = self->second_sum;

        // The ends are separate cases so the selected output is bit-identical
        // to the input, and the other is zero even if the input is inf or NaN.
        if (b == 0) {
            a_l[i] = l;
            a_r[i] = r;
            b_l[i] = 0.0f;
            b_r[i] = 0.0f;
        } else if (b == full) {
            a_l[i] = 0.0f;
            a_r[i] = 0.0f;
            b_l[i] = l;
            b_r[i] = r;
        } else {
            const float gain_a = (float)(full - b) * scale;
            const float gain_b = (float)b * scale;
            a_l[i] = l * gain_a;
            a_r[i] = r * gain_a;
            b_l[i] = l * gain_b;
            b_r[i] = r * gain_b;
        }
    }
}

static void
cleanup(LV2_Handle instance)
{
    ABSwitch* self = instance;
    free(self->target);
    free(self->first);
    free(self);
}

static const LV2_Descriptor descriptor = {
    AB_SWITCH_URI, instantiate, connect_port, activate, run, NULL, cleanup, NULL
};

LV2_SYMBOL_EXPORT const LV2_Descriptor*
lv2_descriptor(uint32_t index)
{
    return index == 0 ? &descriptor : NULL;
}
