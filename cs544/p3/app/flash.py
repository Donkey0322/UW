import argparse
import collections
import csv
import gzip
import pathlib
import queue
import threading
import sys

import pyarrow as pa
import pyarrow.parquet as pq

def worker(work_queue, total_counts, file_counts, lock):
    """
    Worker function to process files from the queue, count words, and merge results.
    """
    while True:
        try:
            filepath = work_queue.get(timeout=1)  # Get a file path from the queue
        except queue.Empty:
            break  # No more files in the queue

        filename = filepath.name
        print(f"start {filename}", file=sys.stderr)
        
        local_counts = collections.Counter()

        try:
            with gzip.open(filepath, 'rt', encoding='utf-8') as f:
                for line in f:
                    words = line.lower().split()
                    local_counts.update(words)
        except Exception as e:
            print(f"Error processing file {filepath}: {e}", file=sys.stderr)
            work_queue.task_done()
            continue

        with lock:
            total_counts.update(local_counts)
            file_counts[filename] = local_counts
        
        print(f"finish {filename}", file=sys.stderr)
        work_queue.task_done()

def prepare_data_table(total_counts, file_counts, all_filenames):
    """
    Prepares a pyarrow Table from the collected word counts.
    """
    all_words = sorted(total_counts.keys())
    
    # Initialize base columns
    column_data = {
        "word": all_words,
        "count": [total_counts[word] for word in all_words],
    }

    # Add per-file columns, ensuring consistent order
    for filename in all_filenames:
        column_data[filename] = [file_counts.get(filename, collections.Counter()).get(word, 0) for word in all_words]

    # Create pyarrow Table
    return pa.Table.from_pydict(column_data)

def write_output(table, output_file_path, output_format):
    """
    Writes the pyarrow Table to the specified output format.
    """
    if output_format == ".csv":
        with open(output_file_path, 'w', newline='', encoding='utf-8') as f:
            writer = csv.writer(f)
            writer.writerow(table.column_names) # Write header
            for row in table.to_pylist():
                writer.writerow([row[col] for col in table.column_names])
    elif output_format == ".parquet":
        pq.write_table(table, output_file_path)
    elif output_format == ".arrow":
        with pa.OSFile(output_file_path, 'wb') as sink:
            with pa.ipc.new_file(sink, table.schema) as writer:
                writer.write_table(table)
    else:
        raise ValueError(f"Unsupported output format: {output_format}")

def main():
    """
    Main function to parse arguments, manage threads, and coordinate the word counting process.
    """
    parser = argparse.ArgumentParser(
        description="Perform multi-threaded word counting on gzipped text files."
    )
    parser.add_argument("input_directory", type=str,
                        help="Directory containing compressed text files (.txt.gz)")
    parser.add_argument("output_file", type=str,
                        help="Output path; format determined by file extension (.csv, .parquet, .arrow)")
    parser.add_argument("threads", type=int,
                        help="Number of worker threads (positive integer)")

    args = parser.parse_args()

    input_dir = pathlib.Path(args.input_directory)
    output_path = pathlib.Path(args.output_file)
    num_threads = args.threads

    if not input_dir.is_dir():
        print(f"Error: Input directory '{input_dir}' does not exist.", file=sys.stderr)
        sys.exit(1)

    if num_threads <= 0:
        print("Error: Number of threads must be a positive integer.", file=sys.stderr)
        sys.exit(1)

    # Determine output format from file extension
    output_format = output_path.suffix
    if output_format not in [".csv", ".parquet", ".arrow"]:
        print(f"Error: Unsupported output file extension '{output_format}'. "
              "Supported formats are .csv, .parquet, .arrow.", file=sys.stderr)
        sys.exit(1)

    # Shared data structures
    work_queue = queue.Queue()
    total_counts = collections.Counter()
    file_counts = {}  # dict[filename, Counter]
    lock = threading.Lock()

    # Discover files and populate the queue
    all_filenames_in_order = []
    for filepath in sorted(input_dir.glob("*.txt.gz")):
        work_queue.put(filepath)
        all_filenames_in_order.append(filepath.name)

    if work_queue.empty():
        print(f"No .txt.gz files found in '{input_dir}'. Exiting.", file=sys.stderr)
        sys.exit(0)

    # Start worker threads
    threads = []
    for _ in range(num_threads):
        t = threading.Thread(target=worker, args=(work_queue, total_counts, file_counts, lock))
        t.start()
        threads.append(t)

    # Wait for all workers to finish
    work_queue.join()

    for t in threads:
        t.join() # Ensure all threads have truly exited

    # Prepare data table and write output
    if total_counts: # Only proceed if there are words counted
        table = prepare_data_table(total_counts, file_counts, all_filenames_in_order)
        write_output(table, output_path, output_format)
    else:
        print("No words were counted. Output file will not be created.", file=sys.stderr)

if __name__ == "__main__":
    main()
