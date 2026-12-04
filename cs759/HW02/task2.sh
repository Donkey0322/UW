#!/usr/bin/env zsh
#SBATCH -p instruction
#SBATCH -c 1
#SBATCH --mem=4G
#SBATCH -t 0-00:10:00
#SBATCH -J task2
#SBATCH -o output/task2-%j.out
#SBATCH -e output/task2-%j.err

# Submit from HW02 after compiling task2:
#   mkdir -p output && sbatch task2.sh n m
# m must be a positive odd integer.
# Writes the three output lines to output/task2_out.txt.

set -e

if [[ -n "$SLURM_SUBMIT_DIR" ]]; then
    cd "$SLURM_SUBMIT_DIR"
fi

if [[ $# -ne 2 ]]; then
    print -u2 -- "Usage: sbatch task2.sh n m"
    exit 1
fi

mkdir -p output
./task2 "$1" "$2" | tee output/task2_out.txt
