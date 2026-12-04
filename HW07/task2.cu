#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cuda_runtime.h>
#include <limits>
#include <random>

#include "reduce.cuh"

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s N threads_per_block\n", argv[0]);
        return 1;
    }

    const unsigned int N = static_cast<unsigned int>(std::strtoul(argv[1], nullptr, 10));
    const unsigned int threads_per_block =
        static_cast<unsigned int>(std::strtoul(argv[2], nullptr, 10));

    unsigned int blocks = (N + (threads_per_block * 2) - 1) / (threads_per_block * 2);
    if (blocks == 0) {
        blocks = 1;
    }

    std::random_device entropy_source;
    std::mt19937 generator(entropy_source());
    std::uniform_real_distribution<float> dist(
        -1.0f, std::nextafter(1.0f, std::numeric_limits<float>::max()));

    float* h_input = new float[N];
    for (unsigned int i = 0; i < N; i++) {
        h_input[i] = dist(generator);
    }

    float* d_input_buf = nullptr;
    float* d_output_buf = nullptr;
    cudaMalloc(&d_input_buf, static_cast<size_t>(N) * sizeof(float));
    cudaMalloc(&d_output_buf, static_cast<size_t>(blocks) * sizeof(float));
    cudaMemcpy(d_input_buf, h_input, static_cast<size_t>(N) * sizeof(float),
               cudaMemcpyHostToDevice);

    float* input = d_input_buf;
    float* output = d_output_buf;

    cudaEvent_t start;
    cudaEvent_t stop;
    cudaEventCreate(&start);
    cudaEventCreate(&stop);

    cudaEventRecord(start);
    reduce(&input, &output, N, threads_per_block);
    cudaEventRecord(stop);
    cudaEventSynchronize(stop);

    float ms = 0.0f;
    cudaEventElapsedTime(&ms, start, stop);

    float sum = 0.0f;
    cudaMemcpy(&sum, input, sizeof(float), cudaMemcpyDeviceToHost);
    std::printf("%f\n%f\n", sum, ms);

    cudaEventDestroy(start);
    cudaEventDestroy(stop);
    cudaFree(d_input_buf);
    cudaFree(d_output_buf);
    delete[] h_input;
    return 0;
}
