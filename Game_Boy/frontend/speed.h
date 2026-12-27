#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <vector>

struct SpeedControl {
    static constexpr std::array<int,3> choices{2,3,4};
    int target = 2;
    bool toggle = false, active = false;

    void key(bool down) {
        if (!toggle) active = down;
        else if (down) active = !active;
    }
    int speed() const { return active ? target : 1; }
};

class Tempo {
    using Samples = std::vector<int16_t>;
    static constexpr int hop = 640, overlap = 320, radius = 320;
    Samples input, output;
    std::array<int16_t, 2*overlap> tail{};
    double position = 0;
    bool previous = false;
    int last[2]{};
    bool accelerated = false, played = false, blend = false;
    int match(int center) const;
    void compress(const Samples& samples, double speed);
public:
    void reset();
    const Samples& process(const Samples& samples, double speed);
};

class PlaybackRate {
    using Clock = std::chrono::steady_clock;
    Clock::time_point last{};
    double seconds = 0;
    int target = 1;
public:
    void reset() { target = 1; }
    double measure(int requested, Clock::time_point now = Clock::now());
};
