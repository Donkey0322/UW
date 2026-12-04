#include "convolution.h"

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>

int main(int argc, char* argv[]) {
    if (argc != 3) {
        std::cerr << "Usage: ./task2 n m\n";
        return 1;
    }

    const std::size_t n = static_cast<std::size_t>(std::atoi(argv[1]));
    const std::size_t m = static_cast<std::size_t>(std::atoi(argv[2]));

    float* image = new float[n * n];
    float* mask = new float[m * m];
    float* output = new float[n * n];

    std::random_device entropy_source;
    std::mt19937 generator(entropy_source());
    std::uniform_real_distribution<float> image_dist(
        -10.0f, std::nextafter(10.0f, std::numeric_limits<float>::max()));
    std::uniform_real_distribution<float> mask_dist(
        -1.0f, std::nextafter(1.0f, std::numeric_limits<float>::max()));

    for (std::size_t i = 0; i < n * n; i++) {
        image[i] = image_dist(generator);
    }
    for (std::size_t i = 0; i < m * m; i++) {
        mask[i] = mask_dist(generator);
    }

    const auto start = std::chrono::high_resolution_clock::now();
    convolve(image, output, n, mask, m);
    const auto end = std::chrono::high_resolution_clock::now();
    const std::chrono::duration<double, std::milli> elapsed =
        std::chrono::duration_cast<std::chrono::duration<double, std::milli>>(end - start);

    std::cout << elapsed.count() << '\n';
    std::cout << output[0] << '\n';
    std::cout << output[n * n - 1] << '\n';

    delete[] image;
    delete[] mask;
    delete[] output;
    return 0;
}
