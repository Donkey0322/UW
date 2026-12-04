#!/usr/bin/env zsh
#SBATCH -p instruction
#SBATCH -c 1
#SBATCH --mem=2G
#SBATCH -t 0-00:30:00
#SBATCH -J task3
#SBATCH -o output/task3-%j.out
#SBATCH -e output/task3-%j.err

# Submit from HW02 after compiling task3:
#   mkdir -p output && sbatch task3.sh
# Writes the nine output lines to output/task3_out.txt.

set -e

if [[ -n "$SLURM_SUBMIT_DIR" ]]; then
    cd "$SLURM_SUBMIT_DIR"
fi

mkdir -p output
./task3 | tee output/task3_out.txt
