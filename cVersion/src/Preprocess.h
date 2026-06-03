#pragma once

// CPU Preprocess: BGRA (CPU) -> RGB Float CHW (CPU)
// Letterbox resize to dstW x dstH (Ultralytics-style, pad value 114), also returns gain/pad.
#include <cstdint>
#include <vector>

void PreprocessBGRA_LetterboxToCHW(
    const uint8_t* bgra,
    int srcWidth,
    int srcHeight,
    int dstWidth,
    int dstHeight,
    std::vector<float>& outCHW,
    float& outGain,
    int& outPadX,
    int& outPadY);