#include "../Source/Engine.h"
#include <cstdio>
#include <cstdlib>

static float run(shard::Engine& e, const shard::Params& p, float sr, int blocks, float amp) {
    float peak = 0.f; int t = 0;
    std::vector<float> l(512), r(512);
    for (int b = 0; b < blocks; ++b) {
        for (int i = 0; i < 512; ++i, ++t) l[i] = r[i] = amp * std::sin(2.f * shard::kPi * 220.f * t / sr);
        e.process(l.data(), r.data(), 512, p);
        for (int i = 0; i < 512; ++i) {
            if (!std::isfinite(l[i]) || !std::isfinite(r[i])) { std::puts("FAIL: non-finite"); std::exit(1); }
            peak = std::max({peak, std::fabs(l[i]), std::fabs(r[i])});
        }
    }
    return peak;
}

int main() {
    for (float sr : {44100.f, 48000.f, 96000.f, 192000.f}) {
        shard::Engine e; e.prepare(sr);
        shard::Params d;
        const float normal = run(e, d, sr, 800, 0.5f);
        shard::Params x;
        x.grainMs = 500; x.density = 60; x.pitch = 24; x.spray = 1; x.reverse = 0.5f; x.spread = 1; x.grainMix = 1;
        x.cutoff = 20000; x.resonance = 1; x.drive = 1; x.delayMs = 2000; x.feedback = 0.95f; x.delayMix = 1;
        x.reverbSize = 1; x.reverbMix = 1; x.outputDb = 0;
        e.reset();
        const float extreme = run(e, x, sr, 1500, 1.f);
        x.pitch = -24; x.delayMs = 1; x.freeze = true;
        const float frozen = run(e, x, sr, 500, 0.f);
        e.reset();
        const float silence = run(e, d, sr, 100, 0.f);
        std::printf("sr %6.0f  default %.2f  extreme %.2f  frozen %.2f  silence %.4f\n", sr, normal, extreme, frozen, silence);
        if (normal < 0.05f || extreme > 1.f || frozen > 1.f || silence != 0.f) { std::puts("FAIL"); return 1; }
    }
    std::puts("PASS");
}
