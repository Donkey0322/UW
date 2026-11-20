#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cuda_runtime.h>
#include <limits>
#include <random>

#include "matmul.cuh"

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s n threads_per_block\n", argv[0]);
        return 1;
    }

    const size_t n = std::strtoull(argv[1], nullptr, 10);
    const unsigned int threads_per_block = std::strtoul(argv[2], nullptr, 10);
    const size_t total = n * n;

    std::random_device entropy_source;
    std::mt19937 generator(entropy_source());
    std::uniform_real_distribution<float> dist(
        -1.0f, std::nextafter(1.0f, std::numeric_limits<float>::max()));

    float* hA = new float[total];
    float* hB = new float[total];
    for (size_t i = 0; i < total; i++) {
        hA[i] = dist(generator);
        hB[i] = dist(generator);
    }

    float* dA;
    float* dB;
    float* dC;
    cudaMalloc(&dA, total * sizeof(float));
    cudaMalloc(&dB, total * sizeof(float));
    cudaMalloc(&dC, total * sizeof(float));
    cudaMemcpy(dA, hA, total * sizeof(float), cudaMemcpyHostToDevice);
    cudaMemcpy(dB, hB, total * sizeof(float), cudaMemcpyHostToDevice);

    cudaEvent_t start;
    cudaEvent_t stop;
    cudaEventCreate(&start);
    cudaEventCreate(&stop);

    cudaEventRecord(start);
    matmul(dA, dB, dC, n, threads_per_block);
    cudaEventRecord(stop);
    cudaEventSynchronize(stop);

    float ms;
    cudaEventElapsedTime(&ms, start, stop);

    float last;
    cudaMemcpy(&last, dC + (total - 1), sizeof(float), cudaMemcpyDeviceToHost);
    std::printf("%f\n%f\n", last, ms);

    cudaEventDestroy(start);
    cudaEventDestroy(stop);
    cudaFree(dA);
    cudaFree(dB);
    cudaFree(dC);
    delete[] hA;
    delete[] hB;
    return 0;
}
