#include "Detector.h"
#include "Preprocess.h"
#include "Config.h"

#include <cuda_runtime.h>
#include <NvInfer.h>
#include <chrono>
#include <cmath>
#include <numeric>

static size_t TrtDataTypeSize(nvinfer1::DataType t) {
    switch (t) {
        case nvinfer1::DataType::kFLOAT: return 4;
        case nvinfer1::DataType::kHALF:  return 2;
        case nvinfer1::DataType::kINT8:  return 1;
        case nvinfer1::DataType::kINT32: return 4;
        case nvinfer1::DataType::kBOOL:  return 1;
        default: return 0;
    }
}

static size_t DimsVolume(const nvinfer1::Dims& d) {
    size_t v = 1;
    for (int i = 0; i < d.nbDims; ++i) {
        v *= static_cast<size_t>(d.d[i]);
    }
    return v;
}

static const char* DataTypeName(nvinfer1::DataType t) {
    switch (t) {
        case nvinfer1::DataType::kFLOAT: return "FP32";
        case nvinfer1::DataType::kHALF:  return "FP16";
        case nvinfer1::DataType::kINT8:  return "INT8";
        case nvinfer1::DataType::kINT32: return "INT32";
        case nvinfer1::DataType::kBOOL:  return "BOOL";
        default: return "UNKNOWN";
    }
}

static inline float Sigmoid(float x) {
    return 1.0f / (1.0f + std::exp(-x));
}

struct BoxF {
    float x1, y1, x2, y2;
};

static inline float IoU(const BoxF& a, const BoxF& b) {
    const float interX1 = std::max(a.x1, b.x1);
    const float interY1 = std::max(a.y1, b.y1);
    const float interX2 = std::min(a.x2, b.x2);
    const float interY2 = std::min(a.y2, b.y2);
    const float iw = std::max(0.0f, interX2 - interX1);
    const float ih = std::max(0.0f, interY2 - interY1);
    const float inter = iw * ih;
    const float areaA = std::max(0.0f, a.x2 - a.x1) * std::max(0.0f, a.y2 - a.y1);
    const float areaB = std::max(0.0f, b.x2 - b.x1) * std::max(0.0f, b.y2 - b.y1);
    const float uni = areaA + areaB - inter;
    if (uni <= 0.0f) return 0.0f;
    return inter / uni;
}

// Logger for TensorRT (kept in .cpp to avoid header pollution)
class Logger final : public nvinfer1::ILogger {
public:
    void log(Severity severity, const char* msg) noexcept override {
        if (severity <= Severity::kWARNING) {
            std::cout << "[TRT] " << msg << std::endl;
        }
    }
};

Detector::Detector(const std::string& enginePath) : m_enginePath(enginePath) {
    m_logger = new Logger();
    m_buffers[0] = nullptr;
    m_buffers[1] = nullptr;
    m_cudaStream = nullptr;
}

Detector::~Detector() {
    if (m_cudaStream) {
        cudaStreamDestroy((cudaStream_t)m_cudaStream);
        m_cudaStream = nullptr;
    }

    if (m_buffers[0]) cudaFree(m_buffers[0]);
    if (m_buffers[1]) cudaFree(m_buffers[1]);

    delete[] m_outputHost;
    m_outputHost = nullptr;

    // Cleanup TRT objects
    // TensorRT 10+ uses C++ destructors (no destroy()).
    if (m_context) delete (nvinfer1::IExecutionContext*)m_context;
    if (m_engine) delete (nvinfer1::ICudaEngine*)m_engine;
    if (m_runtime) delete (nvinfer1::IRuntime*)m_runtime;
    delete (Logger*)m_logger;
}

bool Detector::Initialize() {
    // Print CUDA device info (helps diagnose cutensor/arch issues)
    int dev = 0;
    cudaGetDevice(&dev);
    cudaDeviceProp prop{};
    if (cudaGetDeviceProperties(&prop, dev) == cudaSuccess) {
        std::cout << "[CUDA] Device: " << prop.name
                  << " CC " << prop.major << "." << prop.minor
                  << " VRAM " << (prop.totalGlobalMem / (1024 * 1024)) << "MB"
                  << std::endl;
    }

    // 1) Load engine bytes
    std::ifstream file(m_enginePath, std::ios::binary);
    if (!file.good()) {
        std::cerr << "Failed to open engine: " << m_enginePath << std::endl;
        return false;
    }

    file.seekg(0, file.end);
    const size_t size = static_cast<size_t>(file.tellg());
    file.seekg(0, file.beg);

    std::vector<char> trtModelStream(size);
    file.read(trtModelStream.data(), size);

    // 2) Create runtime/engine/context
    auto* logger = (Logger*)m_logger;
    nvinfer1::IRuntime* runtime = nvinfer1::createInferRuntime(*logger);
    if (!runtime) return false;

    nvinfer1::ICudaEngine* engine = runtime->deserializeCudaEngine(trtModelStream.data(), size);
    if (!engine) return false;

    nvinfer1::IExecutionContext* context = engine->createExecutionContext();
    if (!context) return false;

    m_runtime = runtime;
    m_engine = engine;
    m_context = context;

    // 3) Discover input/output tensor names safely (do NOT assume IO index order)
    const int nbIO = engine->getNbIOTensors();
    for (int i = 0; i < nbIO; ++i) {
        const char* name = engine->getIOTensorName(i);
        const auto mode = engine->getTensorIOMode(name);
        if (mode == nvinfer1::TensorIOMode::kINPUT) m_inputName = name;
        if (mode == nvinfer1::TensorIOMode::kOUTPUT) m_outputName = name;
    }
    if (m_inputName.empty() || m_outputName.empty()) {
        std::cerr << "Failed to find input/output tensor names. nbIO=" << nbIO << std::endl;
        for (int i = 0; i < nbIO; ++i) {
            std::cerr << "  IO[" << i << "] name=" << engine->getIOTensorName(i) << std::endl;
        }
        return false;
    }

    // 4) Set input shape (in case engine is dynamic)
    nvinfer1::Dims inputDims = engine->getTensorShape(m_inputName.c_str());
    // If any dim is -1, set it explicitly to NCHW = [1,3,INPUT_H,INPUT_W]
    bool dynamic = false;
    for (int i = 0; i < inputDims.nbDims; ++i) {
        if (inputDims.d[i] < 0) dynamic = true;
    }
    if (dynamic) {
        nvinfer1::Dims4 fixed{1, 3, m_inputH, m_inputW};
        if (!context->setInputShape(m_inputName.c_str(), fixed)) {
            std::cerr << "Failed to set input shape for " << m_inputName << std::endl;
            return false;
        }
        inputDims = fixed;
    }

    if (inputDims.nbDims == 4) {
        m_inputH = inputDims.d[2];
        m_inputW = inputDims.d[3];
    } else if (inputDims.nbDims == 3) {
        m_inputH = inputDims.d[1];
        m_inputW = inputDims.d[2];
    }
    if (m_inputW <= 0 || m_inputH <= 0) {
        std::cerr << "Invalid input dimensions: " << m_inputW << "x" << m_inputH << std::endl;
        return false;
    }

    const nvinfer1::Dims outputDims = engine->getTensorShape(m_outputName.c_str());
    const auto inputType = engine->getTensorDataType(m_inputName.c_str());
    const auto outputType = engine->getTensorDataType(m_outputName.c_str());

    m_inputIsFP16 = (inputType == nvinfer1::DataType::kHALF);
    m_outputIsFP16 = (outputType == nvinfer1::DataType::kHALF);

    m_inputCount = DimsVolume(inputDims);
    m_outputCount = DimsVolume(outputDims);

    // Support both common YOLO layouts:
    // - [1, channels, anchors] (YOLOv8/v11 exports)
    // - [1, anchors, channels] (many YOLOv5 exports)
    if (outputDims.nbDims >= 3) {
        const int d1 = outputDims.d[1];
        const int d2 = outputDims.d[2];
        if (d2 > 0 && d2 <= 256 && d1 > d2) {
            m_outputAnchorFirst = true;
            m_outputAnchors = d1;
            m_outputChannels = d2;
        } else {
            m_outputAnchorFirst = false;
            m_outputChannels = d1;
            m_outputAnchors = d2;
        }
    } else if (outputDims.nbDims == 2) {
        const int d0 = outputDims.d[0];
        const int d1 = outputDims.d[1];
        if (d1 > 0 && d1 <= 256 && d0 > d1) {
            m_outputAnchorFirst = true;
            m_outputAnchors = d0;
            m_outputChannels = d1;
        } else {
            m_outputAnchorFirst = false;
            m_outputChannels = d0;
            m_outputAnchors = d1;
        }
    } else {
        m_outputChannels = 0;
        m_outputAnchors = 0;
    }

    std::cout << "[TRT] Input : " << m_inputName << " type=" << DataTypeName(inputType)
              << " dims=" << inputDims.nbDims << " [";
    for (int i = 0; i < inputDims.nbDims; ++i) {
        std::cout << inputDims.d[i] << (i + 1 == inputDims.nbDims ? "" : ",");
    }
    std::cout << "] elems=" << m_inputCount << std::endl;

    std::cout << "[TRT] Output: " << m_outputName << " type=" << DataTypeName(outputType)
              << " dims=" << outputDims.nbDims << " [";
    for (int i = 0; i < outputDims.nbDims; ++i) {
        std::cout << outputDims.d[i] << (i + 1 == outputDims.nbDims ? "" : ",");
    }
    std::cout << "] elems=" << m_outputCount
              << " layout=" << (m_outputAnchorFirst ? "anchors,channels" : "channels,anchors")
              << std::endl;

    // 5) Allocate device buffers based on real dtype/shape
    const size_t inputSizeBytes = m_inputCount * TrtDataTypeSize(inputType);
    const size_t outputSizeBytes = m_outputCount * TrtDataTypeSize(outputType);
    if (inputSizeBytes == 0 || outputSizeBytes == 0) {
        std::cerr << "Invalid IO byte sizes: input=" << inputSizeBytes << " output=" << outputSizeBytes << std::endl;
        return false;
    }
    if (cudaMalloc(&m_buffers[0], inputSizeBytes) != cudaSuccess) return false;
    if (cudaMalloc(&m_buffers[1], outputSizeBytes) != cudaSuccess) return false;

    // 5.5) Create a non-default stream (avoids TRT default-stream warning)
    cudaStream_t stream{};
    if (cudaStreamCreateWithFlags(&stream, cudaStreamNonBlocking) != cudaSuccess) {
        std::cerr << "[CUDA] Failed to create stream; falling back to default stream." << std::endl;
        m_cudaStream = nullptr;
    } else {
        m_cudaStream = (void*)stream;
    }

    // 6) Bind tensor addresses
    context->setTensorAddress(m_inputName.c_str(), m_buffers[0]);
    context->setTensorAddress(m_outputName.c_str(), m_buffers[1]);

    // We always postprocess on FP32 host
    m_outputHost = new float[m_outputCount];
    m_inputHostCHW.reserve(static_cast<size_t>(3) * (size_t)m_inputW * (size_t)m_inputH);
    m_inputHost16.resize(m_inputCount);   // reused only when input is FP16
    m_outputHost16.resize(m_outputCount); // reused only when output is FP16

    return true;
}

std::vector<Detection> Detector::Detect(const cv::Mat& bgraFrame) {
    if (bgraFrame.empty() || bgraFrame.type() != CV_8UC4) {
        return {};
    }

    cudaStream_t stream = m_cudaStream ? (cudaStream_t)m_cudaStream : (cudaStream_t)0;

    // 1) CPU preprocess: Ultralytics-style letterbox -> CHW float32
    float gain = 1.0f;
    int padX = 0;
    int padY = 0;
    PreprocessBGRA_LetterboxToCHW(
        bgraFrame.ptr<uint8_t>(),
        bgraFrame.cols,
        bgraFrame.rows,
        m_inputW,
        m_inputH,
        m_inputHostCHW,
        gain,
        padX,
        padY);

    // 2) H2D input (match engine dtype)
    if (m_inputIsFP16) {
        cv::Mat input32(1, (int)m_inputCount, CV_32F, m_inputHostCHW.data());
        cv::Mat input16;
        input32.convertTo(input16, CV_16F);
        memcpy(m_inputHost16.data(), input16.data, m_inputCount * sizeof(uint16_t));
        cudaError_t e = cudaMemcpyAsync(m_buffers[0], m_inputHost16.data(), m_inputCount * sizeof(uint16_t), cudaMemcpyHostToDevice, stream);
        if (e != cudaSuccess) {
            std::cerr << "[CUDA] H2D memcpyAsync(fp16) failed: " << cudaGetErrorString(e) << std::endl;
            // Fallback to sync copy on default stream
            e = cudaMemcpy(m_buffers[0], m_inputHost16.data(), m_inputCount * sizeof(uint16_t), cudaMemcpyHostToDevice);
            if (e != cudaSuccess) {
                std::cerr << "[CUDA] H2D memcpy(fp16) fallback failed: " << cudaGetErrorString(e) << std::endl;
                return {};
            }
            stream = 0;
        }
    } else {
        cudaError_t e = cudaMemcpyAsync(m_buffers[0], m_inputHostCHW.data(), m_inputCount * sizeof(float), cudaMemcpyHostToDevice, stream);
        if (e != cudaSuccess) {
            std::cerr << "[CUDA] H2D memcpyAsync(fp32) failed: " << cudaGetErrorString(e) << std::endl;
            // Fallback to sync copy on default stream
            e = cudaMemcpy(m_buffers[0], m_inputHostCHW.data(), m_inputCount * sizeof(float), cudaMemcpyHostToDevice);
            if (e != cudaSuccess) {
                std::cerr << "[CUDA] H2D memcpy(fp32) fallback failed: " << cudaGetErrorString(e) << std::endl;
                return {};
            }
            stream = 0;
        }
    }

    // 4) Inference
    nvinfer1::IExecutionContext* context = (nvinfer1::IExecutionContext*)m_context;
    const bool ok = context->enqueueV3(stream);
    if (!ok) {
        std::cerr << "[TRT] enqueueV3 failed. ok=false" << std::endl;
        return {};
    }
    // Catch launch/config errors early (async execution errors surface at stream sync below)
    {
        const cudaError_t pe = cudaPeekAtLastError();
        if (pe != cudaSuccess) {
            std::cerr << "[CUDA] After enqueueV3 peek error: " << cudaGetErrorString(pe) << std::endl;
        }
    }

    // 5) D2H output and convert to fp32 for postprocess
    if (m_outputIsFP16) {
        cudaError_t e = cudaMemcpyAsync(m_outputHost16.data(), m_buffers[1], m_outputCount * sizeof(uint16_t), cudaMemcpyDeviceToHost, stream);
        if (e != cudaSuccess) {
            std::cerr << "[CUDA] D2H memcpyAsync(fp16) failed: " << cudaGetErrorString(e) << std::endl;
            e = cudaMemcpy(m_outputHost16.data(), m_buffers[1], m_outputCount * sizeof(uint16_t), cudaMemcpyDeviceToHost);
            if (e != cudaSuccess) {
                std::cerr << "[CUDA] D2H memcpy(fp16) fallback failed: " << cudaGetErrorString(e) << std::endl;
                return {};
            }
            stream = 0;
        } else {
            e = cudaStreamSynchronize(stream);
            if (e != cudaSuccess) {
                std::cerr << "[CUDA] Stream sync failed (fp16 path): " << cudaGetErrorString(e) << std::endl;
                return {};
            }
        }
        cv::Mat outputMat16(1, (int)m_outputCount, CV_16F, m_outputHost16.data());
        cv::Mat outputMat32;
        outputMat16.convertTo(outputMat32, CV_32F);
        memcpy(m_outputHost, outputMat32.data, m_outputCount * sizeof(float));
    } else {
        cudaError_t e = cudaMemcpyAsync(m_outputHost, m_buffers[1], m_outputCount * sizeof(float), cudaMemcpyDeviceToHost, stream);
        if (e != cudaSuccess) {
            std::cerr << "[CUDA] D2H memcpyAsync(fp32) failed: " << cudaGetErrorString(e) << std::endl;
            e = cudaMemcpy(m_outputHost, m_buffers[1], m_outputCount * sizeof(float), cudaMemcpyDeviceToHost);
            if (e != cudaSuccess) {
                std::cerr << "[CUDA] D2H memcpy(fp32) fallback failed: " << cudaGetErrorString(e) << std::endl;
                return {};
            }
            stream = 0;
        } else {
            e = cudaStreamSynchronize(stream);
            if (e != cudaSuccess) {
                std::cerr << "[CUDA] Stream sync failed (fp32 path): " << cudaGetErrorString(e) << std::endl;
                return {};
            }
        }
    }

    return Postprocess(m_outputHost, bgraFrame.cols, bgraFrame.rows, gain, padX, padY);
}

std::vector<Detection> Detector::Postprocess(float* output, int srcW, int srcH, float gain, int padX, int padY) {
    std::vector<Detection> detections;

    const float conf_thres = Config.conf_thres;
    const float iou_thres = Config.iou_thres;
    const int max_det = Config.max_det;
    const int max_nms = Config.max_nms;
    const int max_wh = Config.max_wh;
    const bool agnostic = Config.agnostic_nms;

    // IMPORTANT (Ultralytics parity):
    // - NMS is performed in the model input (letterboxed) coordinate space.
    // - Boxes are mapped back to the original image (scale_boxes) AFTER NMS.
    std::vector<BoxF> boxesModel;     // float xyxy in letterboxed model-input space
    std::vector<float> confs;         // score = max(cls_probs)
    std::vector<int> classIds;        // class id (argmax)

    const int num_anchors = m_outputAnchors;
    const int num_channels = m_outputChannels;
    if (num_anchors <= 0 || num_channels <= 0) {
        return {};
    }
    if ((size_t)num_anchors * (size_t)num_channels != m_outputCount) {
        // Unexpected layout; avoid out-of-bounds.
        return {};
    }

    auto outAt = [&](int channel, int anchor) -> float {
        if (m_outputAnchorFirst) {
            return output[(size_t)anchor * (size_t)num_channels + (size_t)channel];
        }
        return output[(size_t)channel * (size_t)num_anchors + (size_t)anchor];
    };

    // Debug stats (print about once per second)
    const int nc = std::max(0, num_channels - 4); // Ultralytics: channels = 4 + nc (+extra)
    float maxClsProb = -1e9f;
    float maxScoreSeen = -1e9f;       // max score after threshold pass (kept for compatibility with existing logs)
    float maxScoreAny = -1e9f;        // max score across all anchors (pre-threshold)
    int passed = 0;
    static auto lastPrint = std::chrono::steady_clock::now();

    for (int i = 0; i < num_anchors; ++i) {
        float score = 0.0f;
        int classId = 0;

        // Ultralytics YOLO detect export: [x,y,w,h, p(cls0), p(cls1), ...] (already sigmoid in head)
        if (nc <= 0) continue;
        float best = outAt(4 + 0, i);
        int bestId = 0;
        for (int c = 1; c < nc; ++c) {
            const float p = outAt(4 + c, i);
            if (p > best) {
                best = p;
                bestId = c;
            }
        }
        score = best;
        classId = bestId;
        maxClsProb = std::max(maxClsProb, best);
        maxScoreAny = std::max(maxScoreAny, score);
        if (score < conf_thres) continue;

        const float cx = outAt(0, i);
        const float cy = outAt(1, i);
        const float w = outAt(2, i);
        const float h = outAt(3, i);

        // Update debug stats (after threshold pass)
        maxScoreSeen = std::max(maxScoreSeen, score);
        passed++;

        // xywh (letterboxed INPUT_W/INPUT_H) -> xyxy (letterboxed INPUT_W/INPUT_H)
        const float x1 = cx - w / 2.0f;
        const float y1 = cy - h / 2.0f;
        const float x2 = cx + w / 2.0f;
        const float y2 = cy + h / 2.0f;

        // Avoid degenerate boxes before NMS (Ultralytics effectively filters these out later)
        if ((x2 - x1) <= 1.0f || (y2 - y1) <= 1.0f) continue;

        boxesModel.push_back(BoxF{x1, y1, x2, y2});
        confs.push_back(score);
        classIds.push_back(classId);
    }

    // Ultralytics-style pre-NMS truncation: if too many boxes, keep top max_nms by score
    std::vector<int> order(boxesModel.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        return confs[a] > confs[b];
    });
    if ((int)order.size() > max_nms) {
        order.resize(max_nms);
    }

    // Class-aware offset (Ultralytics: boxes + cls_id * max_wh when agnostic=false)
    std::vector<BoxF> nmsBoxes;
    nmsBoxes.reserve(order.size());
    for (int idx : order) {
        const float off = agnostic ? 0.0f : (float)classIds[idx] * (float)max_wh;
        const BoxF& b = boxesModel[idx];
        nmsBoxes.push_back(BoxF{b.x1 + off, b.y1 + off, b.x2 + off, b.y2 + off});
    }

    // Greedy NMS (close to torchvision/TorchNMS behavior)
    std::vector<int> keepLocal; // indices into "order"
    keepLocal.reserve(std::min<size_t>(order.size(), (size_t)max_det));
    std::vector<char> suppressed(order.size(), 0);

    for (size_t i = 0; i < order.size(); ++i) {
        if (suppressed[i]) continue;
        keepLocal.push_back((int)i);
        if ((int)keepLocal.size() >= max_det) break;
        const BoxF& bi = nmsBoxes[i];
        for (size_t j = i + 1; j < order.size(); ++j) {
            if (suppressed[j]) continue;
            const BoxF& bj = nmsBoxes[j];
            if (IoU(bi, bj) > iou_thres) {
                suppressed[j] = 1;
            }
        }
    }

    for (int local : keepLocal) {
        const int idx = order[(size_t)local];
        const BoxF& bModel = boxesModel[idx];

        // scale_boxes (map from INPUT_W/INPUT_H to original image, undo letterbox)
        float x1 = bModel.x1;
        float y1 = bModel.y1;
        float x2 = bModel.x2;
        float y2 = bModel.y2;
        if (gain > 0.0f) {
            x1 = (x1 - (float)padX) / gain;
            y1 = (y1 - (float)padY) / gain;
            x2 = (x2 - (float)padX) / gain;
            y2 = (y2 - (float)padY) / gain;
        }

        // Clip to original image size (Ultralytics does this as part of scale_boxes/clip_boxes)
        x1 = std::max(0.0f, std::min(x1, (float)srcW));
        y1 = std::max(0.0f, std::min(y1, (float)srcH));
        x2 = std::max(0.0f, std::min(x2, (float)srcW));
        y2 = std::max(0.0f, std::min(y2, (float)srcH));
        if ((x2 - x1) <= 1.0f || (y2 - y1) <= 1.0f) continue;

        const int left = (int)std::floor(x1);
        const int top = (int)std::floor(y1);
        const int right = (int)std::ceil(x2);
        const int bottom = (int)std::ceil(y2);
        const int width = std::max(0, right - left);
        const int height = std::max(0, bottom - top);
        if (width <= 1 || height <= 1) continue;

        Detection det;
        det.box = cv::Rect(left, top, width, height);
        det.confidence = confs[idx];
        det.class_id = classIds[idx];
        detections.push_back(det);
    }

    if (Config.debug_control_output) {
        const auto now = std::chrono::steady_clock::now();
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastPrint).count();
        if (ms > 1000) {
            lastPrint = now;
            std::cout << "[POST] ch=" << num_channels
                      << " nc=" << nc
                      << " anchors=" << num_anchors
                      << " conf_thres=" << conf_thres
                      << " iou_thres=" << iou_thres
                      << " agnostic=" << (agnostic ? 1 : 0)
                      << " passed=" << passed
                      << " nms_out=" << detections.size()
                      << " max(clsProb)=" << maxClsProb
                      << " max(score)=" << maxScoreSeen
                      << " max(score_any)=" << maxScoreAny
                      << std::endl;
        }
    }

    return detections;
}

