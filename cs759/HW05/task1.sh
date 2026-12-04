#!/usr/bin/env zsh
#SBATCH -p instruction
#SBATCH -n 1
#SBATCH -c 1
#SBATCH --gpus-per-task=1
#SBATCH -t 0-00:05:00
#SBATCH -J task1
#SBATCH -o output/task1-%j.out
#SBATCH -e output/task1-%j.err

# Compile on the login node, then submit from HW05:
#   module load nvidia/cuda
#   nvcc task1.cu -Xcompiler -O3 -Xcompiler -Wall -Xptxas -O3 -std=c++17 -o task1
#   mkdir -p output && sbatch task1.sh

set -e

if [[ -n "$SLURM_SUBMIT_DIR" ]]; then
    cd "$SLURM_SUBMIT_DIR"
fi

module load nvidia/cuda

./task1
