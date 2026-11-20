#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cuda_runtime.h>
#include <limits>
#include <random>

#include "stencil.cuh"

int main(int argc, char** argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: %s n R threads_per_block\n", argv[0]);
        return 1;
    }

    const unsigned int n = std::strtoul(argv[1], nullptr, 10);
    const unsigned int R = std::strtoul(argv[2], nullptr, 10);
    const unsigned int threads_per_block = std::strtoul(argv[3], nullptr, 10);
    const unsigned int mask_len = 2 * R + 1;

    std::random_device entropy_source;
    std::mt19937 generator(entropy_source());
    std::uniform_real_distribution<float> dist(
        -1.0f, std::nextafter(1.0f, std::numeric_limits<float>::max()));

    float* hImage = new float[n];
    float* hOutput = new float[n];
    float* hMask = new float[mask_len];
    for (unsigned int i = 0; i < n; i++) {
        hImage[i] = dist(generator);
    }
    for (unsigned int j = 0; j < mask_len; j++) {
        hMask[j] = dist(generator);
    }

    float* dImage;
    float* dMask;
    float* dOutput;
    cudaMalloc(&dImage, n * sizeof(float));
    cudaMalloc(&dMask, mask_len * sizeof(float));
    cudaMalloc(&dOutput, n * sizeof(float));
    cudaMemcpy(dImage, hImage, n * sizeof(float), cudaMemcpyHostToDevice);
    cudaMemcpy(dMask, hMask, mask_len * sizeof(float), cudaMemcpyHostToDevice);

    cudaEvent_t start;
    cudaEvent_t stop;
    cudaEventCreate(&start);
    cudaEventCreate(&stop);

    cudaEventRecord(start);
    stencil(dImage, dMask, dOutput, n, R, threads_per_block);
    cudaEventRecord(stop);
    cudaEventSynchronize(stop);

    float ms;
    cudaEventElapsedTime(&ms, start, stop);

    cudaMemcpy(hOutput + (n - 1), dOutput + (n - 1), sizeof(float), cudaMemcpyDeviceToHost);
    std::printf("%f\n%f\n", hOutput[n - 1], ms);

    cudaEventDestroy(start);
    cudaEventDestroy(stop);
    cudaFree(dImage);
    cudaFree(dMask);
    cudaFree(dOutput);
    delete[] hImage;
    delete[] hOutput;
    delete[] hMask;
    return 0;
}
