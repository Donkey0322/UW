import grpc

import property_lookup_pb2
import property_lookup_pb2_grpc

def run():
    # Connect to the gRPC server on localhost:5000
    with grpc.insecure_channel('localhost:5000') as channel:
        stub = property_lookup_pb2_grpc.PropertyLookupStub(channel)

        # Sample zip code and limit
        sample_zip = 12345  # Replace with a zip code you expect in addresses.csv.gz
        sample_limit = 5

        print(f"Attempting to lookup zip code: {sample_zip} with limit: {sample_limit}")
        try:
            response = stub.LookupByZip(property_lookup_pb2.ZipRequest(zip=sample_zip, limit=sample_limit))
            print(response.addresses)
            if response.addresses:
                print(f"Addresses found for zip code {sample_zip}:")
                for address in response.addresses:
                    print(f"- {address}")
            else:
                print(f"No addresses found for zip code {sample_zip}.")
        except grpc.RpcError as e:
            print(f"Could not connect to gRPC server or an RPC error occurred: {e}")
        except Exception as e:
            print(f"An unexpected error occurred: {e}")

if __name__ == '__main__':
    run()
