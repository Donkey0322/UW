#!/usr/bin/env zsh
#SBATCH -p instruction
#SBATCH -n 1
#SBATCH -c 1
#SBATCH --gpus-per-task=1
#SBATCH --mem=32G
#SBATCH -t 0-00:45:00
#SBATCH -J task1
#SBATCH -o output/task1-%j.out
#SBATCH -e output/task1-%j.err

# Compile on the login node, then submit from HW07:
#   module load nvidia/cuda
#   nvcc task1.cu matmul.cu -Xcompiler -O3 -Xcompiler -Wall -Xptxas -O3 -std=c++17 -o task1
#   mkdir -p output && sbatch task1.sh
#
# Runs n = 2^5 .. 2^14 for block_dim in {32, 16, 8}.
# task1 prints nine lines: for int, float, then double — first of C, last of C, time_ms.
# Writes "n int_ms float_ms double_ms" to output/task1_bd<block_dim>.txt.
#
# n = 2^14 double uses three n*n matrices (~6 GiB managed), so --mem=32G.

set -e

if [[ -n "$SLURM_SUBMIT_DIR" ]]; then
    cd "$SLURM_SUBMIT_DIR"
fi

module load nvidia/cuda

mkdir -p output

for block_dim in 32 16 8; do
    data="output/task1_bd${block_dim}.txt"
    : > "$data"
    for ((k = 5; k <= 14; k++)); do
        n=$((1 << k))
        ./task1 "$n" "$block_dim" > output/task1_one.txt
        int_ms=$(sed -n '3p' output/task1_one.txt)
        float_ms=$(sed -n '6p' output/task1_one.txt)
        double_ms=$(sed -n '9p' output/task1_one.txt)
        print -r -- "$n $int_ms $float_ms $double_ms" | tee -a "$data"
    done
done

rm -f output/task1_one.txt
