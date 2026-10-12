#include "convolution.h"

void convolve(const float* image, float* output, std::size_t n, const float* mask, std::size_t m) {
    const int side = static_cast<int>(n);
    const int mask_side = static_cast<int>(m);
    const int offset = (mask_side - 1) / 2;

#pragma omp parallel for
    for (int x = 0; x < side; x++) {
        for (int y = 0; y < side; y++) {
            float sum = 0.f;
            for (int i = 0; i < mask_side; i++) {
                for (int j = 0; j < mask_side; j++) {
                    const int row = x + i - offset;
                    const int col = y + j - offset;
                    const bool row_inside = row >= 0 && row < side;
                    const bool col_inside = col >= 0 && col < side;

                    float value = 0.f;
                    if (row_inside && col_inside) {
                        value = image[static_cast<std::size_t>(row) * n +
                                      static_cast<std::size_t>(col)];
                    } else if (row_inside || col_inside) {
                        value = 1.f;
                    }

                    sum +=
                        mask[static_cast<std::size_t>(i) * m + static_cast<std::size_t>(j)] * value;
                }
            }
            output[static_cast<std::size_t>(x) * n + static_cast<std::size_t>(y)] = sum;
        }
    }
}
