#!/usr/bin/env zsh
#SBATCH -p instruction
#SBATCH -n 1
#SBATCH -c 1
#SBATCH --gpus-per-task=1
#SBATCH --mem=16G
#SBATCH -t 0-00:45:00
#SBATCH -J task1
#SBATCH -o output/task1-%j.out
#SBATCH -e output/task1-%j.err

# Compile on the login node, then submit from HW06:
#   module load nvidia/cuda
#   nvcc task1.cu matmul.cu -Xcompiler -O3 -Xcompiler -Wall -Xptxas -O3 -std=c++17 -o task1
#   mkdir -p output && sbatch task1.sh
#
# Runs n = 2^5 .. 2^14 with 1024 and 512 threads per block.
# 512 is the second block size (the assignment asks for one other choice).
# task1 prints the last element of C, then the matmul time in milliseconds.
# Writes "n time_ms" to output/task1_<threads>.txt.
#
# n = 2^14 is three n*n float matrices, about 3 GiB on the host, so --mem=16G.

set -e

if [[ -n "$SLURM_SUBMIT_DIR" ]]; then
    cd "$SLURM_SUBMIT_DIR"
fi

module load nvidia/cuda

mkdir -p output

for threads in 1024 512; do
    data="output/task1_${threads}.txt"
    : > "$data"
    for ((k = 5; k <= 14; k++)); do
        n=$((1 << k))
        ./task1 "$n" "$threads" > output/task1_one.txt
        time_ms=$(sed -n '2p' output/task1_one.txt)
        print -r -- "$n $time_ms" | tee -a "$data"
    done
done

rm -f output/task1_one.txt
