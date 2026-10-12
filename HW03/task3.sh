#!/usr/bin/env zsh
#SBATCH -p instruction
#SBATCH -c 20
#SBATCH --mem=4G
#SBATCH -t 0-00:30:00
#SBATCH -J task3
#SBATCH -o output/task3-%j.out
#SBATCH -e output/task3-%j.err

# Submit from HW03 after compiling task3:
#   mkdir -p output && sbatch task3.sh
# 1) n = 10^6, t = 8, ts = 2^1 .. 2^10 -> output/task3_ts_times.txt
# 2) n = 10^6, best ts, t = 1 .. 20    -> output/task3_t_times.txt

set -e

if [[ -n "$SLURM_SUBMIT_DIR" ]]; then
    cd "$SLURM_SUBMIT_DIR"
fi

mkdir -p output
ts_data=output/task3_ts_times.txt
t_data=output/task3_t_times.txt
: > "$ts_data"
: > "$t_data"

n=1000000

for ((k = 1; k <= 10; k++)); do
    ts=$((1 << k))
    ./task3 "$n" 8 "$ts" > output/task3_one.txt
    time_ms=$(sed -n '3p' output/task3_one.txt)
    print -r -- "$ts $time_ms" | tee -a "$ts_data"
done

best_ts=$(awk 'NR == 1 || $2 < min { min = $2; ts = $1 } END { print ts }' "$ts_data")
print -r -- "best_ts=$best_ts"

for ((t = 1; t <= 20; t++)); do
    ./task3 "$n" "$t" "$best_ts" > output/task3_one.txt
    time_ms=$(sed -n '3p' output/task3_one.txt)
    print -r -- "$t $time_ms" | tee -a "$t_data"
done

rm -f output/task3_one.txt
