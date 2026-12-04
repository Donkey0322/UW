#!/usr/bin/env zsh
#SBATCH -p instruction
#SBATCH -n 1
#SBATCH -c 1
#SBATCH --gpus-per-task=1
#SBATCH --mem=16G
#SBATCH -t 0-00:30:00
#SBATCH -J task3
#SBATCH -o output/task3-%j.out
#SBATCH -e output/task3-%j.err

# Compile on the login node, then submit from HW05:
#   module load nvidia/cuda
#   nvcc task3.cu vscale.cu -Xcompiler -O3 -Xcompiler -Wall -Xptxas -O3 -std=c++17 -o task3
#   mkdir -p output && sbatch task3.sh
#
# Runs n = 2^10 .. 2^29 with 512 and 16 threads per block.
# task3 takes an optional second argument for threads per block (default 512).
# Writes "n time_ms" to output/task3_<threads>.txt.

set -e

if [[ -n "$SLURM_SUBMIT_DIR" ]]; then
    cd "$SLURM_SUBMIT_DIR"
fi

module load nvidia/cuda

mkdir -p output

for threads in 512 16; do
    data="output/task3_${threads}.txt"
    : > "$data"
    for ((k = 10; k <= 29; k++)); do
        n=$((1 << k))
        ./task3 "$n" "$threads" > output/task3_one.txt
        time_ms=$(sed -n '1p' output/task3_one.txt)
        print -r -- "$n $time_ms" | tee -a "$data"
    done
done

rm -f output/task3_one.txt
