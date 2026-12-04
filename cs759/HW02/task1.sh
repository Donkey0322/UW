#!/usr/bin/env zsh
#SBATCH -p instruction
#SBATCH -c 1
#SBATCH --mem=16G
#SBATCH -t 0-00:30:00
#SBATCH -J task1-scale
#SBATCH -o output/task1-%j.out
#SBATCH -e output/task1-%j.err

# Submit from HW02: mkdir -p output && sbatch task1.sh
# Writes "n time_ms" to output/task1_times.txt for n = 2^10 .. 2^30.

set -e

if [[ -n "$SLURM_SUBMIT_DIR" ]]; then
    cd "$SLURM_SUBMIT_DIR"
fi

mkdir -p output
data=output/task1_times.txt
: > "$data"

for ((k = 10; k <= 30; k++)); do
    n=$((1 << k))
    ./task1 "$n" > output/task1_one.txt
    read -r time_ms < output/task1_one.txt
    print -r -- "$n $time_ms" | tee -a "$data"
done

rm -f output/task1_one.txt
