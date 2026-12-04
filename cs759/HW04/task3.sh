#!/usr/bin/env zsh
#SBATCH -p instruction
#SBATCH -c 8
#SBATCH --mem=4G
#SBATCH -t 0-00:30:00
#SBATCH -J task3
#SBATCH -o output/task3-%j.out
#SBATCH -e output/task3-%j.err

# Compile on the login node, then submit from HW04:
#   g++ task3.cpp -Wall -O3 -std=c++17 -o task3 -fopenmp
#   mkdir -p output && sbatch task3.sh
# Writes the program's "time: ...ms" line to output/task3_time.txt.

set -e

if [[ -n "$SLURM_SUBMIT_DIR" ]]; then
    cd "$SLURM_SUBMIT_DIR"
fi

mkdir -p output

n=100
t_end=10
threads=8
./task3 "$n" "$t_end" "$threads" | tee output/task3_time.txt

if [[ -f positions.csv ]]; then
    mv positions.csv output/task3_positions.csv
fi
