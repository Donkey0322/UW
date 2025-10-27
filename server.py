import grpc
import concurrent.futures
import mysql.connector
import pandas as pd
import pyarrow as pa
import pyarrow.parquet as pq
from hdfs import InsecureClient
import os
import tempfile

# Generated gRPC files
import lender_pb2
import lender_pb2_grpc

# Configuration
MYSQL_HOST = "mysql"
MYSQL_DATABASE = "CS544"
MYSQL_USER = "root"
MYSQL_PASSWORD = "abc"
HDFS_NAMENODE_HOST = "boss"
HDFS_NAMENODE_PORT = 9000
HDFS_PARQUET_PATH = "/hdma-wi-2021.parquet"
GRPC_SERVER_PORT = "50051"
HDFS_REPLICATION = 2
HDFS_BLOCK_SIZE_MB = 1 # 1 MB

class LenderServicer(lender_pb2_grpc.LenderServicer):
    def DbToHdfs(self, request, context):
        try:
            # 1. Connect to MySQL database
            cnx = mysql.connector.connect(
                host=MYSQL_HOST,
                database=MYSQL_DATABASE,
                user=MYSQL_USER,
                password=MYSQL_PASSWORD
            )
            cursor = cnx.cursor()

            # 2. Perform INNER JOIN and filter
            sql_query = """
            SELECT
                l.*,
                lt.loan_type_name
            FROM
                loans l
            INNER JOIN
                loan_type lt ON l.loan_type_id = lt.id
            WHERE
                l.loan_amount > 30000 AND l.loan_amount < 800000;
            """
            
            # Use pandas to read data directly into a DataFrame
            df = pd.read_sql(sql_query, cnx)

            # Close MySQL connection
            cursor.close()
            cnx.close()

            if df.empty:
                return lender_pb2.StatusString(status="Error: No data found matching criteria.")

            # 3. Write to /hdma-wi-2021.parquet in HDFS using PyArrow and hdfs client for block/replication
            # Convert Pandas DataFrame to PyArrow Table
            table = pa.Table.from_pandas(df)

            # Create a temporary local file for Parquet
            temp_file_fd, temp_file_path = tempfile.mkstemp(suffix=".parquet")
            os.close(temp_file_fd) # Close the file descriptor, pq.write_table will open it again

            pq.write_table(table, temp_file_path, compression='snappy') # Using snappy compression by default

            # Use the hdfs client to upload the file to HDFS with specified block size and replication
            hdfs_client = InsecureClient(f"http://{HDFS_NAMENODE_HOST}:{HDFS_NAMENODE_PORT}", user='root') # Assuming root user for HDFS
            
            with open(temp_file_path, 'rb') as reader:
                hdfs_client.write(
                    HDFS_PARQUET_PATH,
                    reader,
                    overwrite=True,
                    blocksize=HDFS_BLOCK_SIZE_MB * 1024 * 1024, # Convert MB to bytes
                    replication=HDFS_REPLICATION
                )
            
            # Clean up the local temporary file
            os.remove(temp_file_path)

            return lender_pb2.StatusString(status="Successfully loaded data to HDFS.")

        except mysql.connector.Error as err:
            print(f"MySQL Error: {err}")
            return lender_pb2.StatusString(status=f"MySQL Error: {err}")
        except Exception as e:
            print(f"An unexpected error occurred: {e}")
            return lender_pb2.StatusString(status=f"An unexpected error occurred: {e}")

def serve():
    server = grpc.server(concurrent.futures.ThreadPoolExecutor(max_workers=10))
    lender_pb2_grpc.add_LenderServicer_to_server(LenderServicer(), server)
    server.add_insecure_port(f'[::]:{GRPC_SERVER_PORT}')
    server.start()
    print(f"gRPC Server listening on port {GRPC_SERVER_PORT}...")
    server.wait_for_termination()

if __name__ == '__main__':
    serve()
