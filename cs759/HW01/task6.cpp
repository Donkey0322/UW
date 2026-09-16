#include <cstdio>
#include <cstdlib>
#include <iostream>

int main(int argc, char* argv[]) {
    int N = std::atoi(argv[1]);

    for (int i = 0; i <= N; ++i) {
        std::printf("%d%s", i, i == N ? "\n" : " ");
    }

    for (int i = N; i >= 0; --i) {
        std::cout << i << (i == 0 ? "\n" : " ");
    }

    return 0;
}