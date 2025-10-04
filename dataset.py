import grpc
import pandas as pd
from concurrent import futures
from collections import defaultdict

import property_lookup_pb2
import property_lookup_pb2_grpc

class PropertyLookupServicer(property_lookup_pb2_grpc.PropertyLookupServicer):
    """
    gRPC servicer for property lookup. Loads and pre-processes address data
    for efficient zip code lookups. Addresses are returned as strings.
    """
    def __init__(self, addresses_file_path="addresses.csv.gz"):
        self.zip_to_addresses = defaultdict(list)
        self._load_and_preprocess_data(addresses_file_path)

    def _load_and_preprocess_data(self, file_path):
        print(f"Loading and preprocessing data from {file_path}...")
        try:
            df = pd.read_csv(file_path, compression="gzip")

            # Validate expected columns are present
            required = ["ZipCode", "Address"]
            missing = [c for c in required if c not in df.columns]
            if missing:
                raise ValueError(f"Missing columns: {missing}. Found columns: {list(df.columns)}")

            df = df[required].copy(deep=False)
            if isinstance(df, pd.DataFrame):
                df = df.copy(deep=False)
            else:
                raise ValueError(f"Expected DataFrame, got {type(df)}")
            
            df = df.dropna()
            df["ZipCode"] = pd.to_numeric(df["ZipCode"], errors="coerce")
            df["ZipCode"] = df["ZipCode"].dropna().astype(int)
            df["Address"] = df["Address"].astype(str).str.strip()
            df = df[df["Address"] != ""]
            
            if isinstance(df, pd.DataFrame):
                df = df.copy(deep=False)
            else:
                raise ValueError(f"Expected DataFrame, got {type(df)}")
            
            df = df.sort_values(["ZipCode", "Address"], kind="mergesort")
            
            self.zip_to_addresses.clear()
            
            for z, sub in df.groupby("ZipCode", sort=True):
                self.zip_to_addresses[int(z)] = sub["Address"].tolist() # pyright: ignore[reportArgumentType]

            total = sum(len(v) for v in self.zip_to_addresses.values())
            print(f"Data preprocessed successfully. {total} addresses across {len(self.zip_to_addresses)} zip codes.")
        except FileNotFoundError:
            print(f"Error: {file_path} not found. Please ensure it's in the correct directory.")
            # Handle server shutdown or provide dummy data
        except Exception as e:
            print(f"An error occurred during data loading: {e}")
            # Handle error appropriately

    def LookupByZip(self, request, context):
        zip_code = int(request.zip) # Ensure zip_code is a string for dictionary lookup
        limit = request.limit

        addresses_for_zip = self.zip_to_addresses.get(zip_code, [])
        print(addresses_for_zip)
        # Return only the first 'limit' addresses
        result_addresses = addresses_for_zip[:limit]

        # Return an AddressResponse message with a list of strings
        return property_lookup_pb2.AddressResponse(addresses=result_addresses)

def serve():
    server = grpc.server(futures.ThreadPoolExecutor(max_workers=10))
    property_lookup_pb2_grpc.add_PropertyLookupServicer_to_server(
        PropertyLookupServicer(), server
    )
    server.add_insecure_port('[::]:5000')
    print("Starting gRPC server on 0.0.0.0:5000")
    server.start()
    server.wait_for_termination()

if __name__ == '__main__':
    serve()
