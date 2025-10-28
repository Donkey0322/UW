import subprocess
import time
import pandas as pd
import matplotlib.pyplot as plt
import os
import sys

# --- Configuration ---
COUNTY_CODES = [55001, 55003, 55027, 55059, 55133]
HDFS_PARTITIONS_PATH = "/partitions"
NN_CONTAINER_NAME = "p4-nn-1"
SERVER_CONTAINER_NAME = "p4-server-1"
CLIENT_SCRIPT_PATH = "/usr/src/app/client.py" # Path to client.py inside the p4-server-1 container

OUTPUT_CSV_FILE = "performance_results.csv"
OUTPUT_IMG_DIR = "outputs"
OUTPUT_IMG_FILE = os.path.join(OUTPUT_IMG_DIR, "performance_analysis.png")

# --- Helper Function ---
def run_docker_command(command_parts):
    """
    Executes a Docker command and handles errors.
    Returns stdout on success, raises an exception on failure.
    """
    print(f"Executing: {' '.join(command_parts)}", flush=True)
    try:
        result = subprocess.run(
            command_parts,
            capture_output=True,
            text=True,
            check=True  # Will raise CalledProcessError for non-zero exit codes
        )
        if result.stderr:
            print(f"STDERR from command: {result.stderr}", flush=True)
        return result.stdout.strip()
    except subprocess.CalledProcessError as e:
        print(f"Command failed with exit code {e.returncode}", flush=True)
        print(f"STDOUT: {e.stdout}", flush=True)
        print(f"STDERR: {e.stderr}", flush=True)
        raise
    except FileNotFoundError:
        print(f"Error: Docker command not found. Is Docker installed and in your PATH?", flush=True)
        raise
    except Exception as e:
        print(f"An unexpected error occurred: {e}", flush=True)
        raise

# --- Main Logic ---
def main():
    create_times = []
    reuse_times = []

    # 1. Remove the /partitions directory in HDFS to ensure a fair test
    print(f"--- Cleaning HDFS partitions directory: {HDFS_PARTITIONS_PATH} ---", flush=True)
    rm_command = ["docker", "exec", NN_CONTAINER_NAME, "hdfs", "dfs", "-rm", "-r", "-f", HDFS_PARTITIONS_PATH]
    try:
        run_docker_command(rm_command)
        print("HDFS /partitions directory removed successfully.", flush=True)
    except Exception as e:
        print(f"Could not remove HDFS /partitions directory. This might be fine if it didn't exist, but check for errors: {e}", flush=True)
        # Continue as it might not exist initially, but log the issue

    print("\n--- Starting performance analysis ---", flush=True)

    # 2. Loop through county codes
    for county_code in COUNTY_CODES:
        print(f"\nTesting county {county_code}...", flush=True)
        client_command_base = [
            "docker", "exec", SERVER_CONTAINER_NAME,
            "python3", CLIENT_SCRIPT_PATH, "CalcAvgLoan", "-c", str(county_code)
        ]

        # 3. First run: "create" time
        print(f"  Testing county {county_code} (create)...", flush=True)
        start_time_create = time.monotonic()
        try:
            output_create = run_docker_command(client_command_base)
            print(f"  Client output (create): {output_create.splitlines()[-2:]}", flush=True) # Last two lines are avg_loan and source
        except Exception as e:
            print(f"  Error during 'create' for county {county_code}: {e}", flush=True)
            continue # Skip to next county if create fails
        end_time_create = time.monotonic()
        create_times.append(end_time_create - start_time_create)
        print(f"  Create time for {county_code}: {create_times[-1]:.3f} seconds", flush=True)
        
        # 3. Second run: "reuse" time
        print(f"  Testing county {county_code} (reuse)...", flush=True)
        start_time_reuse = time.monotonic()
        try:
            output_reuse = run_docker_command(client_command_base)
            print(f"  Client output (reuse): {output_reuse.splitlines()[-2:]}", flush=True) # Last two lines are avg_loan and source
        except Exception as e:
            print(f"  Error during 'reuse' for county {county_code}: {e}", flush=True)
            continue # Skip to next county if reuse fails
        end_time_reuse = time.monotonic()
        reuse_times.append(end_time_reuse - start_time_reuse)
        print(f"  Reuse time for {county_code}: {reuse_times[-1]:.3f} seconds", flush=True)

    # 4. Compute the average time for each operation type
    avg_create_time = sum(create_times) / len(create_times) if create_times else 0
    avg_reuse_time = sum(reuse_times) / len(reuse_times) if reuse_times else 0

    print("\n--- Performance Averages ---", flush=True)
    print(f"Average 'create' time: {avg_create_time:.3f} seconds", flush=True)
    print(f"Average 'reuse' time: {avg_reuse_time:.3f} seconds", flush=True)

    # 5. Save the results to a CSV file
    results_df = pd.DataFrame({
        "operation": ["create", "reuse"],
        "time": [avg_create_time, avg_reuse_time]
    })
    results_df.to_csv(OUTPUT_CSV_FILE, index=False)
    print(f"\nPerformance results saved to {OUTPUT_CSV_FILE}", flush=True)

    # 6. Generate a bar chart
    os.makedirs(OUTPUT_IMG_DIR, exist_ok=True) # Ensure output directory exists

    plt.figure(figsize=(8, 6))
    results_df.plot(x="operation", y="time", kind="bar", legend=False, rot=0)
    plt.title("Average CalcAvgLoan Performance: Create vs. Reuse")
    plt.xlabel("Operation Type")
    plt.ylabel("Average Time (seconds)")
    plt.grid(axis="y", linestyle="--", alpha=0.7)
    plt.tight_layout()
    plt.savefig(OUTPUT_IMG_FILE)
    print(f"Performance chart saved to {OUTPUT_IMG_FILE}", flush=True)

    print("\n--- Performance analysis complete ---", flush=True)

if __name__ == "__main__":
    main()
