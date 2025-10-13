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
import numpy as np

try:
    import pyarrow as pa
    import pyarrow.csv as pacsv
    import pyarrow.parquet as pq
except ImportError:
    print("Error: pyarrow is not installed. Please install it with 'pip install pyarrow>=15'", file=sys.stderr)
    sys.exit(1)


# Configuration constants
NUM_FILES = 256
WORDS_PER_FILE = 1_000_000
VOCAB_SIZE = 1_000
VOCABULARY = [f"word{i}" for i in range(VOCAB_SIZE)]
FINAL_PROGRAM_PATH = "final.py" # Path to the final.py script
PYTHON_EXEC = "python3.13" # The Python interpreter to use for running final.py
DEFAULT_THREADS_FOR_FINAL = 8 # Number of threads to use when generating output files with final.py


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

def run_final(input_dir: pathlib.Path, output_file: pathlib.Path, num_threads: int):
    """
    Runs final.py with the specified parameters to generate an output file.
    """
    command = [
        PYTHON_EXEC,
        FINAL_PROGRAM_PATH,
        str(input_dir),
        str(output_file),
        str(num_threads)
    ]
    
    print(f"Generating {output_file.suffix} output using {FINAL_PROGRAM_PATH} with {num_threads} threads...")
    try:
        subprocess.run(command, capture_output=True, text=True, check=True)
    except subprocess.CalledProcessError as e:
        print(f"Error running command: {' '.join(command)}", file=sys.stderr)
        print(f"stdout: {e.stdout}", file=sys.stderr)
        print(f"stderr: {e.stderr}", file=sys.stderr)
        sys.exit(1)
    print(f"  Finished generating {output_file.name}.")

def read_and_sum_parquet_pa(filepath: pathlib.Path) -> float:
    """ParquetFile + column pruning + combine_chunks + NumPy sum."""
    pf = pq.ParquetFile(str(filepath), memory_map=True)
    t0 = time.perf_counter()
    tbl = pf.read(columns=["count"])
    arr = tbl.column(0).combine_chunks().to_numpy(zero_copy_only=False)
    total = np.sum(arr)
    dt = time.perf_counter() - t0
    print(f"  Read Parquet (pyarrow): {dt:.4f} seconds (sum: {total})")
    return dt

def read_and_sum_arrow(filepath: pathlib.Path) -> float:
    """Reads the 'count' column from an Arrow file using memory mapping and sums it."""
    start_time = time.perf_counter()
    with pa.memory_map(str(filepath), 'r') as source:
        reader = pa.ipc.open_file(source)
        table = reader.read_all()
    # Assuming 'count' is the second column if we don't know its name, or by name if schema is known.
    # final.py outputs "word", "count", then filenames. So 'count' is at index 1.
    total_sum = table.column("count").to_numpy().sum()
    end_time = time.perf_counter()
    print(f"  Read Arrow (memory map): {end_time - start_time:.4f} seconds (sum: {total_sum})")
    return end_time - start_time

def read_and_sum_csv(filepath: pathlib.Path) -> float:
    """Reads a CSV file, extracting the 'count' column, and sums it."""
    start_time = time.perf_counter()
    # Read only the 'count' column. Assuming 'count' is present in header.
    table = pacsv.read_csv(filepath, convert_options=pacsv.ConvertOptions(include_columns=["count"]))
    total_sum = table.column("count").to_numpy().sum()
    end_time = time.perf_counter()
    print(f"  Read CSV: {end_time - start_time:.4f} seconds (sum: {total_sum})")
    return end_time - start_time

def main():
    parser = argparse.ArgumentParser(
        description="Benchmark read performance of different output formats from app/final.py."
    )
    parser.add_argument('output_directory', type=str,
                        help="Directory to store generated data, results CSV, and plot SVG.")
    args = parser.parse_args()

    output_root_dir = pathlib.Path(args.output_directory)
    output_root_dir.mkdir(parents=True, exist_ok=True)

    input_data_dir = output_root_dir / "input_data_for_formats"
    
    # Clean up previous input data if it exists
    if input_data_dir.exists():
        shutil.rmtree(input_data_dir)

    generate_test_data(input_data_dir)

    # Define output formats and their respective readers
    format_benchmarks = {
        "csv": {
            "extension": ".csv",
            "reader": read_and_sum_csv,
            "filepath": output_root_dir / "word_counts.csv"
        },
        "parquet": {
            "extension": ".parquet",
            "reader": read_and_sum_parquet_pa,
            "filepath": output_root_dir / "word_counts.parquet"
        },
        "arrow": {
            "extension": ".arrow",
            "reader": read_and_sum_arrow,
            "filepath": output_root_dir / "word_counts.arrow"
        },
    }

    # Generate output files using final.py
    print("\n--- Generating output files with final.py ---")
    for fmt_name, config in format_benchmarks.items():
        run_final(input_data_dir, config["filepath"], DEFAULT_THREADS_FOR_FINAL)

    # Measure read performance
    print("\n--- Benchmarking read performance ---")
    read_results = []
    for fmt_name, config in format_benchmarks.items():
        print(f"Benchmarking {fmt_name} read performance...")
        read_seconds = config["reader"](config["filepath"])
        read_results.append({
            "format": fmt_name,
            "read_seconds": read_seconds
        })

    # Save results to CSV
    df = pd.DataFrame(read_results)
    csv_path = output_root_dir / "formats.csv"
    df.to_csv(csv_path, index=False)
    print(f"\nBenchmark results saved to {csv_path}")

    # Generate and save plot
    plt.figure(figsize=(8, 6))
    plt.bar(df['format'], df['read_seconds'], color=['skyblue', 'lightcoral', 'lightgreen'])
    
    plt.title('Word Count Output Format Read Performance')
    plt.xlabel('Format')
    plt.ylabel('Read Time (seconds)')
    plt.grid(axis='y', linestyle='--')
    
    svg_path = output_root_dir / "formats.svg"
    plt.savefig(svg_path)
    print(f"Performance plot saved to {svg_path}")

    # Clean up generated input data and output files
    print("\n--- Cleaning up temporary files ---")
    if input_data_dir.exists():
        shutil.rmtree(input_data_dir)
        print(f"Removed temporary input data directory: {input_data_dir}")
    
    for fmt_name, config in format_benchmarks.items():
        if config["filepath"].exists():
            os.remove(config["filepath"])
            print(f"Removed generated output file: {config['filepath'].name}")

if __name__ == "__main__":
    main()
