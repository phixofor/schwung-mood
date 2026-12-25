/* The real module, fed with tones where every note is known. Waits for the thread after each block, so nothing depends on how fast the computer is. */
#include "../src/mood.cpp"
#include <time.h>
#include <unistd.h>
#include <vector>
typedef std::vector<int16_t> Sound;
static int good, bad;
static void ok(bool yes, const char *what, float a = 0, float b = 0) { yes ? good++ : bad++; printf("%s  %s", yes ? "ok  " : "FAIL", what); if (!yes) printf("  (%g, %g)", a, b); puts(""); }
static audio_fx_api_v2_t *A;

static float hz(float p) { return 440 * exp2f((p - 69) / 12); }
/* a note with 12 overtones, added to left (1), right (2) or both (3) */
static void note(Sound &s, float from, float len, float p, float loud = 1500, int side = 3) {
    if (s.size() < (size_t)((from + len) * 44100) * 2) s.resize((size_t)((from + len) * 44100) * 2);
    for (int h = 1; h <= 12; h++) for (int i = 0, n = len * 44100; i < n; i++) { const float e = fminf(1, fminf(i, n - i) / 400.f), v = loud / h * e * sinf(fmodf(PI2 * hz(p) * h / 44100 * i, PI2));
        size_t at = ((size_t)(from * 44100) + i) * 2; if (side & 1) s[at] += v; if (side & 2) s[at + 1] += v; }
}
static void chord(Sound &s, float from, float len, std::vector<float> ps) { for (float p : ps) note(s, from, len, p); }
/* i iv V i, twice as long on the home chord; third = 3 or 4 semitones */
static Sound song(int key, int third, float bend, int rounds) {
    Sound s; const int sixth = third + 5; float t = 0;
    for (int r = 0; r < rounds; r++) { const float k = 60 + key + bend; chord(s, t, 1, {k - 24, k, k + third, k + 7}); chord(s, t + 1, 1, {k - 19, k + 5, k + sixth, k + 12}); chord(s, t + 2, 1, {k - 17, k + 7, k + 11, k + 14}); chord(s, t + 3, 1, {k - 24, k, k + third, k + 7}); t += 4; }
    return s;
}
static Sound play(void *f, const Sound &in) {
    Sound out = in; out.resize((in.size() / 256) * 256);
    for (size_t i = 0; i < out.size(); i += 256) { A->process_block(f, &out[i], 128); while (((Fx *)f)->done != ((Fx *)f)->written) usleep(20); }
    return out;
}
static void *open_(const char *mood, const char *key) { void *f = A->create_instance("", nullptr); A->set_param(f, "mood", mood); A->set_param(f, "key", key); return f; }
static const char *ask(void *f, const char *k) { static char b[128]; b[0] = 0; A->get_param(f, k, b, sizeof b); return b; }
/* how loud one frequency is, in dB, over the last second but half */
static float loud(const Sound &s, float f, int side = 0) {
    double a = 0, b = 0; const size_t n = 44100, from = s.size() / 2 - n * 3 / 2; for (size_t i = 0; i < n; i++) { const double w = .5 - .5 * cos(2 * M_PI * i / n), p = 2 * M_PI * f * i / 44100; a += w * s[(from + i) * 2 + side] * cos(p); b += w * s[(from + i) * 2 + side] * sin(p); }
    return 10 * log10(a * a + b * b + 1) - 80;
}

int main() {
    A = move_audio_fx_init_v2(nullptr); char what[200];
    { Sound s = song(0, 3, 0, 2); void *f = A->create_instance("", nullptr); ok(!strcmp(ask(f, "mood"), "Off") && !strcmp(ask(f, "key"), "Auto") && !strcmp(ask(f, "heard"), "-"), "begins with Off, Auto and nothing heard");
      Sound o = play(f, s); int worst = 0; for (size_t i = (N + LATE) * 2; i < o.size(); i++) { const int d = abs(o[i] - s[i - (N + LATE) * 2]); if (d > worst) worst = d; } ok(worst == 0, "Off: every sample is the same, only later", worst); A->destroy_instance(f); }

    struct { const char *mood; int third; float bend; int up; } T[] = {{"Happy", 3, 0, 1}, {"Sad", 4, 0, -1}, {"Happy", 3, .4f, 1}, {"Sad", 4, -.4f, -1}};
    for (auto &t : T) { Sound s = song(0, t.third, t.bend, 4); chord(s, 16, 3, {36 + t.bend, 60 + t.bend, 60.f + t.third + t.bend, 67 + t.bend}); void *f = open_(t.mood, "C"); Sound o = play(f, s); const float k = 60 + t.bend, a = k + t.third, b = a + t.up;
        snprintf(what, sizeof what, "%s, tuning %+.1f: the third is a semitone %s", t.mood, t.bend, t.up > 0 ? "higher" : "lower");
        ok(loud(o, hz(b)) > loud(s, hz(a)) - 3 && loud(o, hz(a)) < loud(s, hz(a)) - 30, what, loud(o, hz(b)) - loud(s, hz(a)), loud(o, hz(a)) - loud(s, hz(a)));
        ok(loud(o, hz(b) * 3) > loud(o, hz(a) * 3) + 20, "  and its overtones went with it", loud(o, hz(b) * 3), loud(o, hz(a) * 3));
        ok(fabsf(loud(o, hz(k)) - loud(s, hz(k))) < 1 && fabsf(loud(o, hz(k + 7)) - loud(s, hz(k + 7))) < 1, "  and the other notes stayed", loud(o, hz(k)) - loud(s, hz(k)), loud(o, hz(k + 7)) - loud(s, hz(k + 7))); A->destroy_instance(f); }

    { Sound s; note(s, 0, 4, 63, 6000, 1); note(s, 0, 4, 67, 6000, 2); void *f = open_("Happy", "C"); Sound o = play(f, s); ok(loud(o, hz(64), 0) > loud(o, hz(64), 1) + 40 && loud(o, hz(67), 1) > loud(o, hz(67), 0) + 40, "left stays left, and right stays right", loud(o, hz(64), 0) - loud(o, hz(64), 1), loud(o, hz(67), 1) - loud(o, hz(67), 0)); A->destroy_instance(f); }

    int right = 0; for (int k = 0; k < 12; k += 1) for (int th = 3; th <= 4; th++) { void *f = open_("Off", "Auto"); play(f, song(k, th, 0, 2)); snprintf(what, sizeof what, "%s %s", KEYS[k + 1], th == 3 ? "min" : "maj"); if (!strcmp(ask(f, "heard"), what)) right++; else printf("      %s was heard as %s\n", what, ask(f, "heard")); A->destroy_instance(f); }
    ok(right == 24, "all 24 keys are heard after 8 seconds", right);

    { void *f = open_("Happy", "Auto"); Sound s = song(0, 3, 0, 5), gap(44100 * 4), s2 = song(6, 3, 0, 1); play(f, s); ok(!strcmp(ask(f, "heard"), "C min"), "Auto: hears C min"); play(f, gap); play(f, s2); ok(!strcmp(ask(f, "heard"), "F# min"), "a new song after a pause: the new key within 4 seconds");
      Sound o = play(f, song(6, 3, 0, 2)); ok(loud(o, hz(70)) > loud(o, hz(69)) + 20, "  and it is that key's third that moves", loud(o, hz(70)), loud(o, hz(69))); A->destroy_instance(f); }

    { void *f = open_("Sad", "F#"); char b[128]; const int n = A->get_param(f, "state", b, sizeof b); void *g = A->create_instance("", nullptr); A->set_param(g, "state", b); ok(n == (int)strlen(b) && !strcmp(ask(g, "mood"), "Sad") && !strcmp(ask(g, "key"), "F#"), "settings come back from state");
      A->set_param(g, "state", "{ \"key\": 2, \"mood\": 5 }"); ok(!strcmp(ask(g, "mood"), "Happy") && !strcmp(ask(g, "key"), "C#"), "  also written another way"); for (const char *j : {"", "{}", "{\"mood\":99,\"key\":-4}", "nonsense"}) A->set_param(g, "state", j), A->set_param(g, "mood", j), A->set_param(g, "key", j); ok(!strcmp(ask(g, "mood"), "Happy") && !strcmp(ask(g, "key"), "C#"), "nonsense changes nothing");
      A->set_param(g, "mood", "1"); ok(!strcmp(ask(g, "mood"), "Sad"), "a number works as well as a name"); ok(A->get_param(g, "what", b, sizeof b) == -1, "unknown questions get no answer"); A->destroy_instance(f); A->destroy_instance(g); }

    { void *f = open_("Happy", "C"); Sound s(44100 * 2 * 3); for (size_t i = 0; i < s.size(); i++) s[i] = (i / 2 / 100) % 2 ? 32767 : -32768; Sound o = play(f, s); long same = 0, n = 0; for (size_t i = (N + LATE) * 2 + 40000; i < o.size(); i += 2) if ((i / 2 - N - LATE) % 100 > 30 && (i / 2 - N - LATE) % 100 < 70) n++, same += (o[i] > 0) == (s[i - (N + LATE) * 2] > 0); ok(same > n * .97, "as loud as it gets: no wrapping around", same, n); A->destroy_instance(f); }

    { void *f = open_("Happy", "C"); Sound s = song(0, 3, 0, 8), s2 = s; for (size_t i = 0; i + 256 <= s.size(); i += 256) A->process_block(f, &s[i], 128); while (((Fx *)f)->done != ((Fx *)f)->written) usleep(1000); const int steps = ((Fx *)f)->m.steps; ok(steps < 700, "the thread fell far behind: it skips ahead, and does not work through all 1378 steps", steps); const int before = atoi(ask(f, "dropped")); play(f, Sound(44100)); const int now = atoi(ask(f, "dropped"));
      Sound o = play(f, song(0, 3, 0, 2)); ok(before > 0 && atoi(ask(f, "dropped")) == now && loud(o, hz(64)) > loud(o, hz(63)) + 20, "  and then it plays on", before, now);
      for (size_t i = 0; i + 256 <= s2.size(); i += 256) A->process_block(f, &s2[i], 128); timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a); A->destroy_instance(f); clock_gettime(CLOCK_MONOTONIC, &b); const float t = b.tv_sec - a.tv_sec + (b.tv_nsec - a.tv_nsec) * 1e-9f; ok(t < .3f, "  and can be removed at once while behind", t); }

    /* sounds that are hard on the arithmetic, straight into the core: silence, almost silence, one click, a flat line, noise, and a fade to nothing */
    { static Mood m; mood_init(&m, 44100); mood_set(&m, 0, 2, 0); static float x[H][2]; int wild = 0, broken = 0; unsigned r = 1; auto rnd = [&]() { r = r * 1103515245 + 12345; return (r >> 16 & 32767) / 16384.f - 1; };
      for (int kind = 0; kind < 8; kind++) for (int t = 0; t < 40; t++) { for (int i = 0; i < H; i++) { const float n = rnd(); x[i][0] = kind == 0 ? 0 : kind == 1 ? roundf(n) / 32768 : kind == 2 ? (t == 5 && i == 7) : kind == 3 ? 1 : kind == 4 ? n : kind == 5 ? sinf(i * .3f) * exp2f(-t) : kind == 6 ? n * 1e-9f : 1e-7f * sinf(i * .1f); x[i][1] = kind % 2 ? x[i][0] : 0; }
          mood_run(&m, x, H); for (int i = 0; i < m.n; i++) wild += !(fabsf(m.hz[i] * N / 44100 - m.peak[i]) < .51f); for (auto &v : x) for (float a : v) broken += !(fabsf(a) < 4); }
      ok(wild == 0, "silence, clicks and noise: every partial is where its peak is", wild); ok(broken == 0, "  and nothing wild comes out", broken); }

    printf("%d passed, %d failed\n", good, bad); return bad != 0;
}
