// Bink video files (.bik): the original's music (sound with an empty picture) and its movies.
// Spec: docs/formats/bink.md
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

// The pictures of a Bink file, version i (every movie of the game).
class BinkVideo {
public:
    explicit BinkVideo(std::vector<uint8_t> file);  // throws std::runtime_error: not such a file
    int width = 0, height = 0;
    float fps = 25;
    size_t pictures() const { return frames_.size() - 1; }
    bool next();  // decodes the next picture; false at the end. Throws std::runtime_error on bad data
    void rewind() { at_ = 0; }
    std::vector<uint8_t> rgba() const;  // the picture decoded last, from the top left

    struct Plane {
        int w = 0, h = 0;  // whole blocks of 8
        std::vector<uint8_t> now, before;
    };
    const Plane& plane(int i) const { return planes_[i]; }  // Y, U, V

private:
    void decode(struct BinkBits& in, Plane& p);
    std::vector<uint8_t> file_;
    std::vector<uint32_t> frames_;
    size_t at_ = 0, tracks_ = 0;
    Plane planes_[3];
};

}  // namespace obf
