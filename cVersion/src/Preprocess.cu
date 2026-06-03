#include <cuda_runtime.h>
#include <device_launch_parameters.h>

// CUDA Kernel: Center Crop + BGRA2RGB + Normalize
// src: Linear memory of full screen (BGRA)
// dst: Linear memory of model input (RGB Float CHW)
// srcWidth/Height: Full screen dimensions
// dstWidth/Height: Model input dimensions (320x320 or 640x640)
// cropX/Y: Top-left corner of the crop in source image

__global__ void preprocess_kernel_crop(
    const unsigned char* __restrict__ src, 
    float* __restrict__ dst, 
    int srcWidth, int srcHeight, 
    int dstWidth, int dstHeight,
    int cropX, int cropY) 
{
    int x = blockIdx.x * blockDim.x + threadIdx.x;
    int y = blockIdx.y * blockDim.y + threadIdx.y;

    if (x >= dstWidth || y >= dstHeight) return;

    // Calculate source coordinates (with crop offset)
    int sx = x + cropX;
    int sy = y + cropY;

    // Boundary check (optional if crop is guaranteed to be inside)
    if (sx < 0 || sx >= srcWidth || sy < 0 || sy >= srcHeight) return;

    // Source index (BGRA, 4 channels)
    // src is linear: row-major
    int srcIdx = (sy * srcWidth + sx) * 4;

    // Destination index (CHW format: RRR...GGG...BBB...)
    int planeSize = dstWidth * dstHeight;
    int pixelIdx = y * dstWidth + x;

    // BGRA -> RGB
    // B is at srcIdx + 0
    // G is at srcIdx + 1
    // R is at srcIdx + 2
    
    float b = src[srcIdx + 0] / 255.0f;
    float g = src[srcIdx + 1] / 255.0f;
    float r = src[srcIdx + 2] / 255.0f;

    // Write to CHW (RGB order)
    dst[pixelIdx + 0 * planeSize] = r;
    dst[pixelIdx + 1 * planeSize] = g;
    dst[pixelIdx + 2 * planeSize] = b;
}

void LaunchPreprocess(
    const void* src, 
    void* dst, 
    int srcWidth, int srcHeight, 
    int dstWidth, int dstHeight,
    void* stream) 
{
    // Calculate crop offsets (Center Crop)
    int cropX = (srcWidth - dstWidth) / 2;
    int cropY = (srcHeight - dstHeight) / 2;

    dim3 blockSize(16, 16);
    dim3 gridSize((dstWidth + blockSize.x - 1) / blockSize.x, 
                  (dstHeight + blockSize.y - 1) / blockSize.y);

    preprocess_kernel_crop<<<gridSize, blockSize, 0, (cudaStream_t)stream>>>(
        (const unsigned char*)src, (float*)dst, 
        srcWidth, srcHeight, dstWidth, dstHeight,
        cropX, cropY);
}