import os
import grpc
from flask import Flask, request, jsonify
from itertools import cycle

import property_lookup_pb2
import property_lookup_pb2_grpc

app = Flask(__name__)

# Read PROJECT from environment variable
PROJECT = os.environ.get("PROJECT")
if not PROJECT:
    raise ValueError("PROJECT environment variable is not set.")

# gRPC server addresses
GRPC_SERVER_ADDRESSES = [
    f"{PROJECT}-dataset-1:5000",
    f"{PROJECT}-dataset-2:5000",
]

# Initialize gRPC channels
grpc_channels = []
for addr in GRPC_SERVER_ADDRESSES:
    channel = grpc.insecure_channel(addr)
    grpc_channels.append(channel)

# Create a cycler for round-robin server selection
server_cycler = cycle(enumerate(grpc_channels))

@app.route('/lookup/<int:zipcode>', methods=['GET'])
def lookup_by_zip(zipcode):
    limit = request.args.get('limit', type=int, default=10)

    if limit <= 0:
        return jsonify({"addrs": [], "source": "none", "error": "Limit must be a positive integer"}), 400

    response_data = {
        "addrs": [],
        "source": "none",
        "error": None
    }

    # Iterate through servers with fallback
    for _ in range(len(GRPC_SERVER_ADDRESSES)):
        server_idx, channel = next(server_cycler)
        server_name = GRPC_SERVER_ADDRESSES[server_idx]
        stub = property_lookup_pb2_grpc.PropertyLookupStub(channel)

        try:
            grpc_request = property_lookup_pb2.ZipRequest(zip=zipcode, limit=limit)
            grpc_response = stub.LookupByZip(grpc_request, timeout=5) # Add a timeout for gRPC calls
            response_data["addrs"] = list(grpc_response.addresses) # Convert repeated field to list
            response_data["source"] = server_name
            return jsonify(response_data), 200
        except grpc.RpcError as e:
            error_message = f"gRPC Error from {server_name}: {e.details}"
            app.logger.warning(error_message)
            response_data["error"] = error_message
            # Try the next server in the cycle
        except Exception as e:
            error_message = f"Unexpected error from {server_name}: {str(e)}"
            app.logger.error(error_message)
            response_data["error"] = error_message
            # Try the next server in the cycle

    # If all servers failed
    if response_data["error"] is None:
        response_data["error"] = "No gRPC servers available or responded."
    return jsonify(response_data), 500

if __name__ == '__main__':
    # Flask development server runs on 0.0.0.0:8080
    app.run(host='0.0.0.0', port=8080, debug=False)
