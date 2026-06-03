#pragma once

// Standard Library
#include <vector>
#include <string>
#include <memory>
#include <iostream>
#include <fstream>
#include <algorithm>
#include <thread>
#include <type_traits>
#include <functional>

// OpenCV
#include <opencv2/opencv.hpp>

#include "Common.h"

class Detector {
public:
    Detector(const std::string& enginePath);
    ~Detector();

    bool Initialize();

    // Run inference on a CPU BGRA frame (DXGI capture output)
    std::vector<Detection> Detect(const cv::Mat& bgraFrame);

private:
    std::string m_enginePath;
    
    // Pimpl for TRT objects to avoid including NvInfer.h in header
    void* m_logger; 
    void* m_runtime;
    void* m_engine;
    void* m_context;
    void* m_cudaStream = nullptr; // cudaStream_t (kept opaque in header)

    // Buffers
    void* m_buffers[2]; // 0: Input, 1: Output
    float* m_outputHost = nullptr; // Host buffer for output

    // Host-side staging buffers (avoid per-frame allocations)
    std::vector<float> m_inputHostCHW;          // float32 CHW
    std::vector<uint16_t> m_inputHost16;        // fp16 raw
    std::vector<uint16_t> m_outputHost16;       // fp16 raw

    // Runtime IO metadata (queried from engine)
    std::string m_inputName;
    std::string m_outputName;
    size_t m_inputCount = 0;   // number of elements
    size_t m_outputCount = 0;  // number of elements
    bool m_inputIsFP16 = true;
    bool m_outputIsFP16 = true;
    int m_outputChannels = 0;  // e.g. 6 or 84
    int m_outputAnchors = 0;   // e.g. 8400
    bool m_outputAnchorFirst = false; // YOLOv5 exports are often [1, anchors, channels]
    
    // Model parameters queried from TensorRT engine at runtime.
    int m_inputW = 640;
    int m_inputH = 640;

    std::vector<Detection> Postprocess(float* output, int srcW, int srcH, float gain, int padX, int padY);
};
