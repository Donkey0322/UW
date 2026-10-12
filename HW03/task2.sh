#!/usr/bin/env zsh
#SBATCH -p instruction
#SBATCH -c 20
#SBATCH --mem=4G
#SBATCH -t 0-00:20:00
#SBATCH -J task2
#SBATCH -o output/task2-%j.out
#SBATCH -e output/task2-%j.err

# Submit from HW03 after compiling task2:
#   mkdir -p output && sbatch task2.sh
# Runs n = 1024 for t = 1 .. 20.
# Writes "t time_ms" to output/task2_times.txt.

set -e

if [[ -n "$SLURM_SUBMIT_DIR" ]]; then
    cd "$SLURM_SUBMIT_DIR"
fi

mkdir -p output
data=output/task2_times.txt
: > "$data"

n=1024
for ((t = 1; t <= 20; t++)); do
    ./task2 "$n" "$t" > output/task2_one.txt
    time_ms=$(sed -n '3p' output/task2_one.txt)
    print -r -- "$t $time_ms" | tee -a "$data"
done

rm -f output/task2_one.txt
