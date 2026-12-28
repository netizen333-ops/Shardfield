#pragma once
// Shardfield sound engine: plain C++17, no framework, stereo.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace shard {

constexpr float kPi = 3.14159265358979f;

struct Params {
    // grains
    float grainMs = 120.f;   // 10..500
    float density = 12.f;    // grains per second, 1..60
    float pitch = 0.f;       // semitones, -24..24
    float spray = 0.2f;      // random start position, 0..1
    float reverse = 0.f;     // chance a grain plays backwards, 0..1
    float spread = 0.5f;     // random stereo placement, 0..1
    float grainMix = 0.7f;   // 0..1
    bool  freeze = false;    // stop recording, keep playing the buffer
    // effects
    float cutoff = 18000.f;  // Hz, 40..20000
    float resonance = 0.1f;  // 0..1
    float drive = 0.f;       // 0..1
    float delayMs = 375.f;   // 1..2000
    float feedback = 0.35f;  // 0..0.95
    float delayMix = 0.2f;   // 0..1
    float reverbSize = 0.6f; // 0..1
    float reverbMix = 0.25f; // 0..1
    float outputDb = 0.f;    // -24..12
};

// Feedback comb and allpass, the building blocks of the reverb.
struct Comb {
    std::vector<float> b; size_t i = 0; float lp = 0.f;
    float tick(float x, float fb) {
        float y = b[i];
        lp = y * 0.7f + lp * 0.3f;
        b[i] = x + lp * fb;
        i = (i + 1) % b.size();
        return y;
    }
};
struct Allpass {
    std::vector<float> b; size_t i = 0;
    float tick(float x) {
        float d = b[i];
        b[i] = x + d * 0.5f;
        i = (i + 1) % b.size();
        return d - x;
    }
};

class Engine {
public:
    void prepare(double sampleRate) {
        sr = (float) sampleRate;
        for (auto& c : cap) c.assign((size_t) (sr * 4.f), 0.f);
        for (auto& d : dly) d.assign((size_t) (sr * 2.f) + 4, 0.f);
        const int combLen[4] = {1116, 1277, 1422, 1557};
        const int apLen[2] = {556, 341};
        for (int ch = 0; ch < 2; ++ch) {
            const float scale = sr / 44100.f;
            for (int k = 0; k < 4; ++k) comb[ch][k].b.assign((size_t) ((combLen[k] + ch * 23) * scale), 0.f);
            for (int k = 0; k < 2; ++k) ap[ch][k].b.assign((size_t) ((apLen[k] + ch * 23) * scale), 0.f);
        }
        reset();
    }

    void reset() {
        for (auto& c : cap) std::fill(c.begin(), c.end(), 0.f);
        for (auto& d : dly) std::fill(d.begin(), d.end(), 0.f);
        for (auto& ch : comb) for (auto& c : ch) { std::fill(c.b.begin(), c.b.end(), 0.f); c.lp = 0.f; c.i = 0; }
        for (auto& ch : ap) for (auto& a : ch) { std::fill(a.b.begin(), a.b.end(), 0.f); a.i = 0; }
        for (auto& g : grains) g.active = false;
        ic1 = {0.f, 0.f}; ic2 = {0.f, 0.f};
        writePos = 0; dlyPos = 0; untilNext = 0.f; rng = 0x12345678u;
        smoothDelay = -1.f;
    }

    void process(float* left, float* right, int n, const Params& p) {
        if (cap[0].empty()) return;
        float* io[2] = {left, right};
        const int capLen = (int) cap[0].size();
        const int dlyLen = (int) dly[0].size();

        const float fc = std::clamp(p.cutoff, 40.f, sr * 0.45f);
        const float g = std::tan(kPi * fc / sr);
        const float k = 2.f - 1.9f * std::clamp(p.resonance, 0.f, 1.f);
        const float a1 = 1.f / (1.f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float driveGain = 1.f + p.drive * 15.f;
        const float driveNorm = 1.f / std::tanh(driveGain);
        const float targetDelay = std::clamp(p.delayMs * 0.001f * sr, 1.f, (float) dlyLen - 2.f);
        if (smoothDelay < 0.f) smoothDelay = targetDelay;
        const float fb = std::clamp(p.feedback, 0.f, 0.95f);
        const float roomFb = 0.7f + 0.27f * std::clamp(p.reverbSize, 0.f, 1.f);
        const float outGain = std::pow(10.f, p.outputDb / 20.f);
        // keeps loudness steady when many grains overlap
        const float overlap = std::max(1.f, p.density * p.grainMs * 0.001f * 0.5f);
        const float grainGain = 1.f / std::sqrt(overlap);

        for (int s = 0; s < n; ++s) {
            const float dry[2] = {io[0][s], io[1][s]};
            if (!p.freeze) {
                cap[0][writePos] = dry[0];
                cap[1][writePos] = dry[1];
                writePos = (writePos + 1) % capLen;
            }

            untilNext -= 1.f;
            if (untilNext <= 0.f) {
                spawn(p, capLen);
                untilNext += sr / std::clamp(p.density, 1.f, 60.f);
            }

            float wet[2] = {0.f, 0.f};
            for (auto& gr : grains) {
                if (!gr.active) continue;
                const float w = std::sin(kPi * (float) gr.age / (float) gr.length);
                for (int ch = 0; ch < 2; ++ch)
                    wet[ch] += read(cap[ch], gr.pos) * w * w * gr.gain[ch] * grainGain;
                gr.pos += gr.step;
                if (gr.pos >= capLen) gr.pos -= capLen;
                if (gr.pos < 0.f) gr.pos += capLen;
                if (++gr.age >= gr.length) gr.active = false;
            }

            smoothDelay += (targetDelay - smoothDelay) * 0.0005f;
            float x[2];
            for (int ch = 0; ch < 2; ++ch) {
                float v = dry[ch] + (wet[ch] - dry[ch]) * p.grainMix;
                // low-pass filter (state variable)
                const float v3 = v - ic2[ch];
                const float v1 = a1 * ic1[ch] + a2 * v3;
                const float v2 = ic2[ch] + a2 * ic1[ch] + a3 * v3;
                ic1[ch] = 2.f * v1 - ic1[ch];
                ic2[ch] = 2.f * v2 - ic2[ch];
                v = v2;
                if (p.drive > 0.f)
                    v += (std::tanh(v * driveGain) * driveNorm - v) * std::min(1.f, p.drive * 4.f);
                x[ch] = v;
            }

            float rp = (float) dlyPos - smoothDelay;
            if (rp < 0.f) rp += dlyLen;
            for (int ch = 0; ch < 2; ++ch) {
                const float echo = read(dly[ch], rp);
                dly[ch][dlyPos] = x[ch] + echo * fb;
                x[ch] += echo * p.delayMix;

                float rev = 0.f;
                for (auto& c : comb[ch]) rev += c.tick(x[ch] * 0.15f, roomFb);
                for (auto& a : ap[ch]) rev = a.tick(rev);
                io[ch][s] = limit((x[ch] + (rev - x[ch]) * p.reverbMix) * outGain);
            }
            dlyPos = (dlyPos + 1) % dlyLen;
        }
    }

private:
    struct Grain {
        bool active = false;
        float pos = 0.f, step = 1.f, gain[2] = {1.f, 1.f};
        int age = 0, length = 1;
    };

    float random() { // 0..1
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return (float) (rng >> 8) / 16777216.f;
    }

    // transparent below 0.8, then bends smoothly and never exceeds 1
    static float limit(float v) {
        const float m = std::fabs(v);
        if (m <= 0.8f) return v;
        return std::copysign(0.8f + 0.2f * std::tanh((m - 0.8f) * 5.f), v);
    }

    static float read(const std::vector<float>& b, float pos) {
        const size_t i = (size_t) pos;
        const float f = pos - (float) i;
        const float a = b[i % b.size()], c = b[(i + 1) % b.size()];
        return a + (c - a) * f;
    }

    void spawn(const Params& p, int capLen) {
        for (auto& g : grains) {
            if (g.active) continue;
            g.length = std::max(16, (int) (std::clamp(p.grainMs, 10.f, 500.f) * 0.001f * sr));
            const float ratio = std::pow(2.f, std::clamp(p.pitch, -24.f, 24.f) / 12.f);
            const bool rev = random() < p.reverse;
            g.step = rev ? -ratio : ratio;
            // start far enough back that the grain never crosses the record head
            float back = rev ? 64.f : std::max(64.f, (ratio - 1.f) * g.length + 64.f);
            back += random() * p.spray * sr * 2.f;
            back = std::min(back, (float) capLen - g.length * (ratio + 1.f) - 8.f);
            g.pos = (float) writePos - back;
            while (g.pos < 0.f) g.pos += capLen;
            const float pan = (random() * 2.f - 1.f) * p.spread;
            g.gain[0] = std::min(1.f, 1.f - pan);
            g.gain[1] = std::min(1.f, 1.f + pan);
            g.age = 0;
            g.active = true;
            return;
        }
    }

    float sr = 44100.f;
    std::array<std::vector<float>, 2> cap, dly;
    std::array<Grain, 48> grains;
    Comb comb[2][4];
    Allpass ap[2][2];
    std::array<float, 2> ic1{}, ic2{};
    int writePos = 0, dlyPos = 0;
    float untilNext = 0.f, smoothDelay = -1.f;
    uint32_t rng = 0x12345678u;
};

} // namespace shard
