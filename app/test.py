import subprocess
import os
import pathlib
import pytest
import gzip
import collections
import sys

import pyarrow as pa
import pyarrow.csv as pacsv
import pyarrow.parquet as pq

# Determine which program to test based on the environment variable
# Default to app/final.py for convenience if PROGRAM is not set
PROGRAM = os.environ.get("PROGRAM", "app/final.py")
PYTHON_EXEC = "python3.13" # The Dockerfile ensures this is available and has pip packages

# Helper to create dummy gzipped text files
def create_gzipped_file(filepath, content):
    with gzip.open(filepath, 'wt', encoding='utf-8') as f:
        f.write(content)

# Helper to read and verify output files
def read_and_verify_output(output_path, expected_total_counts, expected_file_counts, all_filenames):
    output_suffix = output_path.suffix.lower()
    table = None

    if output_suffix == '.csv':
        # Using pyarrow.csv to read, which is robust and matches final.py's writing approach
        parse_options = pacsv.ParseOptions(delimiter=',')
        read_options = pacsv.ReadOptions(autogenerate_column_names=False)
        convert_options = pacsv.ConvertOptions(column_types={
            'word': pa.string()
        })
        table = pacsv.read_csv(output_path, read_options=read_options, parse_options=parse_options, convert_options=convert_options)
    elif output_suffix == '.parquet':
        table = pq.read_table(output_path)
    elif output_suffix == '.arrow':
        with pa.ipc.open_file(output_path) as reader:
            table = reader.read_all()
    else:
        raise ValueError(f"Unsupported output format for verification: {output_suffix}")

    # For consistent comparison, we create an expected PyArrow Table
    # Ensure word order and file column order are consistent for comparison
    sorted_all_words = sorted(expected_total_counts.keys())
    sorted_all_filenames = sorted(all_filenames)

    expected_data_dict = {
        'word': sorted_all_words,
        'count': [expected_total_counts[word] for word in sorted_all_words],
    }
    for filename in sorted_all_filenames:
        counts_for_file = expected_file_counts.get(filename, collections.Counter())
        expected_data_dict[filename] = [counts_for_file.get(word, 0) for word in sorted_all_words]

    expected_table = pa.Table.from_pydict(expected_data_dict)

    # Compare schema and content
    assert table.schema.equals(expected_table.schema), "Output table schema does not match expected schema"
    assert table.equals(expected_table), "Output table content does not match expected content"


@pytest.fixture
def setup_test_files(tmp_path):
    input_dir = tmp_path / "inputs"
    input_dir.mkdir()

    file1_path = input_dir / "file1.txt.gz"
    create_gzipped_file(file1_path, "Hello world.\nThis is a test.\nWorld test.")

    file2_path = input_dir / "file2.txt.gz"
    create_gzipped_file(file2_path, "Another test.\nHello again.")

    # Expected word counts (case-insensitive, whitespace-split)
    expected_total_counts = collections.Counter({
        'hello': 2, 'world': 2, 'this': 1, 'is': 1, 'a': 1, 'test': 3, 'another': 1, 'again': 1
    })

    expected_file_counts = {
        "file1.txt.gz": collections.Counter({'hello': 1, 'world': 2, 'this': 1, 'is': 1, 'a': 1, 'test': 2}),
        "file2.txt.gz": collections.Counter({'another': 1, 'test': 1, 'hello': 1, 'again': 1})
    }
    
    # Ensure filenames are sorted for deterministic column order in expected table
    all_filenames = sorted([file1_path.name, file2_path.name])

    output_dir = tmp_path / "outputs"
    output_dir.mkdir()

    return input_dir, output_dir, expected_total_counts, expected_file_counts, all_filenames

# Test 1: Parameterized functional correctness test for various formats and thread counts
# This will count as 6 individual tests.
@pytest.mark.parametrize("output_format, num_threads", [
    (".csv", 1), (".parquet", 1), (".arrow", 1),
    (".csv", 4), (".parquet", 4), (".arrow", 4),
])
def test_functional_correctness(setup_test_files, output_format, num_threads):
    input_dir, output_dir, expected_total_counts, expected_file_counts, all_filenames = setup_test_files
    output_file = output_dir / f"output{output_format}"

    cmd = [PYTHON_EXEC, PROGRAM, str(input_dir), str(output_file), str(num_threads)]
    result = subprocess.run(cmd, capture_output=True, text=True, check=False)

    assert result.returncode == 0, f"Program '{PROGRAM}' exited with error (stdout:\n{result.stdout}\nstderr:\n{result.stderr})"
    assert output_file.exists(), f"Output file {output_file} not created by '{PROGRAM}'"
    
    read_and_verify_output(output_file, expected_total_counts, expected_file_counts, all_filenames)


# Test 2: Handles empty input directory
def test_empty_input_directory(tmp_path):
    input_dir = tmp_path / "inputs_empty"
    input_dir.mkdir()
    output_dir = tmp_path / "outputs"
    output_dir.mkdir()
    output_file = output_dir / "output.csv"

    cmd = [PYTHON_EXEC, PROGRAM, str(input_dir), str(output_file), "1"]
    result = subprocess.run(cmd, capture_output=True, text=True, check=False)

    assert result.returncode == 0, f"Program '{PROGRAM}' exited with error: {result.stderr}"
    assert "No .txt.gz files found" in (result.stderr + result.stdout), \
           f"Expected 'No .txt.gz files found' message not found in output of '{PROGRAM}'"
    assert not output_file.exists(), "Output file created for empty input directory"


# Test 3: Handles unsupported output format
def test_unsupported_output_format(setup_test_files):
    input_dir, output_dir, _, _, _ = setup_test_files
    output_file = output_dir / "output.txt" # Unsupported extension

    cmd = [PYTHON_EXEC, PROGRAM, str(input_dir), str(output_file), "1"]
    result = subprocess.run(cmd, capture_output=True, text=True, check=False)

    assert result.returncode != 0, f"Program '{PROGRAM}' unexpectedly succeeded with unsupported format"
    assert "Unsupported output file extension" in (result.stderr + result.stdout) or \
           "Unsupported output file format" in (result.stderr + result.stdout), \
           f"Expected unsupported format error message not found in output of '{PROGRAM}'"
    assert not output_file.exists(), "Output file created for unsupported format"


# Test 4: Verify progress messages go to stdout (final.py expects this to pass, flash.py to fail)
def test_progress_messages_to_stdout(setup_test_files):
    input_dir, output_dir, _, _, _ = setup_test_files
    output_file = output_dir / "output.csv"
    
    cmd = [PYTHON_EXEC, PROGRAM, str(input_dir), str(output_file), "1"]
    result = subprocess.run(cmd, capture_output=True, text=True, check=False)

    assert result.returncode == 0, f"Program '{PROGRAM}' exited with error: {result.stderr}"
    # Check that "start" and "finish" messages are in stdout
    assert "start file1.txt.gz" in result.stdout, f"Expected 'start file1.txt.gz' in stdout for '{PROGRAM}'"
    assert "finish file1.txt.gz" in result.stdout, f"Expected 'finish file1.txt.gz' in stdout for '{PROGRAM}'"
    # And not in stderr (this is the key difference for flash.py to fail)
    assert "start file1.txt.gz" not in result.stderr, f"Unexpected 'start file1.txt.gz' in stderr for '{PROGRAM}'"
    assert "finish file1.txt.gz" not in result.stderr, f"Unexpected 'finish file1.txt.gz' in stderr for '{PROGRAM}'"
