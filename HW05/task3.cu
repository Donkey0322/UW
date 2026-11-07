#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cuda_runtime.h>
#include <limits>
#include <random>

#include "vscale.cuh"

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s n [threads_per_block]\n", argv[0]);
        return 1;
    }
    const unsigned int n = std::strtoul(argv[1], nullptr, 10);
    const unsigned int threads_per_block = argc > 2 ? std::strtoul(argv[2], nullptr, 10) : 512;
    const unsigned int num_blocks = (n + threads_per_block - 1) / threads_per_block;

    std::random_device entropy_source;
    std::mt19937 generator(entropy_source());
    std::uniform_real_distribution<float> dist_a(
        -10.0f, std::nextafter(10.0f, std::numeric_limits<float>::max()));
    std::uniform_real_distribution<float> dist_b(
        0.0f, std::nextafter(1.0f, std::numeric_limits<float>::max()));

    float* hA = new float[n];
    float* hB = new float[n];
    for (unsigned int i = 0; i < n; i++) {
        hA[i] = dist_a(generator);
        hB[i] = dist_b(generator);
    }

    float* dA;
    float* dB;
    cudaMalloc(&dA, n * sizeof(float));
    cudaMalloc(&dB, n * sizeof(float));
    cudaMemcpy(dA, hA, n * sizeof(float), cudaMemcpyHostToDevice);
    cudaMemcpy(dB, hB, n * sizeof(float), cudaMemcpyHostToDevice);

    cudaEvent_t start;
    cudaEvent_t stop;
    cudaEventCreate(&start);
    cudaEventCreate(&stop);

    cudaEventRecord(start);
    vscale<<<num_blocks, threads_per_block>>>(dA, dB, n);
    cudaEventRecord(stop);
    cudaEventSynchronize(stop);

    float ms;
    cudaEventElapsedTime(&ms, start, stop);

    cudaMemcpy(hB, dB, n * sizeof(float), cudaMemcpyDeviceToHost);

    std::printf("%f\n%f\n%f\n", ms, hB[0], hB[n - 1]);

    cudaEventDestroy(start);
    cudaEventDestroy(stop);
    cudaFree(dA);
    cudaFree(dB);
    delete[] hA;
    delete[] hB;
    return 0;
}
