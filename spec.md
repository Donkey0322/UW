# Concurrent Word Count Specification

## 1. Scope

This document specifies a Python program that performs multi-threaded word counting.
The program reads .txt.gz files from a given directory, counts words in a case-insensitive manner, and outputs both per-file and total counts.
The output format depends on the file extension and supports CSV, Parquet, and Arrow.

## 2. Command-line & Task

`python3 PROGRAM_NAME <input_directory> <output_file> <threads>`

### Arguments:
1. \<input_directory>– Directory containing compressed text files (.txt.gz)
2. \<output_file> – Output path; format determined by file extension:
    * .csv → CSV format
    * .parquet → Parquet format
	* .arrow → Arrow IPC format
3. \<threads> – Number of worker threads (positive integer)

### Behavior:
* Only .txt.gz files in <input_directory> are processed.
* Each file is processed by exactly one thread.
* Print progress messages:
    * On start: start \<filename>
    * On finish: finish \<filename>
(The filename should not include the directory path.)

## Dependencies and Environment
* Standard libraries (maybe): threading, queue, gzip, pathlib, collections, csv, argparse
* Third-party libraries: pyarrow>=15 (for Parquet and Arrow outputs)

### Notes:
* CSV can be written using the standard csv module.
* Parquet and Arrow output require pyarrow.


## Word Parsing Rules
* Ignore case (convert all words to lowercase).
* Split on any whitespace (str.split()); ignore punctuation.

## Output Table Structure

### Column:
1. word: the word (string)
2. count: total occurrences across all files
3. One column per file, named exactly as the file (e.g., file1.gz, not including directories)

## Concurrency Design and Data Structures

### Work Assignment
* Use a shared queue.Queue() containing file paths.
* Spawn the specified number of worker threads.
* Each worker retrieves one file path at a time and processes it until the queue is empty.

### Per-file Counting
* Each worker reads one .txt.gz file line by line.
* The file should be read incrementally (for example, line by line), and the thread should maintain a local data structure to record word frequencies.
* After the file has been fully processed, the local results are merged into shared global structures that store overall and per-file counts.

### Shared Structures
* total_counts: total word frequencies across all files
* file_counts: dict[str, Counter] – mapping from filename to per-file counts
* lock: threading.Lock() – for safe concurrent access

### Locking Policy
* Do not hold the lock during file I/O or local counting.
* Acquire the lock only when merging local results to the shared data.

#### Note
* Do not hold locks during I/O.
* Merge results only after local counting completes.

## Example Workflow
1. List all .txt.gz files in the input directory.
2. Add file paths to a shared queue.
3. Start N worker threads.
4. Each worker:
    * Prints start file.gz
	* Reads the file line by line, splits text into words, and updates a local counter.
	* Merges local results under lock
	* Prints finish file.gz
5. Main thread waits for all workers to finish.
6. Combines counts into a structured table and writes to the specified output format.