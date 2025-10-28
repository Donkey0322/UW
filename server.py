import grpc
import concurrent.futures
import mysql.connector
import pandas as pd
import pyarrow as pa
import pyarrow.parquet as pq
from pyarrow.fs import HadoopFileSystem
import os
import tempfile
import time
import requests

# Generated gRPC files
import lender_pb2
import lender_pb2_grpc

# Configuration
MYSQL_HOST = "mysql"
MYSQL_DATABASE = "CS544"
MYSQL_USER = "root"
MYSQL_PASSWORD = "abc"
HDFS_NAMENODE_HOST = "boss"
HDFS_NAMENODE_PORT = 9000  # Use the RPC port, not WebHDFS
HDFS_WEB_HOST = "boss"
HDFS_WEB_PORT = 9870 # WebHDFS default port
HDFS_PARQUET_PATH = "/hdma-wi-2021.parquet"
GRPC_SERVER_PORT = "5000"
HDFS_REPLICATION = 2
HDFS_BLOCK_SIZE_MB = 1  # 1 MB

HDFS_PARTITIONS_PATH_PREFIX = "/partitions"
PARTITION_HDFS_REPLICATION = 1
PARTITION_HDFS_BLOCK_SIZE_MB = 1 # 1 MB for partitioned files

class LenderServicer(lender_pb2_grpc.LenderServicer):
    def DbToHdfs(self, request, context):
        try:
            # 1. Connect to MySQL database with retry
            for attempt in range(10):
                try:
                    cnx = mysql.connector.connect(
                        host=MYSQL_HOST,
                        database=MYSQL_DATABASE,
                        user=MYSQL_USER,
                        password=MYSQL_PASSWORD
                    )
                    break
                except mysql.connector.Error as err:
                    print(f"MySQL not ready (attempt {attempt+1}/10): {err}", flush=True)
                    time.sleep(5)
            else:
                return lender_pb2.StatusString(status="MySQL not ready after multiple attempts.")

            cursor = cnx.cursor()
            print("Connected to MySQL, executing SQL query...", flush=True)

            # 2. Perform INNER JOIN and filter
            sql_query = """
            SELECT
                l.*,
                lt.loan_type_name
            FROM
                loans l
            INNER JOIN
                loan_types lt ON l.loan_type_id = lt.id
            WHERE
                l.loan_amount > 30000 AND l.loan_amount < 800000;
            """

            df = pd.read_sql(sql_query, cnx)
            cursor.close()
            cnx.close()

            if df.empty:
                return lender_pb2.StatusString(status="Error: No data found matching criteria.")

            print(f"Fetched {len(df)} rows from MySQL.", flush=True)

            # 3. Convert to PyArrow Table
            table = pa.Table.from_pandas(df)

            # 4. Write Parquet to temporary local file
            temp_file_fd, temp_file_path = tempfile.mkstemp(suffix=".parquet")
            os.close(temp_file_fd)
            pq.write_table(table, temp_file_path, compression="snappy")
            print(f"Temporary Parquet file created: {temp_file_path}", flush=True)

            # 5. Upload to HDFS using PyArrow HadoopFileSystem
            fs = HadoopFileSystem(
                host=HDFS_NAMENODE_HOST,
                port=HDFS_NAMENODE_PORT,
                replication=HDFS_REPLICATION,
                extra_conf={
                    "dfs.blocksize": str(HDFS_BLOCK_SIZE_MB * 1024 * 1024)
                }
            )  
            with open(temp_file_path, "rb") as local_file:
                with fs.open_output_stream(
                    HDFS_PARQUET_PATH,
                    buffer_size=HDFS_BLOCK_SIZE_MB * 1024 * 1024
                ) as hdfs_file:
                    hdfs_file.write(local_file.read())

            # (Optional) verify existence
            file_info = fs.get_file_info([HDFS_PARQUET_PATH])[0]
            print(f"Uploaded to HDFS at {HDFS_PARQUET_PATH} ({file_info.size} bytes)", flush=True)

            # 6. Clean up
            os.remove(temp_file_path)
            print("Local temp file removed.", flush=True)

            return lender_pb2.StatusString(status="Successfully loaded data to HDFS.")

        except mysql.connector.Error as err:
            print(f"MySQL Error: {err}", flush=True)
            return lender_pb2.StatusString(status=f"MySQL Error: {err}")
        except Exception as e:
            print(f"Unexpected error: {e}", flush=True)
            return lender_pb2.StatusString(status=f"Unexpected error: {e}")

    def BlockLocations(self, request, context):
        file_path = request.path
        webhdfs_url = (
            f"http://{HDFS_WEB_HOST}:{HDFS_WEB_PORT}/webhdfs/v1"
            f"{file_path}?op=GETFILEBLOCKLOCATIONS&offset=0&length=9223372036854775807"
        )
        block_counts = {}

        try:
            print(f"Requesting block locations for {file_path} from WebHDFS...", flush=True)
            response = requests.get(webhdfs_url)
            response.raise_for_status()
            data = response.json()

            block_locations = (data.get("BlockLocations") or {}).get("BlockLocation", [])
            if not block_locations:
                print(f"No BlockLocation found for {file_path}", flush=True)
                return lender_pb2.BlockLocationsResp(
                    block_entries={}, error=f"No BlockLocation found for {file_path}"
                )

            for block in block_locations:
                for datanode_id in block.get("hosts", []):
                    block_counts[datanode_id] = block_counts.get(datanode_id, 0) + 1

            print(f"Block counts for {file_path}: {block_counts}", flush=True)
            return lender_pb2.BlockLocationsResp(block_entries=block_counts, error="")

        except requests.exceptions.RequestException as e:
            print(f"WebHDFS API request failed: {e}", flush=True)
            return lender_pb2.BlockLocationsResp(block_entries={}, error=f"WebHDFS API request failed: {e}")
        except ValueError as e:
            print(f"Failed to parse WebHDFS JSON response: {e}", flush=True)
            return lender_pb2.BlockLocationsResp(block_entries={}, error=f"Invalid JSON: {e}")
        except Exception as e:
            print(f"Unexpected error in BlockLocations: {e}", flush=True)
            return lender_pb2.BlockLocationsResp(block_entries={}, error=f"Unexpected: {e}")

    def CalcAvgLoan(self, request, context):
        county_code = request.county_code
        partition_file_path = f"{HDFS_PARTITIONS_PATH_PREFIX}/{county_code}.parquet"

        try:
            fs_default = HadoopFileSystem(
                host=HDFS_NAMENODE_HOST,
                port=HDFS_NAMENODE_PORT
            )

            try:
                table = pq.read_table(partition_file_path, filesystem=fs_default)
                print(f"[CalcAvgLoan] Using existing partition (source=reuse) for county {county_code}: {partition_file_path}", flush=True)
                source = "reuse"
            except FileNotFoundError:
                print(f"[CalcAvgLoan] Partition file not found (source=create) for county {county_code}. Creating new one.", flush=True)
                # Read from the main Parquet file with filters
                filters = [("county_code", "=", int(county_code))]
                table = pq.read_table(HDFS_PARQUET_PATH, filesystem=fs_default, filters=filters)

                if table.num_rows == 0:
                    msg = f"No data found for county_code {county_code}"
                    print(f"[CalcAvgLoan] {msg}", flush=True)
                    return lender_pb2.CalcAvgLoanResp(avg_loan=0, source="create", error=msg)

                # Use a specific filesystem for writing with custom replication/block size
                fs_partition_write = HadoopFileSystem(
                    host=HDFS_NAMENODE_HOST,
                    port=HDFS_NAMENODE_PORT,
                    replication=PARTITION_HDFS_REPLICATION,
                    extra_conf={"dfs.blocksize": str(PARTITION_HDFS_BLOCK_SIZE_MB * 1024 * 1024)}
                )

                # Ensure the partition directory exists
                fs_partition_write.create_dir(HDFS_PARTITIONS_PATH_PREFIX, recursive=True)

                pq.write_table(
                    table,
                    partition_file_path,
                    filesystem=fs_partition_write,
                    compression="snappy"
                )
                print(f"[CalcAvgLoan] Partition file created (source=create): {partition_file_path}", flush=True)
                source = "create"
            except OSError as e:
                print(f"[CalcAvgLoan] OSError encountered (source=recreate) for county {county_code} trying to read {partition_file_path}: {e}", flush=True)
                print(f"[CalcAvgLoan] Re-reading from main file and recreating partition.", flush=True)
                # Read from the main Parquet file with filters
                filters = [("county_code", "=", int(county_code))]
                table = pq.read_table(HDFS_PARQUET_PATH, filesystem=fs_default, filters=filters)

                if table.num_rows == 0:
                    msg = f"No data found for county_code {county_code} after OSError"
                    print(f"[CalcAvgLoan] {msg}", flush=True)
                    return lender_pb2.CalcAvgLoanResp(avg_loan=0, source="recreate", error=msg)

                # Use a specific filesystem for writing with custom replication/block size
                fs_partition_write = HadoopFileSystem(
                    host=HDFS_NAMENODE_HOST,
                    port=HDFS_NAMENODE_PORT,
                    replication=PARTITION_HDFS_REPLICATION,
                    extra_conf={"dfs.blocksize": str(PARTITION_HDFS_BLOCK_SIZE_MB * 1024 * 1024)}
                )

                # Ensure the partition directory exists (idempotent)
                fs_partition_write.create_dir(HDFS_PARTITIONS_PATH_PREFIX, recursive=True)

                pq.write_table(
                    table,
                    partition_file_path,
                    filesystem=fs_partition_write,
                    compression="snappy"
                )
                print(f"[CalcAvgLoan] Partition file recreated (source=recreate): {partition_file_path}", flush=True)
                source = "recreate"


            if table.num_rows > 0:
                avg_loan = int(table["loan_amount"].to_pandas().mean())
            else:
                avg_loan = 0

            return lender_pb2.CalcAvgLoanResp(
                avg_loan=avg_loan,
                source=source,
                error=""
            )

        except FileNotFoundError:
            msg = f"File not found in HDFS for path: {HDFS_PARQUET_PATH} or {partition_file_path}"
            print(f"[CalcAvgLoan] {msg}", flush=True)
            return lender_pb2.CalcAvgLoanResp(avg_loan=0, source="error", error=msg)
        except Exception as e:
            import traceback
            tb = traceback.format_exc()
            msg = f"Error processing CalcAvgLoan for county {county_code}: {e}"
            print(f"[CalcAvgLoan] {msg}\n{tb}", flush=True)
            return lender_pb2.CalcAvgLoanResp(avg_loan=0, source="error", error=msg)

def serve():
    server = grpc.server(concurrent.futures.ThreadPoolExecutor(max_workers=10))
    lender_pb2_grpc.add_LenderServicer_to_server(LenderServicer(), server)
    server.add_insecure_port(f"[::]:{GRPC_SERVER_PORT}")
    server.start()
    print(f"gRPC Server listening on port {GRPC_SERVER_PORT}...", flush=True)
    server.wait_for_termination()

if __name__ == "__main__":
    serve()
