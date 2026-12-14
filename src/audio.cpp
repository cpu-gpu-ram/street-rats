#include "audio.hpp"

static const int SR = 44100;

// float samples -1..1 -> a raylib Sound
static Sound makeSound(const std::vector<float> &s) {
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

static std::vector<float> tone(float hz, float dur, float vol) {
    std::vector<float> s((size_t)(dur * SR));
    for (size_t i = 0; i < s.size(); i++) {
        float t = i / (float)SR, env = std::min(1.f, t * 200) * std::min(1.f, (dur - t) * 30);
        s[i] = (sinf(2 * PI * hz * t) * 0.7f + (fmodf(hz * t, 1.f) < 0.5f ? 0.15f : -0.15f)) * vol * env;
    }
    return s;
}

void Audio::load() {
    InitAudioDevice();
    ok = IsAudioDeviceReady();
    if (!ok) return;
    engine = LoadMusicStream(assetPath("audio/engine.ogg").c_str());
    engineBike = LoadMusicStream(assetPath("audio/engine-motorcycle.ogg").c_str());
    skid = LoadMusicStream(assetPath("audio/skid.ogg").c_str());
    impact = LoadSound(assetPath("audio/impact.ogg").c_str());
    for (auto &a : impactAlias) a = LoadSoundAlias(impact);
    beep = makeSound(tone(660, 0.16f, 0.5f));
    go = makeSound(tone(990, 0.45f, 0.55f));
    chime = makeSound([] {
        auto a = tone(880, 0.12f, 0.4f), b = tone(1320, 0.25f, 0.4f);
        a.insert(a.end(), b.begin(), b.end());
        return a;
    }());
    // nitro: filtered noise sweeping down
    {
        std::vector<float> s((size_t)(0.7f * SR));
        float lp = 0, seed = 1;
        for (size_t i = 0; i < s.size(); i++) {
            float t = i / (float)SR;
            seed = fmodf(seed * 16807.f, 2147483647.f);
            float n = seed / 1073741823.5f - 1;
            float k = 0.25f * expf(-t * 3);
            lp += (n - lp) * k;
            s[i] = lp * 2.2f * std::min(1.f, t * 30) * expf(-t * 2.2f);
        }
        whoosh = makeSound(s);
    }
    // siren: a two-second wail, 650 Hz up to 1250 Hz and back
    {
        std::vector<float> s((size_t)(2.f * SR));
        float ph = 0;
        for (size_t i = 0; i < s.size(); i++) {
            float t = i / (float)SR;
            float hz = 950 - 300 * cosf(2 * PI * t / 2.f);
            ph += hz / SR;
            float sq = fmodf(ph, 1.f) < 0.5f ? 1.f : -1.f;
            s[i] = (sinf(2 * PI * ph) * 0.6f + sq * 0.12f) * 0.45f;
        }
        siren = makeSound(s);
    }
    // busted: a falling buzz
    {
        std::vector<float> s((size_t)(1.1f * SR));
        float ph = 0;
        for (size_t i = 0; i < s.size(); i++) {
            float t = i / (float)SR;
            ph += (220 - 120 * t) / SR;
            s[i] = (fmodf(ph, 1.f) < 0.5f ? 0.4f : -0.4f) * std::min(1.f, (1.1f - t) * 4);
        }
        bustS = makeSound(s);
    }
    engine.looping = engineBike.looping = skid.looping = true;
}

void Audio::unload() {
    if (!ok) return;
    UnloadMusicStream(engine); UnloadMusicStream(engineBike); UnloadMusicStream(skid);
    for (auto &a : impactAlias) UnloadSoundAlias(a);
    UnloadSound(impact); UnloadSound(beep); UnloadSound(go); UnloadSound(whoosh); UnloadSound(siren);
    UnloadSound(chime); UnloadSound(bustS);
    CloseAudioDevice();
}

void Audio::click() {
    if (!ok) return;
    SetSoundVolume(beep, 0.35f * master);
    SetSoundPitch(beep, 1.5f);
    PlaySound(beep);
}

void Audio::update(const Game &g, float dt, bool active, bool paused) {
    if (!ok) return;
    (void)dt;
    SetMasterVolume(master);
    const Car &pl = g.cars.empty() ? Car() : g.cars[0];
    Music &eng = pl.spec.model == M_BIKE ? engineBike : engine;
    Music &other = pl.spec.model == M_BIKE ? engine : engineBike;
    if (IsMusicStreamPlaying(other)) StopMusicStream(other);

    if (!active || paused) {
        if (IsMusicStreamPlaying(eng)) PauseMusicStream(eng);
        if (IsMusicStreamPlaying(skid)) PauseMusicStream(skid);
        if (IsSoundPlaying(siren)) StopSound(siren);
        return;
    }
    if (!IsMusicStreamPlaying(eng)) PlayMusicStream(eng);
    if (!IsMusicStreamPlaying(skid)) PlayMusicStream(skid);
    UpdateMusicStream(eng);
    UpdateMusicStream(skid);

    // engine: fake gearbox, so the pitch climbs and drops through six gears
    static const float gears[7] = {0, 7, 13, 18.5f, 23.5f, 28.5f, 40};
    float spd = fabsf(pl.fwdSpeed());
    int gi = 0;
    while (gi < 5 && spd > gears[gi + 1]) gi++;
    float rpm = clampf((spd - gears[gi]) / (gears[gi + 1] - gears[gi]), 0, 1);
    float revving = g.phase == P_COUNTDOWN ? g.lastPlayerIn.throttle : 0.f;
    float pitch = 0.7f + rpm * 0.75f + gi * 0.06f + revving * 0.6f + (pl.nitroOn ? 0.15f : 0.f);
    SetMusicPitch(eng, pitch);
    SetMusicVolume(eng, 0.35f + 0.3f * std::max(g.lastPlayerIn.throttle, revving));

    float sl = pl.drifting ? clampf(fabsf(pl.slip) * 2.2f, 0.25f, 1.f) : (g.lastPlayerIn.brake > 0.5f && spd > 12 ? 0.5f : 0.f);
    SetMusicVolume(skid, sl * 0.55f);

    // siren loudness follows the nearest chasing cop
    float near = 1e9f;
    for (auto &c : g.cars) if (c.role == R_COP && !c.patrol) near = std::min(near, dist(c.p, pl.p));
    if (near < 120) {
        if (!IsSoundPlaying(siren)) PlaySound(siren);
        SetSoundVolume(siren, clampf(1 - near / 120, 0.1f, 1.f) * 0.5f);
    } else if (IsSoundPlaying(siren)) StopSound(siren);

    const Events &e = g.ev;
    if (e.impact > 2.5f) {
        Sound &s = impactAlias[nextImpact++ % 3];
        SetSoundVolume(s, clampf(e.impact / 14, 0.2f, 1.f));
        SetSoundPitch(s, frand(0.85f, 1.15f));
        PlaySound(s);
    }
    if (e.beep == 1) { SetSoundVolume(beep, 0.6f); SetSoundPitch(beep, 1); PlaySound(beep); }
    if (e.beep == 2) PlaySound(go);
    if (e.nitroStart) { SetSoundVolume(whoosh, 0.8f); PlaySound(whoosh); }
    if (e.nearMiss) { SetSoundVolume(whoosh, 0.5f); PlaySound(whoosh); }
    if (e.lap || e.escapedE) PlaySound(chime);
    if (e.bustedE) PlaySound(bustS);
}
