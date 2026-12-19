#include "audio.hpp"

#include <atomic>
#include <cstdint>

namespace {

const int SR = 44100;

struct Noise {
    uint32_t s;
    explicit Noise(uint32_t seed = 0x9E3779B9u) : s(seed) {}
    float next() {  // white noise -1..1
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return (s >> 8) * (2.f / 16777216.f) - 1.f;
    }
};

// ------------------------------------------------------------------ one-shots, synthesised at start-up
// float samples -1..1 -> a raylib Sound
Sound makeSound(const std::vector<float> &s) {
    std::vector<short> pcm(s.size());
    for (size_t i = 0; i < s.size(); i++) pcm[i] = (short)(clampf(s[i], -1, 1) * 32000);
    Wave w{};
    w.frameCount = (unsigned)pcm.size();
    w.sampleRate = SR;
    w.sampleSize = 16;
    w.channels = 1;
    w.data = pcm.data();
    return LoadSoundFromWave(w);  // copies the data
}

void ensure(std::vector<float> &b, size_t n) { if (b.size() < n) b.resize(n, 0.f); }

// a soft bell-like note: sine plus a little of the 2nd and 3rd harmonic, quick attack, exponential decay
void note(std::vector<float> &b, float t0, float hz, float dur, float vol, float decay = 5.f, float harm = 0.3f) {
    size_t a = (size_t)(t0 * SR), n = (size_t)(dur * SR);
    ensure(b, a + n);
    for (size_t i = 0; i < n; i++) {
        float t = i / (float)SR, ph = 2 * PI * hz * t;
        float env = std::min(1.f, t * 300.f) * expf(-t * decay) * std::min(1.f, (dur - t) * 80.f);
        b[a + i] += (sinf(ph) + harm * sinf(2 * ph) + harm * 0.4f * sinf(3 * ph)) * vol * env;
    }
}

// noise through a one-pole low-pass whose cutoff (Hz) and level follow functions of time
template <class Cut, class Amp>
void noiseSweep(std::vector<float> &b, float t0, float dur, Cut cut, Amp amp, uint32_t seed, bool highpass = false) {
    size_t a = (size_t)(t0 * SR), n = (size_t)(dur * SR);
    ensure(b, a + n);
    Noise nz(seed);
    float lp = 0;
    for (size_t i = 0; i < n; i++) {
        float t = i / (float)SR;
        float k = 1 - expf(-2 * PI * cut(t) / SR);
        float x = nz.next();
        lp += (x - lp) * k;
        b[a + i] += (highpass ? x - lp : lp) * amp(t);
    }
}

std::vector<float> normalize(std::vector<float> b, float peak) {
    float m = 1e-6f;
    for (float v : b) m = std::max(m, fabsf(v));
    for (float &v : b) v *= peak / m;
    return b;
}

// ------------------------------------------------------------------ live synth (audio thread)
// The game thread writes targets; the callback glides toward them so nothing clicks.
struct SynthParams {
    std::atomic<float> wind{0}, windCut{400}, turbo{0}, turboHz{3000}, ev{0}, evHz{200}, nitro{0}, scrape{0};
    std::atomic<float> body{0}, bodyHz{60}, lope{0}, h2{0.5f}, h3{0.3f}, h4{0.2f};
    std::atomic<bool> on{false};
};
SynthParams gP;

struct SynthState {
    Noise nzL{0x1234567u}, nzR{0x7654321u}, nzS{0xABCDEFu};
    float wind = 0, windCut = 400, turbo = 0, turboHz = 3000, ev = 0, evHz = 200, nitro = 0, scrape = 0;
    float body = 0, bodyHz = 60, lope = 0, h2 = 0.5f, h3 = 0.3f, h4 = 0.2f;
    float lpL = 0, lpR = 0, lpL2 = 0, lpR2 = 0, nlp = 0, nlp2 = 0, sbp1 = 0, sbp2 = 0, blp = 0;
    double phT = 0, phE = 0, phB = 0;
    float pulseAmp = 1, crackle = 0;
};
SynthState gS;

float glide(float cur, float target, float k) { return cur + (target - cur) * k; }

void synthCallback(void *buffer, unsigned int frames) {
    float *out = (float *)buffer;
    SynthState &s = gS;
    if (!gP.on.load()) {
        for (unsigned i = 0; i < frames * 2; i++) out[i] = 0;
        s.wind = s.turbo = s.ev = s.nitro = s.scrape = s.body = 0;
        return;
    }
    const float tw = gP.wind, twc = gP.windCut, tt = gP.turbo, tth = gP.turboHz, te = gP.ev, teh = gP.evHz, tn = gP.nitro, tsc = gP.scrape;
    const float tb = gP.body, tbh = gP.bodyHz, tl = gP.lope, th2 = gP.h2, th3 = gP.h3, th4 = gP.h4;
    const float g = 1 - expf(-1.f / (0.025f * SR));  // ~25 ms glide
    for (unsigned i = 0; i < frames; i++) {
        s.wind = glide(s.wind, tw, g); s.windCut = glide(s.windCut, twc, g);
        s.turbo = glide(s.turbo, tt, g); s.turboHz = glide(s.turboHz, tth, g);
        s.ev = glide(s.ev, te, g); s.evHz = glide(s.evHz, teh, g);
        s.nitro = glide(s.nitro, tn, g * 0.6f); s.scrape = glide(s.scrape, tsc, g * 2);
        s.body = glide(s.body, tb, g); s.bodyHz = glide(s.bodyHz, tbh, g * 2);
        s.lope = glide(s.lope, tl, g); s.h2 = glide(s.h2, th2, g); s.h3 = glide(s.h3, th3, g); s.h4 = glide(s.h4, th4, g);

        float L = 0, R = 0;
        // wind: two decorrelated low-passed noises, so it is wide in stereo
        if (s.wind > 1e-4f) {
            float k = 1 - expf(-2 * PI * s.windCut / SR);
            s.lpL += (s.nzL.next() - s.lpL) * k; s.lpL2 += (s.lpL - s.lpL2) * k;
            s.lpR += (s.nzR.next() - s.lpR) * k; s.lpR2 += (s.lpR - s.lpR2) * k;
            L += s.lpL2 * s.wind * 1.6f;
            R += s.lpR2 * s.wind * 1.6f;
        }
        float c = 0;  // centred sources
        // turbo spooling: a faint high whistle
        if (s.turbo > 1e-4f) {
            s.phT += s.turboHz / SR;
            if (s.phT > 1) s.phT -= 1;
            c += sinf(2 * PI * (float)s.phT) * s.turbo * 0.035f;
        }
        // electric motor whine: a slightly inharmonic stack
        if (s.ev > 1e-4f) {
            s.phE += s.evHz / SR;
            if (s.phE > 1000) s.phE -= 1000;
            float p = 2 * PI * (float)s.phE;
            c += (sinf(p) * 0.55f + sinf(p * 2.02f) * 0.3f + sinf(p * 3.07f) * 0.12f) * s.ev * 0.16f;
        }
        // engine body: the firing pulses under the recorded loop, with a lumpy idle for some engines
        if (s.body > 1e-4f) {
            double prev = s.phB;
            s.phB += s.bodyHz / SR;
            if (s.phB >= 1) {
                s.phB -= 1;
                s.pulseAmp = 1 - s.lope * (s.nzS.next() * 0.5f + 0.5f);
            }
            (void)prev;
            float p = 2 * PI * (float)s.phB;
            float w = sinf(p) + s.h2 * sinf(2 * p) + s.h3 * sinf(3 * p) + s.h4 * sinf(4 * p);
            s.blp += (w - s.blp) * 0.35f;
            c += s.blp * s.pulseAmp * s.body * 0.22f;
        }
        // nitro: a low roar
        if (s.nitro > 1e-4f) {
            float x = s.nzS.next();
            s.nlp += (x - s.nlp) * 0.08f;
            s.nlp2 += (s.nlp - s.nlp2) * 0.08f;
            c += (s.nlp2 * 3.2f + (s.nlp - s.nlp2) * 0.8f) * s.nitro * 0.28f;
        }
        // barrier scrape: band-passed noise that crackles
        if (s.scrape > 1e-4f) {
            float x = s.nzS.next();
            s.sbp1 += (x - s.sbp1) * 0.45f;
            s.sbp2 += (s.sbp1 - s.sbp2) * 0.12f;
            float band = s.sbp1 - s.sbp2;
            if (s.nzS.next() > 0.995f) s.crackle = 1;
            s.crackle *= 0.9985f;
            c += band * (0.35f + 0.65f * s.crackle) * s.scrape * 0.5f;
        }
        L += c; R += c;
        out[i * 2] = clampf(L, -1, 1);
        out[i * 2 + 1] = clampf(R, -1, 1);
    }
}

// ------------------------------------------------------------------ engine characters
struct EngineChar {
    float lo, hi;          // loop pitch at idle and at the limiter
    int gears;
    float redline;         // rpm, for the body layer's firing frequency
    float pulses;          // firing pulses per crank turn (cylinders / 2)
    float body, h2, h3, h4, lope;
    bool turbo, pops, bike, ev;
    float loopVol;
};
const EngineChar ENGINES[] = {
    // lo    hi    g  redline pulses body  h2    h3    h4    lope  turbo  pops   bike   ev    vol
    {0.52f, 1.30f, 5, 6800, 4, 0.18f, 0.60f, 0.35f, 0.15f, 0.35f, false, true, false, false, 1.00f},  // E_V8
    {0.78f, 1.80f, 5, 8200, 2, 0.10f, 0.80f, 0.20f, 0.30f, 0.05f, false, false, false, false, 0.90f}, // E_I4
    {0.74f, 1.70f, 6, 7600, 2, 0.10f, 0.70f, 0.25f, 0.25f, 0.08f, true, true, false, false, 0.90f},   // E_I4T
    {0.70f, 1.66f, 6, 7200, 3, 0.12f, 0.40f, 0.50f, 0.20f, 0.04f, true, true, false, false, 0.95f},   // E_I6T
    {0.86f, 2.05f, 5, 9000, 2, 0.15f, 0.30f, 0.60f, 0.40f, 0.25f, true, true, false, false, 0.90f},   // E_ROTARY
    {0.76f, 1.88f, 6, 9000, 3, 0.12f, 0.50f, 0.45f, 0.30f, 0.08f, false, true, false, false, 0.95f},  // E_FLAT6
    {0.84f, 1.98f, 7, 9200, 6, 0.13f, 0.35f, 0.25f, 0.40f, 0.00f, false, true, false, false, 1.00f},  // E_V12
    {1.00f, 1.00f, 1, 16000, 1, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, false, false, false, true, 0.00f}, // E_EV
    {0.70f, 1.95f, 6, 12000, 2, 0.06f, 0.50f, 0.30f, 0.20f, 0.10f, false, true, true, false, 0.90f},  // E_BIKE
};

// Each car's own voice on top of its engine type, so two cars with the same engine still sound different:
// pitch of the loop and the firing pulses, idle lumpiness, harmonic balance and loudness.
struct CarVoice { float pitch, lope, h2, h3, h4, vol; };
const CarVoice VOICES[BUILTIN_CARS] = {
    // pitch  lope    h2     h3     h4    vol
    {1.00f, +0.10f, 0.00f, 0.00f, 0.00f, 1.00f},  // RAT ROD: big-cam V8, lumpy idle
    {1.09f, -0.05f, -0.10f, +0.12f, 0.00f, 0.95f}, // BANDIT: small-block, revvier and rougher
    {0.92f, +0.18f, +0.12f, 0.00f, -0.05f, 1.05f}, // HORNET: deep, loping truck V8
    {0.97f, -0.25f, -0.15f, 0.00f, +0.12f, 0.85f}, // PHANTOM: smooth and muted
    {1.00f, 0.00f, 0.00f, 0.00f, 0.00f, 1.00f},   // ALLEY CAT
    {1.16f, 0.00f, -0.20f, +0.05f, +0.10f, 0.75f}, // MOCHI: tiny buzzy kei engine
    {1.02f, +0.04f, 0.00f, +0.18f, 0.00f, 0.95f},  // HACHI: raspy twin-cam
    {0.97f, 0.00f, 0.00f, 0.00f, 0.00f, 1.00f},   // TAIYO
    {1.00f, 0.00f, 0.00f, 0.00f, 0.00f, 1.00f},   // KITSUNE
    {1.05f, +0.03f, -0.12f, +0.10f, 0.00f, 0.95f}, // KAZE R: harder-edged six
    {0.98f, +0.14f, +0.15f, -0.10f, 0.00f, 1.00f}, // RONIN: rally burble
    {0.96f, 0.00f, 0.00f, 0.00f, 0.00f, 1.00f},   // STURM 9
    {1.06f, -0.04f, -0.10f, 0.00f, +0.12f, 1.05f}, // STURM RS: sharper race flat-six
    {1.00f, 0.00f, 0.00f, 0.00f, 0.00f, 1.00f},   // OBSIDIAN
    {1.00f, 0.00f, 0.00f, 0.00f, 0.00f, 1.00f},   // HALO X
};
const CarVoice NO_VOICE = {1, 0, 0, 0, 0, 1};
const CarVoice &voiceOf(const CarSpec &sp) {
    if (sp.voice >= 0 && sp.voice < BUILTIN_CARS) return VOICES[sp.voice];  // a plugin car
    for (int i = 0; i < BUILTIN_CARS; i++) if (CARS[i].name == sp.name) return VOICES[i];
    return NO_VOICE;
}

struct Pool {  // the same sound, playable a few times at once
    Sound base{};
    Sound alias[3]{};
    int next = 0;
    void make(Sound s) { base = s; for (auto &a : alias) a = LoadSoundAlias(base); }
    Sound &pick() { Sound &s = alias[next]; next = (next + 1) % 3; return s; }
    void play(float vol, float pitch = 1, float pan = 0) {
        Sound &s = pick();
        SetSoundVolume(s, vol); SetSoundPitch(s, pitch); SetSoundPan(s, clampf(pan, -1, 1));
        PlaySound(s);
    }
    void unload() { for (auto &a : alias) UnloadSoundAlias(a); UnloadSound(base); }
};

struct State {
    Music engine{}, engineBike{}, skid{};
    Music ai[2]{};
    int aiCar[2] = {-1, -1};
    AudioStream synth{};
    Pool impact, pop, horn, crunch;
    Sound beep{}, go{}, chime{}, finalLap{}, fanfare{}, finish{}, escape{}, whoosh{}, swish{}, siren{}, bustS{};
    Sound blowoff{}, clunk{}, glass{}, uiMove{}, uiSelect{}, uiBack{};
    // player engine state
    int gear = 1;
    float rpm = 0, boost = 0, thr = 0, dip = 1, lastThr = 0, popT = -1;
    int popsLeft = 0;
    float sirenPhase = 0;
    bool loopsOn = false;
    // showroom: the selected car idles and revs on the car-select screen
    int showCar = -1;
    float showT = 0;
    bool showOn = false;
};
State S;

void pauseLoops() {
    if (!S.loopsOn) return;
    PauseMusicStream(S.engine); PauseMusicStream(S.engineBike); PauseMusicStream(S.skid);
    for (auto &m : S.ai) PauseMusicStream(m);
    if (IsSoundPlaying(S.siren)) StopSound(S.siren);
    gP.on = false;
    S.loopsOn = false;
}

// the position of a sound relative to the listener: pan -1..1, distance falloff 0..1, doppler factor
struct Placed { float pan, near, doppler; };
Placed place(Vector2 lisP, Vector2 lisV, float lisYaw, Vector2 srcP, Vector2 srcV, float range) {
    Vector2 d = srcP - lisP;
    float dd = len(d);
    Vector2 dir = dd > 0.01f ? d / dd : fwdOf(lisYaw);
    float pan = clampf(dot(dir, rightOf(lisYaw)) * 0.85f, -0.85f, 0.85f);
    float near = clampf(1 - dd / range, 0, 1);
    near *= near;
    const float c = 343.f;
    float vs = -dot(srcV, dir) * METRES, vl = dot(lisV, dir) * METRES;  // approaching speeds, m/s
    float dop = clampf((c + vl) / std::max(60.f, c - vs), 0.75f, 1.35f);
    return {pan, near, dop};
}

}  // namespace

// ------------------------------------------------------------------ load / unload
void Audio::load() {
    InitAudioDevice();
    ok = IsAudioDeviceReady();
    if (!ok) return;
    S.engine = LoadMusicStream(assetPath("audio/engine.ogg").c_str());
    S.engineBike = LoadMusicStream(assetPath("audio/engine-motorcycle.ogg").c_str());
    S.skid = LoadMusicStream(assetPath("audio/skid.ogg").c_str());
    for (auto &m : S.ai) { m = LoadMusicStream(assetPath("audio/engine.ogg").c_str()); m.looping = true; }
    S.engine.looping = S.engineBike.looping = S.skid.looping = true;
    S.impact.make(LoadSound(assetPath("audio/impact.ogg").c_str()));

    {  // countdown tick, GO, lap chime, final lap, win fanfare, finish, escape
        std::vector<float> b;
        note(b, 0, 660, 0.22f, 0.5f, 9);
        S.beep = makeSound(b);
        b.clear();
        note(b, 0, 880, 0.7f, 0.32f, 3.5f); note(b, 0, 1318.5f, 0.7f, 0.22f, 3.5f); note(b, 0, 440, 0.7f, 0.18f, 3.5f);
        S.go = makeSound(normalize(b, 0.7f));
        b.clear();
        note(b, 0, 880, 0.2f, 0.4f, 8); note(b, 0.1f, 1318.5f, 0.45f, 0.4f, 5);
        S.chime = makeSound(normalize(b, 0.6f));
        b.clear();
        const float fl[4] = {659.3f, 880, 1046.5f, 1318.5f};
        for (int i = 0; i < 4; i++) note(b, i * 0.085f, fl[i], i == 3 ? 0.6f : 0.2f, 0.4f, i == 3 ? 4 : 9);
        S.finalLap = makeSound(normalize(b, 0.65f));
        b.clear();
        const float ff[4] = {523.3f, 659.3f, 784, 1046.5f};
        for (int i = 0; i < 4; i++) note(b, i * 0.13f, ff[i], i == 3 ? 1.3f : 0.3f, 0.45f, i == 3 ? 2.2f : 7);
        note(b, 0.39f, 523.3f, 1.3f, 0.25f, 2.2f); note(b, 0.39f, 784, 1.3f, 0.2f, 2.2f); note(b, 0.39f, 261.6f, 1.3f, 0.2f, 2.2f);
        S.fanfare = makeSound(normalize(b, 0.7f));
        b.clear();
        note(b, 0, 784, 0.3f, 0.4f, 6); note(b, 0.16f, 987.8f, 0.8f, 0.4f, 3);
        S.finish = makeSound(normalize(b, 0.6f));
        b.clear();
        note(b, 0, 587.3f, 0.18f, 0.4f, 8); note(b, 0.09f, 880, 0.18f, 0.4f, 8); note(b, 0.18f, 1174.7f, 0.5f, 0.4f, 4);
        S.escape = makeSound(normalize(b, 0.6f));
    }
    {  // nitro whoosh: noise sweeping down
        std::vector<float> b;
        noiseSweep(b, 0, 0.8f, [](float t) { return 3500 * expf(-t * 3) + 200; }, [](float t) { return std::min(1.f, t * 25) * expf(-t * 2.5f); }, 7);
        S.whoosh = makeSound(normalize(b, 0.75f));
    }
    {  // near miss: a short swish, brighter
        std::vector<float> b;
        noiseSweep(b, 0, 0.45f, [](float t) { return 6000 * expf(-t * 6) + 400; },
                   [](float t) { return sinf(PI * std::min(1.f, t / 0.45f)) * (0.6f + 0.4f * expf(-t * 8)); }, 11);
        S.swish = makeSound(normalize(b, 0.6f));
    }
    {  // siren: a two-second wail, 650 Hz up to 1250 Hz and back
        std::vector<float> s((size_t)(2.f * SR));
        float ph = 0;
        for (size_t i = 0; i < s.size(); i++) {
            float t = i / (float)SR;
            float hz = 950 - 300 * cosf(2 * PI * t / 2.f);
            ph += hz / SR;
            float sq = fmodf(ph, 1.f) < 0.5f ? 1.f : -1.f;
            s[i] = (sinf(2 * PI * ph) * 0.6f + sq * 0.12f) * 0.45f;
        }
        S.siren = makeSound(s);
    }
    {  // busted: a falling buzz
        std::vector<float> s((size_t)(1.1f * SR));
        float ph = 0, lp = 0;
        for (size_t i = 0; i < s.size(); i++) {
            float t = i / (float)SR;
            ph += (220 - 120 * t) / SR;
            float x = fmodf(ph, 1.f) < 0.5f ? 0.4f : -0.4f;
            lp += (x - lp) * 0.25f;
            s[i] = lp * std::min(1.f, (1.1f - t) * 4);
        }
        S.bustS = makeSound(s);
    }
    {  // turbo blow-off: a hiss that drops in pitch, with a flutter
        std::vector<float> b;
        noiseSweep(b, 0, 0.42f, [](float t) { return 5000 * expf(-t * 5) + 900; },
                   [](float t) { return std::min(1.f, t * 60) * expf(-t * 7) * (0.75f + 0.25f * sinf(2 * PI * 22 * t)); }, 21, true);
        S.blowoff = makeSound(normalize(b, 0.5f));
    }
    {  // exhaust pop: a low thump with a crack on top
        std::vector<float> b((size_t)(0.16f * SR));
        Noise nz(31);
        float lp = 0;
        for (size_t i = 0; i < b.size(); i++) {
            float t = i / (float)SR;
            float thump = sinf(2 * PI * (70 + 40 * expf(-t * 40)) * t) * expf(-t * 28);
            float x = nz.next();
            lp += (x - lp) * 0.3f;
            b[i] = thump * 0.8f + lp * expf(-t * 70) * 1.4f;
        }
        S.pop.make(makeSound(normalize(b, 0.8f)));
    }
    {  // gear change: a short mechanical clunk
        std::vector<float> b((size_t)(0.07f * SR));
        Noise nz(41);
        for (size_t i = 0; i < b.size(); i++) {
            float t = i / (float)SR;
            b[i] = (sinf(2 * PI * 140 * t) * 0.7f + nz.next() * 0.3f) * expf(-t * 90);
        }
        S.clunk = makeSound(normalize(b, 0.5f));
    }
    {  // car horn: two detuned square-ish tones through a low-pass
        std::vector<float> b((size_t)(0.5f * SR));
        float p1 = 0, p2 = 0, lp = 0;
        for (size_t i = 0; i < b.size(); i++) {
            float t = i / (float)SR;
            p1 += 415.f / SR; p2 += 523.f / SR;
            float x = (fmodf(p1, 1.f) < 0.5f ? 1.f : -1.f) + (fmodf(p2, 1.f) < 0.5f ? 1.f : -1.f);
            lp += (x - lp) * 0.18f;
            b[i] = lp * std::min(1.f, t * 80) * std::min(1.f, (0.5f - t) * 40);
        }
        S.horn.make(makeSound(normalize(b, 0.55f)));
    }
    {  // crash: a crunch of metal (noise falling in pitch) over a deep thud
        std::vector<float> b;
        noiseSweep(b, 0, 0.6f, [](float t) { return 2600 * expf(-t * 6) + 250; }, [](float t) { return std::min(1.f, t * 300) * expf(-t * 7); }, 51);
        noiseSweep(b, 0.05f, 0.3f, [](float) { return 4000.f; }, [](float t) { return 0.3f * expf(-t * 18) * (sinf(2 * PI * 37 * t) > 0 ? 1.f : 0.3f); }, 53, true);
        for (size_t i = 0; i < (size_t)(0.4f * SR); i++) {
            float t = i / (float)SR;
            b[i] += sinf(2 * PI * (55 + 50 * expf(-t * 25)) * t) * expf(-t * 9) * 0.9f;
        }
        S.crunch.make(makeSound(normalize(b, 0.85f)));
    }
    {  // glass: bright random pings for the hardest hits
        std::vector<float> b;
        std::mt19937 r(61);
        for (int i = 0; i < 14; i++) {
            float t0 = std::uniform_real_distribution<float>(0, 0.35f)(r), hz = std::uniform_real_distribution<float>(2800, 6500)(r);
            note(b, t0, hz, 0.35f, std::uniform_real_distribution<float>(0.1f, 0.3f)(r), 14, 0.1f);
        }
        S.glass = makeSound(normalize(b, 0.4f));
    }
    {  // menu: a soft tick, a two-note confirm, a falling back
        std::vector<float> b;
        note(b, 0, 1500, 0.045f, 0.5f, 60, 0.1f);
        S.uiMove = makeSound(normalize(b, 0.35f));
        b.clear();
        note(b, 0, 880, 0.08f, 0.5f, 30); note(b, 0.06f, 1318.5f, 0.16f, 0.5f, 18);
        S.uiSelect = makeSound(normalize(b, 0.45f));
        b.clear();
        note(b, 0, 990, 0.08f, 0.5f, 30); note(b, 0.06f, 660, 0.16f, 0.5f, 18);
        S.uiBack = makeSound(normalize(b, 0.4f));
    }
    S.synth = LoadAudioStream(SR, 32, 2);
    SetAudioStreamCallback(S.synth, synthCallback);
    PlayAudioStream(S.synth);
}

void Audio::unload() {
    if (!ok) return;
    gP.on = false;
    StopAudioStream(S.synth);
    UnloadAudioStream(S.synth);
    UnloadMusicStream(S.engine); UnloadMusicStream(S.engineBike); UnloadMusicStream(S.skid);
    for (auto &m : S.ai) UnloadMusicStream(m);
    S.impact.unload(); S.pop.unload(); S.horn.unload(); S.crunch.unload();
    for (Sound *s : {&S.beep, &S.go, &S.chime, &S.finalLap, &S.fanfare, &S.finish, &S.escape, &S.whoosh, &S.swish, &S.siren, &S.bustS,
                     &S.blowoff, &S.clunk, &S.glass, &S.uiMove, &S.uiSelect, &S.uiBack})
        UnloadSound(*s);
    CloseAudioDevice();
}

void Audio::uiMove() { if (ok) { SetSoundVolume(S.uiMove, 0.5f); PlaySound(S.uiMove); } }
void Audio::uiSelect() { if (ok) { SetSoundVolume(S.uiSelect, 0.6f); PlaySound(S.uiSelect); } }
void Audio::uiBack() { if (ok) { SetSoundVolume(S.uiBack, 0.55f); PlaySound(S.uiBack); } }

// ------------------------------------------------------------------ per frame
namespace {
// Sets the engine loop and the synthesised body layer for an engine at these revs.
// speedFrac: speed / top speed (the electric whine follows speed, not revs); moving: 0..1 from a standstill.
void voiceEngine(const EngineChar &E, const CarVoice &V, Music &eng, float rpm, float thr, float dip, float boost, bool nitro,
                 float speedFrac, float moving) {
    if (!E.ev) {
        float pitch = lerpf(E.lo, E.hi, rpm) * V.pitch * (nitro ? 1.06f : 1.f);
        SetMusicPitch(eng, pitch);
        SetMusicVolume(eng, clampf(E.loopVol * V.vol * (0.32f + 0.4f * thr + 0.12f * rpm) * dip, 0, 1));
    }
    float rpmNow = 900 + (E.redline - 900) * rpm;
    gP.body = E.body * V.vol * (0.5f + 0.5f * thr) * dip;
    gP.bodyHz = rpmNow / 60.f * E.pulses * V.pitch;
    gP.lope = clampf(E.lope + V.lope, 0, 0.6f) * (1 - rpm);  // a lumpy idle smooths out with revs
    gP.h2 = clampf(E.h2 + V.h2, 0, 1); gP.h3 = clampf(E.h3 + V.h3, 0, 1); gP.h4 = clampf(E.h4 + V.h4, 0, 1);
    gP.turbo = boost;
    gP.turboHz = 2200 + 4200 * boost * rpm;
    gP.ev = E.ev ? 0.25f + 0.6f * thr * moving + 0.15f * speedFrac : 0.f;
    gP.evHz = E.ev ? 140 + 1900 * speedFrac : 200.f;
}
}  // namespace

// The car-select screen: the chosen car idles, and blips the throttle twice each time a new car comes up.
void Audio::showroom(int car, float dt) {
    if (!ok) return;
    SetMasterVolume(master);
    car = std::max(0, std::min(numCars() - 1, car));
    const CarSpec &sp = CARS[car];
    const EngineChar &E = ENGINES[std::max(0, std::min(8, sp.engine))];
    Music &eng = E.bike ? S.engineBike : S.engine;
    Music &other = E.bike ? S.engine : S.engineBike;
    if (IsMusicStreamPlaying(other)) StopMusicStream(other);
    if (car != S.showCar || !S.showOn) { S.showCar = car; S.showT = 0; S.rpm = 0.1f; S.boost = 0; S.lastThr = 0; }
    S.showOn = true;
    gP.on = true;
    if (E.ev) { if (IsMusicStreamPlaying(eng)) StopMusicStream(eng); }
    else { if (!IsMusicStreamPlaying(eng)) PlayMusicStream(eng); UpdateMusicStream(eng); }
    S.showT += dt;
    // two blips: 0.25-0.6 s and 0.9-1.15 s, then idle
    float t = S.showT;
    float thr = (t > 0.25f && t < 0.6f) || (t > 0.9f && t < 1.15f) ? 1.f : 0.f;
    float target = thr > 0 ? (t < 0.6f ? 0.85f : 0.7f) : 0.08f;
    S.thr = approach(S.thr, thr, 14, dt);
    S.rpm = approach(S.rpm, target, thr > 0 ? 5.5f : 3.f, dt);
    if (E.ev) S.rpm = 0;
    if (S.lastThr > 0.5f && thr < 0.5f) {  // lifting off: turbo dump and a crackle
        if (E.turbo) { SetSoundVolume(S.blowoff, 0.4f); SetSoundPitch(S.blowoff, frand(0.95f, 1.1f)); PlaySound(S.blowoff); }
        if (E.pops) { S.popsLeft = irand(1, 2); S.popT = 0.05f; }
    }
    S.lastThr = thr;
    if (S.popsLeft > 0 && (S.popT -= dt) <= 0) { S.pop.play(frand(0.3f, 0.5f), frand(0.85f, 1.2f)); S.popsLeft--; S.popT = frand(0.06f, 0.14f); }
    S.boost = E.turbo ? approach(S.boost, S.thr * clampf(S.rpm * 1.4f - 0.2f, 0, 1), S.thr > S.boost ? 3.f : 6.f, dt) : 0.f;
    float ev = E.ev ? (thr > 0 ? 0.35f : 0.f) : 0.f;  // the electric car just hums
    voiceEngine(E, voiceOf(sp), eng, S.rpm, S.thr, 1.f, S.boost, false, ev, thr);
    gP.wind = 0; gP.nitro = 0; gP.scrape = 0;
    PauseMusicStream(S.skid);
    for (auto &m : S.ai) PauseMusicStream(m);
}

void Audio::update(const Game &g, float dt, bool active, bool paused) {
    if (!ok) return;
    SetMasterVolume(master);
    if (S.showOn && !showroomFrame) {  // left the car-select screen
        S.showOn = false;
        StopMusicStream(S.engine); StopMusicStream(S.engineBike);
        gP.on = false;
        S.showCar = -1;
    }
    showroomFrame = false;
    if (!active || paused || g.cars.empty()) { pauseLoops(); return; }
    const Car &pl = g.cars[g.focus];
    const EngineChar &E = ENGINES[std::max(0, std::min(8, pl.spec.engine))];
    Music &eng = E.bike ? S.engineBike : S.engine;
    Music &other = E.bike ? S.engine : S.engineBike;
    if (IsMusicStreamPlaying(other)) StopMusicStream(other);
    if (!S.loopsOn) {
        if (!E.ev) PlayMusicStream(eng);
        PlayMusicStream(S.skid);
        S.loopsOn = true;
        S.gear = pl.gear;
    }
    if (E.ev && IsMusicStreamPlaying(eng)) StopMusicStream(eng);
    if (!E.ev) { if (!IsMusicStreamPlaying(eng)) PlayMusicStream(eng); UpdateMusicStream(eng); }
    UpdateMusicStream(S.skid);
    gP.on = true;

    // ---- the player's engine: a gearbox drives the revs
    const CarInput &in = g.lastPlayerIn;
    float top = std::max(10.f, pl.spec.top * pl.topMul);
    float spd = fabsf(pl.fwdSpeed());
    float thrIn = g.phase == P_COUNTDOWN || g.phase == P_RACE ? in.throttle : 0.3f;
    S.thr = approach(S.thr, thrIn, 12, dt);
    // the gearbox lives in the physics (Car::physics), so a shift is heard exactly when the power cuts
    int gear = pl.gear;
    float r = pl.rpm;
    if (pl.shiftT > 0) r *= 0.94f;  // the revs sag through the shift
    if (pl.drifting) r = std::min(1.f, r + fabsf(pl.slip) * 0.3f * S.thr);          // wheelspin flares the revs
    if (g.phase == P_COUNTDOWN) r = 0.1f + 0.8f * S.thr + (S.thr > 0.95f ? 0.03f * sinf(g.t * 75) : 0.f);  // revving on the line
    if (gear != S.gear && g.phase == P_RACE) {
        bool up = gear > S.gear;
        if (!E.ev) {
            SetSoundVolume(S.clunk, 0.35f); SetSoundPitch(S.clunk, frand(0.9f, 1.1f)); PlaySound(S.clunk);
            if (up) S.dip = 0.45f;
            if (E.turbo && up && S.boost > 0.5f && chance(0.6f)) { SetSoundVolume(S.blowoff, 0.4f * S.boost); SetSoundPitch(S.blowoff, frand(0.9f, 1.15f)); PlaySound(S.blowoff); }
            if (E.pops && chance(up ? 0.3f : 0.5f)) { S.popsLeft = 1 + (up ? 0 : irand(0, 1)); S.popT = 0.05f; }
        }
        S.gear = gear;
    }
    S.rpm = approach(S.rpm, r, 14, dt);
    S.dip = approach(S.dip, 1.f, 9, dt);
    // lifting off at high revs: turbo dump and exhaust crackle
    if (S.lastThr > 0.7f && thrIn < 0.2f && S.rpm > 0.55f && g.phase == P_RACE) {
        if (E.turbo && S.boost > 0.4f) { SetSoundVolume(S.blowoff, 0.5f * S.boost); SetSoundPitch(S.blowoff, frand(0.9f, 1.1f)); PlaySound(S.blowoff); }
        if (E.pops) { S.popsLeft = irand(1, 3); S.popT = 0.04f; }
    }
    S.lastThr = thrIn;
    if (S.popsLeft > 0) {
        S.popT -= dt;
        if (S.popT <= 0) {
            S.pop.play(frand(0.35f, 0.6f), frand(0.8f, 1.25f), frand(-0.15f, 0.15f));
            S.popsLeft--;
            S.popT = frand(0.06f, 0.14f);
        }
    }
    S.boost = E.turbo ? approach(S.boost, S.thr * clampf(S.rpm * 1.4f - 0.2f, 0, 1), S.thr > S.boost ? 2.5f : 6.f, dt) : 0.f;
    voiceEngine(E, voiceOf(pl.spec), eng, S.rpm, S.thr, S.dip, S.boost, pl.nitroOn, clampf(spd / top, 0, 1.1f), clampf(spd / 4, 0, 1));

    // ---- wind, nitro, scrape, tyres
    float sp = clampf((spd - 8) / 40, 0, 1);
    gP.wind = sp * sp * 0.5f;
    gP.windCut = 250 + 1400 * sp;
    gP.nitro = pl.nitroOn ? 1.f : 0.f;
    gP.scrape = clampf(pl.scrape, 0, 1);
    bool snow = g.tr.theme == TH_SNOW;
    float sl = pl.drifting ? clampf(fabsf(pl.slip) * 2.2f, 0.25f, 1.f) : (in.brake > 0.5f && spd > 12 ? 0.5f : in.handbrake && spd > 6 ? 0.45f : 0.f);
    SetMusicVolume(S.skid, sl * (snow ? 0.22f : 0.5f));
    SetMusicPitch(S.skid, (snow ? 0.75f : 0.92f) + clampf(spd / 40, 0, 1) * 0.16f);

    // ---- nearby engines: the two closest cars, with doppler and pan
    Vector2 lisP = pl.p, lisV = pl.v;
    float lisYaw = pl.yaw;
    int best[2] = {-1, -1};
    float bd[2] = {1e9f, 1e9f};
    for (size_t i = 0; i < g.cars.size(); i++) {
        if ((int)i == g.focus) continue;
        float d = dist(g.cars[i].p, lisP);
        if (d > 70) continue;
        if (d < bd[0]) { bd[1] = bd[0]; best[1] = best[0]; bd[0] = d; best[0] = (int)i; }
        else if (d < bd[1]) { bd[1] = d; best[1] = (int)i; }
    }
    for (int k = 0; k < 2; k++) {
        Music &m = S.ai[k];
        if (best[k] < 0) { if (IsMusicStreamPlaying(m)) PauseMusicStream(m); continue; }
        const Car &c = g.cars[best[k]];
        if (!IsMusicStreamPlaying(m)) PlayMusicStream(m);
        UpdateMusicStream(m);
        Placed pc = place(lisP, lisV, lisYaw, c.p, c.v, 70);
        const EngineChar &ec = ENGINES[std::max(0, std::min(8, c.spec.engine))];
        float ctop = std::max(10.f, c.spec.top), cs = fabsf(c.fwdSpeed());
        int cg = 1;
        while (cg < ec.gears && cs > gearTop(cg, ec.gears) * ctop * 0.97f) cg++;
        float cr = clampf(cs / (gearTop(cg, ec.gears) * ctop), 0.15f, 1);
        bool civil = c.role == R_TRAFFIC;
        float pitch = (civil ? lerpf(0.55f, 1.1f, cr) : lerpf(ec.lo, ec.hi, cr)) * pc.doppler;
        float vol = pc.near * (civil ? 0.28f : 0.5f) * (ec.ev ? 0.15f : 1.f);
        SetMusicPitch(m, pitch);
        SetMusicVolume(m, vol);
        SetMusicPan(m, pc.pan);
    }

    // ---- siren: the nearest chasing cop
    int cop = -1;
    float cd = 140;
    for (size_t i = 0; i < g.cars.size(); i++) {
        const Car &c = g.cars[i];
        if (c.role != R_COP || c.patrol) continue;
        float d = dist(c.p, lisP);
        if (d < cd) { cd = d; cop = (int)i; }
    }
    if (cop >= 0) {
        Placed pc = place(lisP, lisV, lisYaw, g.cars[cop].p, g.cars[cop].v, 140);
        if (!IsSoundPlaying(S.siren)) PlaySound(S.siren);
        SetSoundVolume(S.siren, (0.1f + 0.9f * pc.near) * 0.5f);
        SetSoundPitch(S.siren, pc.doppler);
        SetSoundPan(S.siren, pc.pan);
    } else if (IsSoundPlaying(S.siren)) StopSound(S.siren);

    // ---- one-shots
    const Events &e = g.ev;
    if (e.impact > 2.5f) S.impact.play(clampf(e.impact / 14, 0.2f, 1.f), frand(0.85f, 1.15f));
    if (e.crash) {
        S.crunch.play(clampf(e.impact / 18, 0.5f, 1.f), frand(0.85f, 1.1f));
        if (e.impact > 13) { SetSoundVolume(S.glass, 0.6f); PlaySound(S.glass); }
    }
    for (auto &h : e.horns) {
        Placed pc = place(lisP, lisV, lisYaw, h, V(0, 0), 50);
        S.horn.play(0.15f + 0.55f * pc.near, frand(0.92f, 1.08f) * pc.doppler, pc.pan);
    }
    if (e.beep == 1) { SetSoundVolume(S.beep, 0.6f); PlaySound(S.beep); }
    if (e.beep == 2) { SetSoundVolume(S.go, 0.75f); PlaySound(S.go); }
    if (e.nitroStart) { SetSoundVolume(S.whoosh, 0.7f); PlaySound(S.whoosh); }
    if (e.nearMiss) {
        Placed pc = place(lisP, lisV, lisYaw, e.nearPos, V(0, 0), 20);
        SetSoundVolume(S.swish, e.nearOncoming ? 0.8f : 0.55f);
        SetSoundPitch(S.swish, e.nearOncoming ? 1.25f : 1.f);
        SetSoundPan(S.swish, pc.pan);
        PlaySound(S.swish);
    }
    if (e.lap) {
        bool final = pl.lap == g.set.laps - 1;
        Sound &s = final ? S.finalLap : S.chime;
        SetSoundVolume(s, 0.7f);
        PlaySound(s);
    }
    if (e.finishE) { Sound &s = e.win ? S.fanfare : S.finish; SetSoundVolume(s, 0.8f); PlaySound(s); }
    if (e.escapedE) { SetSoundVolume(S.escape, 0.7f); PlaySound(S.escape); }
    if (e.bustedE) PlaySound(S.bustS);
}
