# CS759 — High Performance Computing

C++ homework run through Slurm scripts (`taskN.sh` uses `#SBATCH`). HW02 is the serial baseline. HW03 and HW04 add OpenMP. HW05–HW07 move the same kinds of kernels to CUDA.

C++ · OpenMP · CUDA · Slurm

## Homework

| | What it covers |
| --- | --- |
| [HW01](HW01) | C++ and Slurm warmup. `task6.cpp` prints two counting sequences. `task4.sh` is the job script |
| [HW02](HW02) | Inclusive scan, convolution, and four loop orders for `n×n` matrix multiply |
| [HW03](HW03) | OpenMP versions of that convolution and matmul, plus parallel mergesort that drops to serial below a threshold |
| [HW04](HW04) | N-body under Newton’s law: a Python reference, a serial C++ port, and an OpenMP port |
| [HW05](HW05) | First CUDA kernels: a factorial launch and element-wise `vscale` |
| [HW06](HW06) | One-thread-per-element matmul, and a 1D stencil that keeps the mask and the tile in dynamic shared memory |
| [HW07](HW07) | Parallel reduction (the “add on global load” kernel) and tiled matrix multiply for `int`, `float`, and `double` |

Build the `.cpp` files with `g++` and the `.cu` files with `nvcc`. The `.sh` files are the batch jobs, not the programs themselves.

## Project

[Rydberg sensor simulation and adaptive search](project) connects openEMS reference and silicon evaluations to a finite-pool Gaussian-process / qLogNEI search. The local Docker closed loop runs two workers. On the documented paired-seed case, adaptive BO’s best accepted score was higher than fixed Sobol at the same attempt budget. On the older fifteen-point offline table, BO did not beat the baselines. Both results are preliminary numerical outputs.

Install, the reproduce command, and the Docker handoff are in [project/README.md](project/README.md). `project/slurm/` is an optional development tool and is separate from the adaptive-search result.
