// The sound of a Bink video: the original's music is Bink files with an empty picture. Spec: docs/formats/sound.md#music
#pragma once
#include <complex>
#include <cstdint>
#include <vector>

namespace obf {

class BinkAudio {
public:
    explicit BinkAudio(std::vector<uint8_t> file);  // throws std::runtime_error: not Bink, or without sound
    int rate = 0, channels = 1;
    bool next(std::vector<float>& out);  // adds the next picture's sound, interleaved, -1 .. 1; false at the end
    void rewind();

private:
    void block(struct BinkBits& in, std::vector<float>& out);
    std::vector<uint8_t> file_;
    std::vector<uint32_t> frames_;  // offsets, and the end
    size_t at_ = 0, tracks_ = 0;
    bool cosine_ = false, first_ = true;
    int length_ = 0, overlap_ = 0, lanes_ = 1;  // samples a block, those shared with the next, coded channels
    float scale_ = 1;
    std::vector<int> bands_;
    std::vector<float> steps_, tail_;  // quantiser steps; the last block's end, faded into the next
    std::vector<std::complex<float>> turn_;
};

}  // namespace obf
