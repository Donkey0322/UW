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
            fs = HadoopFileSystem(host=HDFS_NAMENODE_HOST, port=HDFS_NAMENODE_PORT)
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
        file_path = request.file_path
        webhdfs_url = (
            f"http://{HDFS_WEB_HOST}:{HDFS_WEB_PORT}/webhdfs/v1"
            f"{file_path}?op=GETFILEBLOCKLOCATIONS"
        )
        block_counts = {}

        try:
            print(f"Requesting block locations for {file_path} from WebHDFS...", flush=True)
            response = requests.get(webhdfs_url)
            response.raise_for_status() # Raise an exception for HTTP errors (4xx or 5xx)

            data = response.json()
            file_status = data.get("FileStatus")

            if not file_status:
                print(f"Error: 'FileStatus' not found in WebHDFS response for {file_path}", flush=True)
                return lender_pb2.BlockLocationsResp(
                    error_message=f"Error: 'FileStatus' not found for {file_path}"
                )

            block_locations = file_status.get("BlockLocations")

            if not block_locations:
                print(f"Error: No block locations found for {file_path}", flush=True)
                return lender_pb2.BlockLocationsResp(
                    error_message=f"Error: No block locations found for {file_path}"
                )

            for block in block_locations:
                for datanode_info in block.get("locations", []):
                    datanode_id = datanode_info.get("datanodeUuid")
                    if datanode_id:
                        block_counts[datanode_id] = block_counts.get(datanode_id, 0) + 1
            
            print(f"Block counts for {file_path}: {block_counts}", flush=True)
            return lender_pb2.BlockLocationsResp(block_counts=block_counts)

        except requests.exceptions.RequestException as e:
            print(f"WebHDFS API request failed: {e}", flush=True)
            return lender_pb2.BlockLocationsResp(
                error_message=f"WebHDFS API request failed: {e}"
            )
        except ValueError as e: # For JSON decoding errors
            print(f"Failed to parse WebHDFS JSON response: {e}", flush=True)
            return lender_pb2.BlockLocationsResp(
                error_message=f"Failed to parse WebHDFS JSON response: {e}"
            )
        except Exception as e:
            print(f"Unexpected error in BlockLocations: {e}", flush=True)
            return lender_pb2.BlockLocationsResp(
                error_message=f"Unexpected error in BlockLocations: {e}"
            )

def serve():
    server = grpc.server(concurrent.futures.ThreadPoolExecutor(max_workers=10))
    lender_pb2_grpc.add_LenderServicer_to_server(LenderServicer(), server)
    server.add_insecure_port(f"[::]:{GRPC_SERVER_PORT}")
    server.start()
    print(f"gRPC Server listening on port {GRPC_SERVER_PORT}...", flush=True)
    server.wait_for_termination()

if __name__ == "__main__":
    serve()
