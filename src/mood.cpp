/* The Schwung side: knobs, and a thread that does the heavy part. The audio callback only copies. */
#include "mood.h"
#include <atomic>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include "host/audio_fx_api_v2.h"

enum { RING = 16384, LATE = 2 * H };                    /* LATE: what the thread may lag behind, on top of the N of the sound itself */
static const char *const MOODS[] = {"Dark", "Sad", "Blue", "Off", "Warm", "Happy", "Dream"};
static const int SCALES[] = {-2, -1, 0, OFF, 1, 2, 3};
static const char *const KEYS[] = {"Auto", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

struct Fx {
    Mood m; float in[RING][2], out[RING][2];
    std::atomic<unsigned> written, done; std::atomic<int> mood, key, found, minor, sure, quit; unsigned dropped;
    sem_t go; pthread_t thread;
};

static void *work(void *v) {
    Fx *f = (Fx *)v; sched_param sp = {}; sched_setscheduler(0, SCHED_OTHER, &sp);
    cpu_set_t cpus; CPU_ZERO(&cpus); for (int i = 0; i < 3; i++) CPU_SET(i, &cpus);     /* core 3 is for Move's audio */
    sched_setaffinity(0, sizeof cpus, &cpus);
    while (sem_wait(&f->go), !f->quit) {
        for (unsigned d = f->done; !f->quit && f->written - d >= 128; d += 128, f->done = d) {
            if (f->written - d > RING / 2) { memset(f->out, 0, sizeof f->out); d = f->written - 128; }      /* far behind: go on from now */
            mood_set(&f->m, f->key ? f->key - 1 : f->m.found, SCALES[f->mood], f->m.bend);
            float (*x)[2] = f->out + d % RING; memcpy(x, f->in + d % RING, 128 * sizeof *x); mood_run(&f->m, x, 128);
            f->found = f->m.found; f->minor = f->m.minor; f->sure = f->m.steps > 0; }
    }
    return nullptr;
}

static void *create(const char *, const char *) {
    Fx *f = (Fx *)calloc(1, sizeof(Fx)); if (!f) return nullptr;
    mood_init(&f->m, 44100); f->mood = 3; sem_init(&f->go, 0, 0);
    if (pthread_create(&f->thread, nullptr, work, f)) { sem_destroy(&f->go); free(f); return nullptr; }
    return f;
}
static void destroy(void *v) { Fx *f = (Fx *)v; if (!f) return; f->quit = 1; sem_post(&f->go); pthread_join(f->thread, nullptr); sem_destroy(&f->go); free(f); }

static void process(void *v, int16_t *x, int n) {
    Fx *f = (Fx *)v; const unsigned w = f->written, r = w - LATE;
    for (int i = 0; i < 2 * n; i++) f->in[(w + i / 2) % RING][i & 1] = x[i] / 32768.f;
    f->written = w + n; sem_post(&f->go);
    const bool ready = (int)(f->done - (r + n)) >= 0; if (!ready) f->dropped++;
    for (int i = 0; i < 2 * n; i++) { const float s = ready ? f->out[(r + i / 2) % RING][i & 1] * 32768 : 0; x[i] = s > 32767 ? 32767 : s < -32768 ? -32768 : (int16_t)lrintf(s); }
}

/* a name from the list, or its number */
static int pick(const char *s, const char *const *names, int n, int now) {
    for (int i = 0; i < n; i++) if (!strcmp(s, names[i])) return i;
    char *end; const long i = strtol(s, &end, 10); return end != s && i >= 0 && i < n ? (int)i : now;
}
static void set(void *v, const char *k, const char *s) {
    Fx *f = (Fx *)v;
    if (!strcmp(k, "mood")) f->mood = pick(s, MOODS, 7, f->mood);
    else if (!strcmp(k, "key")) f->key = pick(s, KEYS, 13, f->key);
    else if (!strcmp(k, "state")) { const char *a = strstr(s, "\"mood\":"), *b = strstr(s, "\"key\":"); if (a) f->mood = pick(a + 7, MOODS, 7, f->mood); if (b) f->key = pick(b + 6, KEYS, 13, f->key); }
}
static int get(void *v, const char *k, char *b, int n) {
    Fx *f = (Fx *)v;
    if (!strcmp(k, "mood")) return snprintf(b, n, "%s", MOODS[f->mood]);
    if (!strcmp(k, "key")) return snprintf(b, n, "%s", KEYS[f->key]);
    if (!strcmp(k, "heard")) return f->sure ? snprintf(b, n, "%s %s", KEYS[f->found + 1], f->minor ? "min" : "maj") : snprintf(b, n, "-");
    if (!strcmp(k, "dropped")) return snprintf(b, n, "%u", f->dropped);
    if (!strcmp(k, "state")) return snprintf(b, n, "{\"mood\":%d,\"key\":%d}", (int)f->mood, (int)f->key);
    return -1;
}

extern "C" __attribute__((visibility("default"))) audio_fx_api_v2_t *move_audio_fx_init_v2(const host_api_v1_t *) {
    static audio_fx_api_v2_t api = {AUDIO_FX_API_VERSION_2, create, destroy, process, set, get, nullptr}; return &api;
}
