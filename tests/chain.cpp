/* The built module in Schwung's own signal chain: Line In, then Mood. The knob is turned while it plays.
 * build/chain FOLDER MICROSECONDS, where FOLDER has modules/ as on Move, and the other is the wait between blocks. */
#define _Static_assert static_assert
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "host/plugin_api_v1.h"
static int bad; static void ok(bool yes, const char *what, const char *got = "") { bad += !yes; printf("%s  %s%s%s\n", yes ? "ok  " : "FAIL", what, yes ? "" : ": ", yes ? "" : got); }
static float tempo() { return 120; }
static void quiet(const char *) {}
int main(int, char **v) {
    static int16_t mail[256]; static host_api_v1_t h; h.api_version = MOVE_PLUGIN_API_VERSION; h.sample_rate = 44100; h.frames_per_block = 128; h.mapped_memory = (uint8_t *)mail; h.log = quiet; h.get_bpm = tempo;
    char path[600], b[8192]; snprintf(path, sizeof path, "%s/modules/chain/dsp.so", v[1]); void *so = dlopen(path, RTLD_NOW | RTLD_LOCAL); if (!so) { puts(dlerror()); return 1; }
    plugin_api_v2_t *P = ((move_plugin_init_v2_fn)dlsym(so, MOVE_PLUGIN_INIT_V2_SYMBOL))(&h); snprintf(path, sizeof path, "%s/modules/chain", v[1]); void *c = P ? P->create_instance(path, nullptr) : nullptr; if (!c) { puts("no chain"); return 1; }
    auto ask = [&](const char *k) { memset(b, 0, sizeof b); P->get_param(c, k, b, sizeof b); return b; };
    /* a C minor or major chord; returns how much louder the major third is than the minor one, in dB, in the last second */
    long t = 0; int16_t o[256]; auto play = [&](float seconds) { double s[2][2] = {}; const long n = seconds * 44100 / 128; for (long i = 0; i < n; i++) {
            for (int j = 0; j < 128; j++, t++) { double x = 0; for (double f : {130.813, 261.626, 311.127, 391.995}) for (int q = 1; q < 6; q++) x += 1500. / q * sin(2 * M_PI * fmod(f * q * t / 44100, 1)); mail[2*j] = mail[2*j+1] = (int16_t)x; }
            P->render_block(c, o, 128); usleep(atoi(v[2]));
            if (i > n - 345) for (int j = 0; j < 128; j++) for (int q = 0; q < 2; q++) { const double p = 2 * M_PI * (q ? 329.628 : 311.127) * (t - 128 + j) / 44100; s[q][0] += o[2*j] * cos(p); s[q][1] += o[2*j] * sin(p); } }
        return 10 * log10((s[1][0] * s[1][0] + s[1][1] * s[1][1] + 1) / (s[0][0] * s[0][0] + s[0][1] * s[0][1] + 1)); };
    P->set_param(c, "synth:module", "linein"); P->set_param(c, "fx1:module", "mood"); for (int i = 0; i < 2000 && strcmp(ask("fx1:mood"), "Off"); i++) { P->render_block(c, o, 128); usleep(3000); }
    ok(!strcmp(ask("fx1_module"), "mood") && !strcmp(ask("fx1:mood"), "Off"), "the chain loads Mood, and it is Off", b);
    ok(strstr(ask("fx1:ui_hierarchy"), "\"heard\""), "the chain finds its knobs", b); ok(strstr(ask("fx1:chain_params"), "Dream"), "  and what they can be", b);
    auto awake = (int (*)(void *))dlsym(so, "chain_fx_requires_continuous"); ok(awake && awake(c), "it is kept awake in silence, or it would never notice a new song");
    double d = play(3); snprintf(b, sizeof b, "%.0f dB", d); ok(d < -20, "Off: minor stays minor", b);
    P->set_param(c, "fx1:key", "C"); P->set_param(c, "fx1:mood", "Happy"); d = play(3); snprintf(b, sizeof b, "%.0f dB", d); ok(d > 20, "Happy: minor turns major while it plays", b);
    P->set_param(c, "fx1:mood", "3"); d = play(3); snprintf(b, sizeof b, "%.0f dB", d); ok(d < -20, "Off again, by number: back to minor", b);
    ok(!strcmp(ask("fx1:state"), "{\"mood\":3,\"key\":1}"), "its settings are there to be saved", b);
    printf("      blocks that came too late: %s\n", ask("fx1:dropped"));
    P->destroy_instance(c); return bad != 0;
}
