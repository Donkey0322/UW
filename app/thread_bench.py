import argparse
import collections
import gzip
import os
import pathlib
import random
import shutil
import subprocess
import sys
import time

import pandas as pd
import matplotlib.pyplot as plt

# Configuration constants
NUM_FILES = 256
WORDS_PER_FILE = 1_000_000
VOCAB_SIZE = 1_000
VOCABULARY = [f"word{i}" for i in range(VOCAB_SIZE)]
THREAD_COUNTS = [1, 2, 4, 8, 16, 32, 64] # Example thread counts
FINAL_PROGRAM = "app/final.py"
PYTHON_GIL_EXEC = "python3.13"
PYTHON_NOGIL_EXEC = "python3.13-nogil" # Assumes this interpreter is available

def generate_test_data(input_dir: pathlib.Path):
    """
    Generates gzipped text files with random words for benchmarking.
    """
    print(f"Generating {NUM_FILES} test files in {input_dir}...")
    input_dir.mkdir(parents=True, exist_ok=True)

    for i in range(NUM_FILES):
        filepath = input_dir / f"file_{i:03d}.txt.gz"
        words_to_write = [random.choice(VOCABULARY) for _ in range(WORDS_PER_FILE)]
        content = " ".join(words_to_write)

        with gzip.open(filepath, 'wt', encoding='utf-8') as f:
            f.write(content)
    print("Test data generation complete.")

def run_final_benchmark(input_dir: pathlib.Path, output_file: pathlib.Path, num_threads: int, python_exec: str) -> float:
    """
    Runs final.py with the specified parameters and measures execution time.
    """
    command = [
        python_exec,
        FINAL_PROGRAM,
        str(input_dir),
        str(output_file),
        str(num_threads)
    ]
    
    print(f"Running benchmark with {num_threads} threads using {python_exec}...")
    start_time = time.perf_counter()
    try:
        # We don't need stdout/stderr unless there's an error,
        # but capturing for debugging might be useful.
        result = subprocess.run(command, capture_output=True, text=True, check=True)
        # print(f"stdout: {result.stdout}")
        # print(f"stderr: {result.stderr}")
    except subprocess.CalledProcessError as e:
        print(f"Error running command: {' '.join(command)}", file=sys.stderr)
        print(f"stdout: {e.stdout}", file=sys.stderr)
        print(f"stderr: {e.stderr}", file=sys.stderr)
        sys.exit(1)
    end_time = time.perf_counter()
    elapsed_time = end_time - start_time
    print(f"  Finished in {elapsed_time:.2f} seconds.")
    return elapsed_time

def main():
    parser = argparse.ArgumentParser(
        description="Benchmark app/final.py performance with varying thread counts and Python interpreters."
    )
    parser.add_argument('output_directory', type=str,
                        help="Directory to store generated data, results CSV, and plot SVG.")
    args = parser.parse_args()

    output_root_dir = pathlib.Path(args.output_directory)
    output_root_dir.mkdir(parents=True, exist_ok=True)

    input_data_dir = output_root_dir / "input_data"
    
    # Clean up previous input data if it exists
    if input_data_dir.exists():
        shutil.rmtree(input_data_dir)

    generate_test_data(input_data_dir)

    results = []

    for num_threads in THREAD_COUNTS:
        gil_output_file = output_root_dir / f"output_gil_{num_threads}.parquet"
        nogil_output_file = output_root_dir / f"output_nogil_{num_threads}.parquet"

        gil_seconds = run_final_benchmark(input_data_dir, gil_output_file, num_threads, PYTHON_GIL_EXEC)
        nogil_seconds = run_final_benchmark(input_data_dir, nogil_output_file, num_threads, PYTHON_NOGIL_EXEC)
        
        results.append({
            "threads": num_threads,
            "gil_seconds": gil_seconds,
            "nogil_seconds": nogil_seconds
        })
        
        # Clean up output files
        if gil_output_file.exists():
            os.remove(gil_output_file)
        if nogil_output_file.exists():
            os.remove(nogil_output_file)


    # Save results to CSV
    df = pd.DataFrame(results)
    csv_path = output_root_dir / "threads.csv"
    df.to_csv(csv_path, index=False)
    print(f"\nBenchmark results saved to {csv_path}")

    # Generate and save plot
    plt.figure(figsize=(10, 6))
    plt.plot(df['threads'], df['gil_seconds'], marker='o', label=f'{PYTHON_GIL_EXEC} (GIL)')
    plt.plot(df['threads'], df['nogil_seconds'], marker='x', label=f'{PYTHON_NOGIL_EXEC} (No-GIL)')
    
    plt.title('Word Count Performance: GIL vs. No-GIL')
    plt.xlabel('Number of Threads')
    plt.ylabel('Execution Time (seconds)')
    plt.xscale('log', base=2)
    plt.xticks(THREAD_COUNTS, labels=[str(tc) for tc in THREAD_COUNTS])
    plt.grid(True, which="both", ls="--")
    plt.legend()
    
    svg_path = output_root_dir / "thread.svg"
    plt.savefig(svg_path)
    print(f"Performance plot saved to {svg_path}")

    # Clean up generated input data
    if input_data_dir.exists():
        shutil.rmtree(input_data_dir)
        print(f"Cleaned up temporary input data directory: {input_data_dir}")

if __name__ == "__main__":
    main()
