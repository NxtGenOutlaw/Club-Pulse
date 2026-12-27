#pragma once
// Finds the kick drum in sound: keep only the bass, follow how loud it is, and call a sudden jump a beat.
// No game or Windows calls in here, so test/beats.cpp can feed it made-up songs.
#include <algorithm>
#include <cmath>
#include <cstdlib>
class Beat {
public:
    static constexpr int RATE = 48000, STEP = 240;  // 5 ms at a time
    float force = 0;       // how hard to vibrate now, 0 to 1
    float bass = 0;        // how loud the bass is now
    int beats = 0;         // so far
    float sensitivity = 1; // 0.5 only the clearest beats, 2 nearly any bass note

    int early = 0;         // in 5 ms steps: with a steady tempo, feel the beat this much before it is heard (slow controllers)
    int tempo() const { return period_ ? 60 * RATE / STEP / period_ : 0; }  // beats a minute, 0 when it isn't steady

    // One sample, both ears mixed. True every 5 ms, when FORCE is new.
    bool feed(float x) {
        const float low = lp2_.run(lp1_.run(hp_.run(x)));
        all_ = std::max(std::fabs(x), all_ * FALL);
        env_ = std::max(std::fabs(low), env_ * FALL);  // so that the wave's own swing isn't seen as jumps
        if (++n_ < STEP) return false;
        n_ = 0; now_++;
        step();
        return true;
    }

private:
    struct Filter {  // a standard second-order one
        float b0, b1, b2, a1, a2, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        Filter(float hz, bool high) {
            const float w = 6.2831853f * hz / RATE, c = std::cos(w), a = std::sin(w) / 1.41421356f, k = 1 / (1 + a);
            const float edge = high ? 1 + c : 1 - c;
            b0 = b2 = edge / 2 * k; b1 = (high ? -edge : edge) * k; a1 = -2 * c * k; a2 = (1 - a) * k;
        }
        float run(float x) {
            const float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            return y;
        }
    };
    static constexpr float FALL = 0.99930f;        // of the follower, per sample: to a third in 30 ms
    static constexpr float QUIET = 0.0015f;        // below this there is no music worth feeling
    static constexpr int GAP = 36;                 // no two beats within 180 ms
    Filter hp_{35, true}, lp1_{110, false}, lp2_{110, false};
    float env_ = 0, all_ = 0, past_[12] = {}, loud_ = 0, top_ = 0;
    int n_ = 0, now_ = 0, last_ = -1000, pulse_ = -1000, gaps_[6] = {}, period_ = 0;
    float hard_ = 1;
    bool ready_ = true, early_ = false;

    void learn(int gap) {  // steady when four of the last six gaps are alike
        for (int i = 5; i > 0; i--) gaps_[i] = gaps_[i - 1];
        gaps_[0] = gap;
        period_ = 0;
        for (const int g : gaps_) {
            int like = 0, sum = 0;
            for (const int o : gaps_) if (std::abs(o - g) <= 5) { like++; sum += o; }
            if (g >= GAP && g < 300 && like >= 4) { period_ = (sum + like / 2) / like; return; }
        }
    }

    void step() {
        bass = env_;
        loud_ = std::max(env_, loud_ * 0.9988f);   // the loudest lately: falls to a third in about 5 s, so any volume works
        float before = 0;                          // the loudest from 60 to 10 ms ago: a real kick beats that, two bass notes mixing don't
        for (int i = 1; i < 12; i++) before = std::max(before, past_[i]);
        for (int i = 11; i > 0; i--) past_[i] = past_[i - 1];
        past_[0] = env_;
        if (!ready_ && env_ < top_ * 0.75f) ready_ = true;  // it has to die down first
        const float jump = 1 + 0.30f / sensitivity, level = std::min(0.70f, 0.50f / sensitivity);
        if (ready_ && now_ - last_ >= GAP && env_ > QUIET && env_ > all_ * 0.2f && env_ > loud_ * level && env_ > before * jump) {
            learn(now_ - last_);
            last_ = now_; beats++; ready_ = false; top_ = 0;
            if (now_ - pulse_ > early + 12) pulse_ = now_;  // else it was felt already
            early_ = false;
        }
        if (early > 0 && period_ && !early_ && now_ == last_ + period_ - early) { pulse_ = now_; early_ = true; }  // once: if the beat then doesn't come, it stops
        if (now_ - last_ < 12) { top_ = std::max(top_, env_); if (now_ - last_ == 11) hard_ = std::min(1.f, top_ / loud_); }
        const int age = now_ - pulse_;
        const float hit = age < 8 ? 0.45f + 0.55f * (early_ ? hard_ : std::min(1.f, top_ / loud_)) : 0;
        force = std::max(hit, force * 0.90f);      // a short thump that fades in about 100 ms
        if (force < 0.05f) force = 0;
    }
};
