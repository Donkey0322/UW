#!/usr/bin/env python3
"""
Concurrent Word Count program that reads .txt.gz files from a directory,
counts words, and outputs the results in CSV, Parquet, or Arrow format.
"""

import argparse
import collections
import gzip
import pathlib
import queue
import sys
import threading

try:
    import pyarrow as pa
    import pyarrow.csv as pacsv
    import pyarrow.parquet as pq
except ImportError:
    print("Error: pyarrow is not installed. Please install it with 'pip install pyarrow>=15'", file=sys.stderr)
    sys.exit(1)


def worker(work_queue, total_counts, file_counts, lock):
    """
    Worker thread function to process files from the queue.
    Reads a gzipped text file, counts words, and updates shared counters.
    """
    while True:
        try:
            filepath = work_queue.get_nowait()
        except queue.Empty:
            return  # No more work

        filename = filepath.name
        print(f"start {filename}")

        local_counts = collections.Counter()
        try:
            with gzip.open(filepath, 'rt', encoding='utf-8') as f:
                for line in f:
                    # Per spec: ignore case, split on any whitespace
                    words = line.lower().split()
                    local_counts.update(words)
        except Exception as e:
            print(f"Error processing file {filename}: {e}", file=sys.stderr)
            continue  # Continue to next file if one fails

        with lock:
            total_counts.update(local_counts)
            file_counts[filename] = local_counts

        print(f"finish {filename}")


def prepare_data_table(total_counts, file_counts, filenames):
    """
    Prepares word count data into a pyarrow Table for output.
    """
    # For deterministic column order
    sorted_filenames = sorted(filenames)
    all_words = sorted(total_counts.keys())

    # Build columns as lists of values
    word_column = all_words
    total_count_column = [total_counts[word] for word in all_words]

    data_dict = {
        'word': word_column,
        'count': total_count_column,
    }

    for filename in sorted_filenames:
        counts_for_file = file_counts.get(filename, collections.Counter())
        data_dict[filename] = [counts_for_file.get(word, 0) for word in all_words]

    return pa.Table.from_pydict(data_dict)


def main():
    """
    Main function to set up and run the concurrent word count program.
    """
    parser = argparse.ArgumentParser(
        description="A Python program that performs multi-threaded word counting."
    )
    parser.add_argument('input_directory', type=str,
                        help="Directory containing compressed text files (.txt.gz)")
    parser.add_argument('output_file', type=str,
                        help="Output path; format determined by extension (.csv, .parquet, .arrow)")
    parser.add_argument('threads', type=int,
                        help="Number of worker threads (positive integer)")
    args = parser.parse_args()

    input_dir = pathlib.Path(args.input_directory)
    output_file = pathlib.Path(args.output_file)
    num_threads = args.threads

    if not input_dir.is_dir():
        print(f"Error: Input directory not found: {input_dir}", file=sys.stderr)
        sys.exit(1)

    if num_threads <= 0:
        print("Error: Number of threads must be a positive integer.", file=sys.stderr)
        sys.exit(1)

    # Find all .txt.gz files to be processed
    files_to_process = list(input_dir.glob('*.txt.gz'))
    if not files_to_process:
        print("No .txt.gz files found in the specified directory.", file=sys.stderr)
        sys.exit(0)

    # Shared resources for threads
    work_queue = queue.Queue()
    for f in files_to_process:
        work_queue.put(f)

    total_counts = collections.Counter()
    file_counts = {}
    lock = threading.Lock()

    # Create and start worker threads
    threads = []
    for _ in range(num_threads):
        thread = threading.Thread(
            target=worker,
            args=(work_queue, total_counts, file_counts, lock)
        )
        threads.append(thread)
        thread.start()

    # Wait for all worker threads to complete
    for thread in threads:
        thread.join()

    # Combine counts into a structured table and write to output
    filenames = [f.name for f in files_to_process]
    table = prepare_data_table(total_counts, file_counts, filenames)

    output_suffix = output_file.suffix.lower()
    try:
        if output_suffix == '.csv':
            pacsv.write_csv(table, str(output_file))
        elif output_suffix == '.parquet':
            pq.write_table(table, str(output_file))
        elif output_suffix == '.arrow':
            with pa.OSFile(str(output_file), 'wb') as sink:
                with pa.ipc.new_file(sink, table.schema) as writer:
                    writer.write_table(table)
        else:
            print(f"Error: Unsupported output file format: {output_suffix}", file=sys.stderr)
            sys.exit(1)
    except Exception as e:
        print(f"Error writing output file {output_file}: {e}", file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
