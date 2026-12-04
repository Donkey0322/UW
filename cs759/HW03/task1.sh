#!/usr/bin/env zsh
#SBATCH -p instruction
#SBATCH -c 20
#SBATCH --mem=4G
#SBATCH -t 0-00:30:00
#SBATCH -J task1
#SBATCH -o output/task1-%j.out
#SBATCH -e output/task1-%j.err

# Submit from HW03 after compiling task1:
#   mkdir -p output && sbatch task1.sh
# Runs n = 1024 for t = 1 .. 20.
# Writes "t time_ms" to output/task1_times.txt.

set -e

if [[ -n "$SLURM_SUBMIT_DIR" ]]; then
    cd "$SLURM_SUBMIT_DIR"
fi

mkdir -p output
data=output/task1_times.txt
: > "$data"

n=1024
for ((t = 1; t <= 20; t++)); do
    ./task1 "$n" "$t" > output/task1_one.txt
    time_ms=$(sed -n '3p' output/task1_one.txt)
    print -r -- "$t $time_ms" | tee -a "$data"
done

rm -f output/task1_one.txt
