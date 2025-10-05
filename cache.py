import os
import grpc
from flask import Flask, request, jsonify
from itertools import cycle
from typing import List
import time

import property_lookup_pb2
import property_lookup_pb2_grpc

app = Flask(__name__)

# Read PROJECT from environment variable
PROJECT = os.environ.get("PROJECT", "p2")
if not PROJECT:
    raise ValueError("PROJECT environment variable is not set.")

# gRPC server addresses
GRPC_SERVER_ADDRESSES = [
    (f"{PROJECT}-dataset-1:5000", "1"),
    (f"{PROJECT}-dataset-2:5000", "2"),
]

# Initialize gRPC channels
grpc_channels: List[grpc.Channel] = []
grpc_stubs: List[property_lookup_pb2_grpc.PropertyLookupStub] = []
for host, tag in GRPC_SERVER_ADDRESSES:
    channel = grpc.insecure_channel(host)
    grpc_stubs.append(property_lookup_pb2_grpc.PropertyLookupStub(channel))
    grpc_channels.append(channel)

# Create a cycler for round-robin server selection
server_cycler = cycle(enumerate(grpc_channels))

@app.route('/lookup/<int:zipcode>', methods=['GET'])
def lookup_by_zip(zipcode):
    try:
        z = int(zipcode)
    except ValueError:
        return jsonify({"addrs": [], "source": None, "error": "invalid zipcode"}), 400
    
    limit = request.args.get('limit', type=int, default=10)
    if limit <= 0:
        return jsonify({"addrs": [], "source": None, "error": "Limit must be a positive integer"}), 400

    response_data = {
        "addrs": [],
        "source": None,
        "error": None
    }

    MAX_ATTEMPTS = 5
    start_idx, _ = next(server_cycler)
    for attempt in range(1, MAX_ATTEMPTS + 1):
        server_idx = (start_idx + attempt - 1) % len(GRPC_SERVER_ADDRESSES)
        server_name, tag = GRPC_SERVER_ADDRESSES[server_idx]
        stub = grpc_stubs[server_idx]

        print(f"Attempt {attempt}/{MAX_ATTEMPTS}: Looking up zipcode {z} with limit {limit} on server {server_name}")
        try:
            grpc_request = property_lookup_pb2.ZipRequest(zip=z, limit=limit)
            # Add a timeout for gRPC calls
            grpc_response = stub.LookupByZip(grpc_request, timeout=5) 
            response_data["addrs"] = list(grpc_response.addresses) # Convert repeated field to list
            response_data["source"] = tag
            return jsonify(response_data), 200
        except grpc.RpcError as e:
            error_message = f"gRPC Error from {server_name} on attempt {attempt}: {e.details}"
            app.logger.warning(error_message)
            response_data["error"] = error_message # Keep track of the last error
            
            if attempt < MAX_ATTEMPTS:
                time.sleep(0.1) # Wait 100ms before retrying
            # The server_cycler will naturally move to the next server on the next iteration
        except Exception as e:
            error_message = f"Unexpected error from {server_name} on attempt {attempt}: {str(e)}"
            app.logger.error(error_message)
            response_data["error"] = error_message # Keep track of the last error

            if attempt < MAX_ATTEMPTS:
                time.sleep(0.1) # Wait 100ms before retrying

    # If all attempts failed, return the last encountered error
    if response_data["error"] is None:
        response_data["error"] = "No gRPC servers available or responded after multiple attempts."
    return jsonify(response_data), 500

if __name__ == '__main__':
    # Flask development server runs on 0.0.0.0:8080
    app.run(host='0.0.0.0', port=8080, debug=False, threaded=False)
