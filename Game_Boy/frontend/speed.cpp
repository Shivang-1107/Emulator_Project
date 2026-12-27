#include "speed.h"
#include <cmath>

double PlaybackRate::measure(int requested, Clock::time_point now) {
    constexpr double frame = 70224.0 / 4194304;
    double elapsed = std::chrono::duration<double>(now-last).count();
    last = now;
    if (target != requested || elapsed > 0.1) {
        target = requested;
        seconds = frame / requested;
    } else {
        seconds += 0.12 * (std::clamp(elapsed, 0.0, frame) - seconds);
    }
    return std::min(double(requested), frame / std::max(seconds, frame / requested));
}

void Tempo::reset() {
    input.clear();
    previous = false;
    accelerated = played = blend = false;
    position = 0;
}

int Tempo::match(int center) const {
    int best = center;
    double score = -2;
    auto compare = [&](int start) {
        double dot = 0, energy = 1;
        for (int i=0; i<overlap; i+=4) {
            for (int c=0; c<2; c++) {
                double a = tail[2*i+c], b = input[2*(start+i)+c];
                dot += a*b;
                energy += a*a + b*b;
            }
        }
        double similarity = 2*dot/energy - 0.01*std::abs(start-center)/radius;
        if (similarity > score) {
            score = similarity;
            best = start;
        }
    };
    for (int i=center-radius; i<=center+radius; i+=4) compare(i);
    int coarse = best;
    for (int i=std::max(center-radius,coarse-3); i<=std::min(center+radius,coarse+3); ++i) compare(i);
    return best;
}

const std::vector<int16_t>& Tempo::process(const Samples& samples, double speed) {
    if (samples.empty()) return samples;
    if ((speed > 1) != accelerated) {
        input.clear();
        previous = false;
        position = 0;
        blend = played;
        accelerated = speed > 1;
    }
    if (!accelerated && !blend) {
        last[0] = samples[samples.size()-2];
        last[1] = samples.back();
        played = true;
        return samples;
    }
    if (!accelerated) output = samples;
    else compress(samples,speed);
    if (!output.empty()) {
        if (blend) {
            int count = std::min(96,int(output.size()/2));
            for (int i=0; i<count; ++i) for (int c=0; c<2; ++c) {
                auto& sample = output[2*i+c];
                sample = static_cast<int16_t>((last[c]*(count-i)+sample*i)/count);
            }
            blend = false;
        }
        last[0] = output[output.size()-2];
        last[1] = output.back();
        played = true;
    }
    return output;
}

void Tempo::compress(const Samples& samples, double speed) {
    input.insert(input.end(),samples.begin(),samples.end());
    output.clear();
    while (int(input.size()/2) >= int(position) + hop + overlap + (previous ? radius : 0)) {
        int start = previous ? match(int(position)) : 0;
        auto block = input.begin() + 2*start;
        for (int i=0; i<overlap; ++i) {
            for (int c=0; c<2; ++c) {
                int index = 2*i+c;
                int sample = block[index];
                if (previous) sample = (tail[index]*(overlap-i) + sample*i)/overlap;
                output.push_back(static_cast<int16_t>(sample));
            }
        }
        output.insert(output.end(),block+2*overlap,block+2*hop);
        std::copy_n(block+2*hop,2*overlap,tail.begin());
        previous = true;
        position += hop * std::clamp(speed,1.0,4.0);
    }
    int discard = std::clamp(int(position)-radius,0,int(input.size()/2));
    input.erase(input.begin(),input.begin()+2*discard);
    position -= discard;
}
