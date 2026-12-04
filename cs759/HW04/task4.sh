#!/usr/bin/env zsh
#SBATCH -p instruction
#SBATCH -c 8
#SBATCH --mem=4G
#SBATCH -t 0-00:40:00
#SBATCH -J task4
#SBATCH -o output/task4-%j.out
#SBATCH -e output/task4-%j.err

# Compile on the login node, then submit from HW04:
#   g++ task3.cpp -Wall -O3 -std=c++17 -o task3 -fopenmp
#   mkdir -p output && sbatch task4.sh
#
# task3.cpp uses schedule(runtime). OMP_SCHEDULE selects the policy.
# For each of static, dynamic, and guided, runs threads = 1..8.
# Writes "threads time_ms" to output/task4_<schedule>.txt.

set -e

if [[ -n "$SLURM_SUBMIT_DIR" ]]; then
    cd "$SLURM_SUBMIT_DIR"
fi

mkdir -p output

n=500
t_end=100

for schedule in static dynamic guided; do
    data="output/task4_${schedule}.txt"
    print -r -- "# n=$n t_end=$t_end schedule=$schedule" > "$data"
    for threads in {1..8}; do
        export OMP_SCHEDULE="$schedule"
        ./task3 "$n" "$t_end" "$threads" > output/task4_one.txt
        line=$(<output/task4_one.txt)
        time_ms=${line#time: }
        time_ms=${time_ms%ms}
        print -r -- "$threads $time_ms" | tee -a "$data"
    done
done

rm -f output/task4_one.txt
if [[ -f positions.csv ]]; then
    mv positions.csv output/task4_positions.csv
fi
