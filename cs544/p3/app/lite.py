import sys
import gzip
import threading
import queue
import collections
import csv
import pathlib
import argparse
import pyarrow as pa
import pyarrow.parquet as pq

def worker(work_queue, total_counts, file_counts, lock):
    """Worker thread function to process files from the work queue."""
    while True:
        try:
            file_path = work_queue.get_nowait()
        except queue.Empty:
            break

        filename = file_path.name
        print(f"start {filename}")

        local_counts = collections.Counter()
        try:
            with gzip.open(file_path, 'rt', encoding='utf-8') as f:
                for line in f:
                    words = line.lower().split()
                    for word in words:
                        # Basic punctuation removal - can be improved
                        cleaned_word = ''.join(filter(str.isalnum, word))
                        if cleaned_word:
                            local_counts[cleaned_word] += 1
        except Exception as e:
            print(f"Error processing {filename}: {e}")
            work_queue.task_done()
            continue

        with lock:
            for word, count in local_counts.items():
                total_counts[word] += count
                file_counts[filename][word] += count

        print(f"finish {filename}")
        work_queue.task_done()

def prepare_data_table(total_counts, file_counts, all_filenames):
    """Prepares the data table for output."""
    # Get all unique words from total_counts
    all_words = sorted(total_counts.keys())

    # Create data for the table
    data = []
    for word in all_words:
        row = {'word': word, 'count': total_counts[word]}
        for filename in all_filenames:
            row[filename] = file_counts[filename].get(word, 0)
        data.append(row)

    return data

def write_output(table_data, output_file_path, output_format):
    """Writes the data table to the specified output format."""
    output_path = pathlib.Path(output_file_path)
    output_path.parent.mkdir(parents=True, exist_ok=True)

    if output_format == 'csv':
        with open(output_path, 'w', newline='', encoding='utf-8') as csvfile:
            if not table_data:
                return
            fieldnames = table_data[0].keys()
            writer = csv.DictWriter(csvfile, fieldnames=fieldnames)
            writer.writeheader()
            writer.writerows(table_data)
    elif output_format == 'parquet':
        if not table_data:
            return
        table = pa.Table.from_pylist(table_data)
        pq.write_table(table, str(output_path))
    elif output_format == 'arrow':
        if not table_data:
            return
        table = pa.Table.from_pylist(table_data)
        with pa.ipc.RecordBatchFileWriter(str(output_path), table.schema) as writer:
            writer.write_table(table)
    else:
        raise ValueError(f"Unsupported output format: {output_format}")

def main():
    parser = argparse.ArgumentParser(description="Concurrent Word Count Program")
    parser.add_argument("input_directory", help="Directory containing compressed text files (.txt.gz)")
    parser.add_argument("output_file", help="Output path; format determined by file extension (.csv, .parquet, .arrow)")
    parser.add_argument("threads", type=int, help="Number of worker threads (positive integer)")
    args = parser.parse_args()

    input_dir = pathlib.Path(args.input_directory)
    output_file = args.output_file
    num_threads = args.threads

    if not input_dir.is_dir():
        print(f"Error: Input directory '{input_dir}' not found or is not a directory.")
        sys.exit(1)

    if num_threads <= 0:
        print("Error: Number of threads must be a positive integer.")
        sys.exit(1)

    output_format = output_file.split('.')[-1].lower()
    supported_formats = ['csv', 'parquet', 'arrow']
    if output_format not in supported_formats:
        print(f"Error: Unsupported output format '{output_format}'. Supported formats are: {', '.join(supported_formats)}")
        sys.exit(1)

    work_queue = queue.Queue()
    total_counts = collections.Counter()
    file_counts = collections.defaultdict(collections.Counter)
    lock = threading.Lock()

    # Find all .txt.gz files and add them to the queue
    all_filenames = []
    for file_path in input_dir.glob('*.txt.gz'):
        work_queue.put(file_path)
        all_filenames.append(file_path.name)

    if not all_filenames:
        print(f"No .txt.gz files found in '{input_dir}'. Exiting.")
        sys.exit(0)

    # Create and start worker threads
    threads = []
    for _ in range(num_threads):
        thread = threading.Thread(target=worker, args=(work_queue, total_counts, file_counts, lock))
        thread.start()
        threads.append(thread)

    # Wait for all tasks in the queue to be processed
    work_queue.join()

    # Wait for all worker threads to finish (they should exit after queue is empty)
    for thread in threads:
        thread.join()

    # Prepare and write the output
    print("Preparing output table...")
    table_data = prepare_data_table(total_counts, file_counts, all_filenames)
    print("Writing output...")
    write_output(table_data, output_file, output_format)
    print("Processing complete.")

if __name__ == '__main__':
    main()
