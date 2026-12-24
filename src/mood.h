/* Moves single notes inside finished music. Only partials that belong to a moved note are shifted, by up
 * to a semitone; all else goes through as it is. The way of shifting one peak of a spectrum at a time is
 * from Laroche and Dolson, "New phase-vocoder techniques for pitch-shifting, harmonizing and other
 * exotic effects" (1999). The sound comes out N samples late. */
#include <math.h>
#include <string.h>
#include <complex>
#include <utility>

typedef std::complex<float> cf;
enum { LOG = 13, N = 1 << LOG, H = N / 8, K = N / 2 + 1, PEAKS = 1400, OFF = 9 };
static const float PI2 = 6.2831853f;

struct Mood {
    float in[N][2], out[N][2], win[N], sr; int fill;    /* fill: samples waiting for the next step */
    cf turn[N / 2], buf[N], X[2][K], Y[2][K]; int rev[N];
    float phase[K], phase2[K], mag[K];
    int n, peak[PEAKS], from[PEAKS + 1], at[K];         /* peaks, where each one's part begins, and whose part a bin is in */
    float hz[PEAKS], move[PEAKS];
    float want[12], now[12], tune; int key;             /* semitones to move each note of the scale, counted from key */
    float heard[12], lean[3]; int steps, quiet, other;  /* how much of each note there was lately, and how far off the piano's pitch */
    int found, minor; float bend;                       /* the key and the tuning that come from it */
};

static void mood_init(Mood *m, float sr) {
    memset((void *)m, 0, sizeof *m); m->sr = sr;
    for (int i = 0; i < N; i++) { m->win[i] = .5f - .5f * cosf(PI2 * i / N); for (int b = 0; b < LOG; b++) m->rev[i] |= ((i >> b) & 1) << (LOG - 1 - b); }
    for (int i = 0; i < N / 2; i++) m->turn[i] = std::polar(1.f, -PI2 * i / N);
}

/* From dark to bright, one note at a time: -2 phrygian, -1 minor, 0 dorian, 1 mixolydian, 2 major, 3 lydian. OFF moves nothing. */
static void mood_set(Mood *m, int key, int scale, float tune) {
    float w[12] = {0};
    if (scale != OFF) {
        if (scale < -1) w[2] = -1;
        if (scale < 1) w[4] = -1; else w[3] = 1;
        if (scale < 0) w[9] = -1; else w[8] = 1;
        if (scale < 2) w[11] = -1; else w[10] = 1;
        if (scale > 2) w[5] = 1;
    }
    memcpy(m->want, w, sizeof w); m->key = key; m->tune = tune;
}

static inline cf mul(cf a, cf b) { return cf(a.real() * b.real() - a.imag() * b.imag(), a.real() * b.imag() + a.imag() * b.real()); }
static void fft(const Mood *m, cf *x) {
    for (int i = 0; i < N; i++) if (i < m->rev[i]) std::swap(x[i], x[m->rev[i]]);
    for (int s = 1; s < N; s <<= 1) for (int i = 0, st = N / 2 / s; i < N; i += 2 * s) for (int j = 0; j < s; j++) {
        const cf a = x[i + j], b = mul(x[i + j + s], m->turn[j * st]); x[i + j] = a + b; x[i + j + s] = a - b; }
}

static inline float pitch(const Mood *m, float hz) { return 69 + 12 * log2f(hz / 440) - m->tune; }
/* How far a pitch is moved: the same all around a moved note, so vibrato stays, and a slope in between, so slides do too. */
static float move_of(const Mood *m, float p) {
    p -= m->key; p -= 12 * floorf(p / 12); const int a = (int)p; float t = (p - a - .35f) / .3f; t = t < 0 ? 0 : t > 1 ? 1 : t;
    return m->now[a % 12] + (m->now[(a + 1) % 12] - m->now[a % 12]) * t;
}

static void find_peaks(Mood *m) {
    const float *g = m->mag; float top = 0; int n = 0;
    for (int k = 0; k < K; k++) if (g[k] > top) top = g[k];
    for (int k = 3; k < K - 2 && n < PEAKS; k++) if (g[k] > g[k-1] && g[k] >= g[k+1] && g[k] > g[k-2] && g[k] >= g[k+2] && g[k] > top * 1e-5f + 1e-3f) {
        const float a = logf(g[k-1]), b = logf(g[k]), c = logf(g[k+1]), d = .5f * (a - c) / (a - 2 * b + c - 1e-6f);
        m->hz[n] = (k + (d > .5f ? .5f : d < -.5f ? -.5f : d)) * m->sr / N; m->peak[n++] = k; }
    m->n = n; m->from[0] = 0; m->from[n] = K;
    for (int i = 1; i < n; i++) { int b = m->peak[i-1]; for (int k = b; k <= m->peak[i]; k++) if (g[k] < g[b]) b = k; m->from[i] = b; }
    for (int i = 0; i < n; i++) for (int k = m->from[i]; k < m->from[i+1]; k++) m->at[k] = i;
}

/* The key, by comparing with how often each note is used in major and in minor (Temperley, "The cognition of
 * basic musical structures", 2001). Another key must hold for a third of the song so far, or 25 seconds, to count. */
static void listen(Mood *m) {
    static const float USE[2][12] = {{5, 2, 3.5f, 2, 4.5f, 4, 2, 4.5f, 2, 3.5f, 1.5f, 4}, {5, 2, 3.5f, 4.5f, 2, 4, 2, 4.5f, 3.5f, 2, 1.5f, 4}};
    float top = 0, c[12], mean = 0, best = -1e9f; int key = 0, minor = 0;
    for (int i = 0; i < m->n; i++) if (m->mag[m->peak[i]] > top) top = m->mag[m->peak[i]];
    if (top < 4) { if (++m->quiet == 64) { memset(m->heard, 0, sizeof m->heard); memset(m->lean, 0, sizeof m->lean); m->steps = m->other = 0; } return; }   /* 1.5 s of silence: a new song */
    m->quiet = 0; m->steps++;
    for (int i = 0; i < 12; i++) c[i] = m->heard[i] * sqrtf(m->heard[i]), mean += USE[0][i] / 12;       /* the same for both */
    for (int t = 0; t < 2; t++) for (int k = 0; k < 12; k++) { float a = 0; for (int i = 0; i < 12; i++) a += (USE[t][i] - mean) * c[(i + k) % 12]; if (a > best) best = a, key = k, minor = t; }
    if (key == m->found) m->other = 0, m->minor = minor;
    else if (++m->other * 3 >= (m->steps < 3230 ? m->steps : 3230)) m->found = key, m->minor = minor, m->other = 0;
    if (hypotf(m->lean[0], m->lean[1]) < .1f * m->lean[2]) return;                          /* nothing is in tune with anything */
    float b = atan2f(m->lean[1], m->lean[0]) / PI2; b -= roundf(b - m->bend); m->bend = fabsf(b) > .6f ? b - roundf(b) : b;
}

/* the middle strength of the six overtones nearest to number h */
static float around(const Mood *m, float hz, int h) {
    float v[6]; int n = 0;
    for (int o = h - 3; o <= h + 3; o++) if (o != h && o > 0) {
        const int k = (int)(hz * o * N / m->sr + .5f); float a = 0; for (int j = k - 1; j <= k + 1; j++) if (j < K && m->mag[j] > a) a = m->mag[j];
        int i = n++; for (; i && v[i-1] > a; i--) v[i] = v[i-1];
        v[i] = a; }
    return (v[(n - 1) / 2] + v[n / 2]) / 2;
}

static void step(Mood *m) {
    for (int i = 0; i < 12; i++) { m->now[i] += (m->want[i] - m->now[i]) * .35f; if (fabsf(m->now[i] - m->want[i]) < .01f) m->now[i] = m->want[i]; }
    for (int i = 0; i < N; i++) m->buf[(i + N / 2) & (N - 1)] = cf(m->in[i][0] * m->win[i], m->in[i][1] * m->win[i]);
    fft(m, m->buf);                                     /* left and right in one go */
    for (int k = 0; k < K; k++) { const cf a = m->buf[k], b = std::conj(m->buf[(N - k) & (N - 1)]), l = (a + b) * .5f, r = mul(a - b, cf(0, -.5f));
        m->X[0][k] = l; m->X[1][k] = r; m->mag[k] = sqrtf(std::norm(l)) + sqrtf(std::norm(r)) + 1e-9f; }
    find_peaks(m);

    for (float &a : m->heard) a *= .9995f;              /* half is forgotten in 32 seconds */
    for (float &a : m->lean) a *= .9995f;
    for (int i = 0; i < m->n; i++) {
        const float f = m->hz[i], g = m->mag[m->peak[i]]; float best = 0; int root = -1, over = 0;
        for (int h = 2; h <= 24 && f / h > 50; h++) {   /* the note it is an overtone of, if any: its move is the one to make. But a
             * major third played above a bass is .8 % off the bass' own overtone, and what sticks out is a note too */
            const int a = m->at[(int)(f / h * N / m->sr + .5f)]; const float g2 = m->mag[m->peak[a]], w = g2 / sqrtf(h);
            if (a < i && fabsf(m->hz[a] * h / f - 1) < .005f && g2 > g * .7f && w > best && g < 6 * around(m, m->hz[a], h)) best = w, root = a, over = h; }
        const float p = pitch(m, f); m->move[i] = root >= 0 ? m->move[root] : f < 30 ? 0 : move_of(m, p);
        if (f > 60 && f < 2000 && over != 3 && over != 5) { const float w = sqrtf(g), q = p + m->tune; m->heard[((int)lroundf(p) + 120) % 12] += w; m->lean[0] += w * cosf(PI2 * q); m->lean[1] += w * sinf(PI2 * q); m->lean[2] += w; }
    }
    listen(m);

    if (m->n) memset((void *)m->Y, 0, sizeof m->Y); else memcpy((void *)m->Y, (void *)m->X, sizeof m->Y);
    memset(m->phase2, 0, sizeof m->phase2);
    for (int i = 0; i < m->n; i++) {
        const int a = m->from[i], b = m->from[i+1];
        if (m->move[i] == 0) { for (int k = a; k < b; k++) m->Y[0][k] += m->X[0][k], m->Y[1][k] += m->X[1][k]; continue; }
        const float d = m->hz[i] * (exp2f(m->move[i] / 12) - 1) * N / m->sr, ph = fmodf(m->phase[m->peak[i]] + PI2 * d * H / N, PI2);
        const int q = (int)floorf(d); const cf r0 = std::polar(1 - (d - q), ph), r1 = std::polar(d - q, ph);
        for (int k = a; k < b; k++) { m->phase2[k] = ph; const int u = k + q;
            for (int c = 0; c < 2; c++) { if (u >= 0 && u < K) m->Y[c][u] += mul(m->X[c][k], r0); if (u + 1 >= 0 && u + 1 < K) m->Y[c][u+1] += mul(m->X[c][k], r1); } }
    }
    memcpy(m->phase, m->phase2, sizeof m->phase);

    for (int k = 0; k < K; k++) { cf l = m->Y[0][k], r = m->Y[1][k]; if (k == 0 || k == N / 2) l = l.real(), r = r.real();
        m->buf[k] = std::conj(l + cf(-r.imag(), r.real())); if (k && k < N / 2) m->buf[N-k] = std::conj(std::conj(l) + cf(r.imag(), r.real())); }
    fft(m, m->buf);                                     /* conjugated before and after: that is the way back */
    memmove(m->out, m->out + H, sizeof m->out - sizeof(float) * 2 * H); memset(m->out + N - H, 0, sizeof(float) * 2 * H);
    const float s = 1 / (.375f * N * (N / H));
    for (int i = 0; i < N; i++) { const cf v = m->buf[(i + N / 2) & (N - 1)]; m->out[i][0] += v.real() * m->win[i] * s; m->out[i][1] -= v.imag() * m->win[i] * s; }
    memmove(m->in, m->in + H, sizeof m->in - sizeof(float) * 2 * H);
}

static void mood_run(Mood *m, float (*x)[2], int n) {
    for (int i = 0; i < n; i++) { float *q = m->in[N - H + m->fill], *o = m->out[m->fill]; std::swap(q[0], x[i][0]); std::swap(q[1], x[i][1]); x[i][0] = o[0]; x[i][1] = o[1]; if (++m->fill == H) { step(m); m->fill = 0; } }
}
