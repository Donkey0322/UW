#include "scan.h"

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "Usage: ./task1 n\n";
        return 1;
    }

    const std::size_t n = static_cast<std::size_t>(std::atoi(argv[1]));

    float* arr = new float[n];
    float* output = new float[n];

    std::random_device entropy_source;
    std::mt19937 generator(entropy_source());
    std::uniform_real_distribution<float> dist(
        -1.0f, std::nextafter(1.0f, std::numeric_limits<float>::max()));

    for (std::size_t i = 0; i < n; i++) {
        arr[i] = dist(generator);
    }

    const auto start = std::chrono::high_resolution_clock::now();
    scan(arr, output, n);
    const auto end = std::chrono::high_resolution_clock::now();
    const std::chrono::duration<double, std::milli> elapsed =
        std::chrono::duration_cast<std::chrono::duration<double, std::milli>>(end - start);

    std::cout << elapsed.count() << '\n';
    std::cout << output[0] << '\n';
    std::cout << output[n - 1] << '\n';

    delete[] arr;
    delete[] output;
    return 0;
}
