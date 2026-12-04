#!/usr/bin/env zsh
#SBATCH -p instruction
#SBATCH -n 1
#SBATCH -c 1
#SBATCH --gpus-per-task=1
#SBATCH --mem=16G
#SBATCH -t 0-00:45:00
#SBATCH -J task2
#SBATCH -o output/task2-%j.out
#SBATCH -e output/task2-%j.err

# Compile on the login node, then submit from HW06:
#   module load nvidia/cuda
#   nvcc task2.cu stencil.cu -Xcompiler -O3 -Xcompiler -Wall -Xptxas -O3 -std=c++17 -o task2
#   mkdir -p output && sbatch task2.sh
#
# Runs n = 2^10 .. 2^29 with R = 128 and 1024 and 512 threads per block.
# 512 is the second block size. stencil requires threads_per_block >= 2*R+1,
# which is 257 when R = 128, so 512 is the smallest multiple of 32 that fits
# under 1024.
# task2 prints the last element of output, then the stencil time in milliseconds.
# Writes "n time_ms" to output/task2_<threads>.txt.
#
# n = 2^29 makes image and output about 4 GiB on the host, so --mem=16G.

set -e

if [[ -n "$SLURM_SUBMIT_DIR" ]]; then
    cd "$SLURM_SUBMIT_DIR"
fi

module load nvidia/cuda

mkdir -p output

R=128
for threads in 1024 512; do
    data="output/task2_${threads}.txt"
    : > "$data"
    for ((k = 10; k <= 29; k++)); do
        n=$((1 << k))
        ./task2 "$n" "$R" "$threads" > output/task2_one.txt
        time_ms=$(sed -n '2p' output/task2_one.txt)
        print -r -- "$n $time_ms" | tee -a "$data"
    done
done

rm -f output/task2_one.txt
