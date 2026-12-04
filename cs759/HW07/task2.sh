#!/usr/bin/env zsh
#SBATCH -p instruction
#SBATCH -n 1
#SBATCH -c 1
#SBATCH --gpus-per-task=1
#SBATCH --mem=20G
#SBATCH -t 0-00:45:00
#SBATCH -J task2
#SBATCH -o output/task2-%j.out
#SBATCH -e output/task2-%j.err

# Compile on the login node, then submit from HW07:
#   module load nvidia/cuda
#   nvcc task2.cu reduce.cu -Xcompiler -O3 -Xcompiler -Wall -Xptxas -O3 -std=c++17 -o task2
#   mkdir -p output && sbatch task2.sh
#
# Runs N = 2^10 .. 2^30 with threads_per_block = 1024 and 512.
# task2 prints the sum, then the reduce time in milliseconds.
# Writes "N time_ms" to output/task2_<threads>.txt.
#
# N = 2^30 is a 4 GiB float array on the host/device, so --mem=20G.

set -e

if [[ -n "$SLURM_SUBMIT_DIR" ]]; then
    cd "$SLURM_SUBMIT_DIR"
fi

module load nvidia/cuda

mkdir -p output

for threads in 1024 512; do
    data="output/task2_${threads}.txt"
    : > "$data"
    for ((k = 10; k <= 30; k++)); do
        n=$((1 << k))
        ./task2 "$n" "$threads" > output/task2_one.txt
        time_ms=$(sed -n '2p' output/task2_one.txt)
        print -r -- "$n $time_ms" | tee -a "$data"
    done
done

rm -f output/task2_one.txt
