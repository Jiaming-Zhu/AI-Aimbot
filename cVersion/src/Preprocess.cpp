#include "Preprocess.h"
#include <algorithm>
#include <opencv2/imgproc.hpp>
#include <opencv2/core.hpp>

void PreprocessBGRA_LetterboxToCHW(
    const uint8_t* bgra,
    int srcWidth,
    int srcHeight,
    int dstWidth,
    int dstHeight,
    std::vector<float>& outCHW,
    float& outGain,
    int& outPadX,
    int& outPadY)
{
    if (!bgra || srcWidth <= 0 || srcHeight <= 0 || dstWidth <= 0 || dstHeight <= 0) {
        outCHW.clear();
        outGain = 1.0f;
        outPadX = 0;
        outPadY = 0;
        return;
    }

    // Ultralytics LetterBox (center=True) equivalent:
    // r = min(dstH/srcH, dstW/srcW)
    // new_unpad = (round(srcW*r), round(srcH*r))
    // dw, dh = (dstW - new_unpadW)/2, (dstH - new_unpadH)/2
    // left = round(dw - 0.1), top = round(dh - 0.1)
    const float r = std::min((float)dstHeight / (float)srcHeight, (float)dstWidth / (float)srcWidth);
    const int newUnpadW = (int)std::lround((float)srcWidth * r);
    const int newUnpadH = (int)std::lround((float)srcHeight * r);

    float dw = (float)dstWidth - (float)newUnpadW;
    float dh = (float)dstHeight - (float)newUnpadH;
    dw /= 2.0f;
    dh /= 2.0f;

    const int left = (int)std::lround(dw - 0.1f);
    const int top  = (int)std::lround(dh - 0.1f);

    outGain = r;
    outPadX = left;
    outPadY = top;

    // Wrap source BGRA without copy
    cv::Mat srcBGRA(srcHeight, srcWidth, CV_8UC4, (void*)bgra);
    cv::Mat srcRGB;
    cv::cvtColor(srcBGRA, srcRGB, cv::COLOR_BGRA2RGB);

    // Resize to unpadded shape
    cv::Mat resized;
    cv::resize(srcRGB, resized, cv::Size(newUnpadW, newUnpadH), 0, 0, cv::INTER_LINEAR);

    // Create letterboxed RGB canvas (pad value 114)
    cv::Mat boxed(dstHeight, dstWidth, CV_8UC3, cv::Scalar(114, 114, 114));
    const int roiX = std::max(0, left);
    const int roiY = std::max(0, top);
    const int roiW = std::min(dstWidth - roiX, resized.cols);
    const int roiH = std::min(dstHeight - roiY, resized.rows);
    if (roiW > 0 && roiH > 0) {
        resized(cv::Rect(0, 0, roiW, roiH)).copyTo(boxed(cv::Rect(roiX, roiY, roiW, roiH)));
    }

    // Convert to CHW float32 normalized [0,1]
    outCHW.resize((size_t)3 * (size_t)dstWidth * (size_t)dstHeight);
    const size_t planeSize = (size_t)dstWidth * (size_t)dstHeight;

    for (int y = 0; y < dstHeight; ++y) {
        const uint8_t* row = boxed.ptr<uint8_t>(y);
        for (int x = 0; x < dstWidth; ++x) {
            const uint8_t* p = row + (size_t)x * 3; // RGB
            const float r8 = p[0] / 255.0f;
            const float g8 = p[1] / 255.0f;
            const float b8 = p[2] / 255.0f;

            const size_t dstIdx = (size_t)y * (size_t)dstWidth + (size_t)x;
            outCHW[dstIdx + 0 * planeSize] = r8;
            outCHW[dstIdx + 1 * planeSize] = g8;
            outCHW[dstIdx + 2 * planeSize] = b8;
        }
    }
}

