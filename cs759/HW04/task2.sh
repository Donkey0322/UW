#!/usr/bin/env zsh
#SBATCH -p instruction
#SBATCH -c 1
#SBATCH --mem=4G
#SBATCH -t 0-00:30:00
#SBATCH -J task2
#SBATCH -o output/task2-%j.out
#SBATCH -e output/task2-%j.err

# Compile on the login node, then submit from HW04:
#   g++ task2.cpp -Wall -O3 -std=c++17 -o task2
#   mkdir -p output && sbatch task2.sh
# Writes the program's "time: ...ms" line to output/task2_time.txt.

set -e

if [[ -n "$SLURM_SUBMIT_DIR" ]]; then
    cd "$SLURM_SUBMIT_DIR"
fi

mkdir -p output

n=100
t_end=10
./task2 "$n" "$t_end" | tee output/task2_time.txt

if [[ -f positions.csv ]]; then
    mv positions.csv output/positions.csv
fi
