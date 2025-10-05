import os
import grpc
from flask import Flask, request, jsonify
from itertools import cycle
from typing import List
import time

import property_lookup_pb2
import property_lookup_pb2_grpc

app = Flask(__name__)

# Define LRU cache parameters
CACHE_SIZE = 3
CACHE_ENTRY_ADDRESS_COUNT = 8 # Each cache entry stores exactly 8 addresses
lru_cache = {}  # {zipcode: [address1, address2, ...]}
lru_order = []  # [zipcode_LRU, zipcode_middle, zipcode_MRU]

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

    # 1. Check cache for immediate return (if limit allows)
    if z in lru_cache:
        # Update LRU order: move to end
        if z in lru_order: # This check is redundant if always in cache, but safe.
            lru_order.remove(z)
        lru_order.append(z)

        if limit <= CACHE_ENTRY_ADDRESS_COUNT:
            # Cache hit, and we have enough addresses in cache
            response_data["addrs"] = lru_cache[z][:limit]
            response_data["source"] = "cache"
            app.logger.info(f"Cache hit for zipcode {z} (limit {limit})")
            return jsonify(response_data), 200
    
    # If we are here, either:
    # - Not in cache
    # - In cache, but limit > CACHE_ENTRY_ADDRESS_COUNT (need more than 8 from dataset)

    MAX_ATTEMPTS = 5
    start_idx, _ = next(server_cycler)

    # Determine how many addresses to request from the gRPC server.
    # We always request at least CACHE_ENTRY_ADDRESS_COUNT if we're hitting the dataset
    # to ensure we can populate/refresh the cache fully.
    grpc_fetch_limit = max(limit, CACHE_ENTRY_ADDRESS_COUNT) 

    for attempt in range(1, MAX_ATTEMPTS + 1):
        server_idx = (start_idx + attempt - 1) % len(GRPC_SERVER_ADDRESSES)
        server_name, tag = GRPC_SERVER_ADDRESSES[server_idx]
        stub = grpc_stubs[server_idx]

        app.logger.info(f"Attempt {attempt}/{MAX_ATTEMPTS}: Looking up zipcode {z} with requested limit {limit} (gRPC fetch limit {grpc_fetch_limit}) on server {server_name}")
        try:
            grpc_request = property_lookup_pb2.ZipRequest(zip=z, limit=grpc_fetch_limit)
            # Add a timeout for gRPC calls
            grpc_response = stub.LookupByZip(grpc_request, timeout=5) 
            
            fetched_addresses = list(grpc_response.addresses)

            # Update LRU cache with the first CACHE_ENTRY_ADDRESS_COUNT addresses
            if z in lru_cache:
                if z in lru_order: # Remove from current position to re-add at the end
                    lru_order.remove(z)
                lru_cache[z] = fetched_addresses[:CACHE_ENTRY_ADDRESS_COUNT] # Refresh cache entry
                lru_order.append(z)
                app.logger.debug(f"Refreshed cache for zipcode {z}.")
            else:
                # New entry, check for eviction
                if len(lru_cache) >= CACHE_SIZE:
                    oldest_zip = lru_order.pop(0)
                    lru_cache.pop(oldest_zip)
                    app.logger.info(f"Evicted zipcode {oldest_zip} from cache (LRU).")
                lru_cache[z] = fetched_addresses[:CACHE_ENTRY_ADDRESS_COUNT]
                lru_order.append(z)
                app.logger.info(f"Added zipcode {z} to cache.")

            response_data["addrs"] = fetched_addresses[:limit] # Always respect the original 'limit' for the response
            response_data["source"] = tag
            app.logger.info(f"Successfully fetched from dataset server {server_name}.")
            return jsonify(response_data), 200

        except grpc.RpcError as e:
            error_message = f"gRPC Error from {server_name} on attempt {attempt}: {e.details}"
            app.logger.warning(error_message)
            response_data["error"] = error_message # Keep track of the last error
            
            if attempt < MAX_ATTEMPTS:
                time.sleep(0.1) # Wait 100ms before retrying
        except Exception as e:
            error_message = f"Unexpected error from {server_name} on attempt {attempt}: {str(e)}"
            app.logger.error(error_message)
            response_data["error"] = error_message # Keep track of the last error

            if attempt < MAX_ATTEMPTS:
                time.sleep(0.1) # Wait 100ms before retrying
    
    # If all attempts failed
    if z in lru_cache:
        # Fallback to cache if available after all server attempts failed
        if z in lru_order:
            lru_order.remove(z)
        lru_order.append(z)
        response_data["addrs"] = lru_cache[z][:limit]
        response_data["source"] = "cache"
        app.logger.warning(f"All dataset servers failed, falling back to cache for zipcode {z}.")
        return jsonify(response_data), 200
    else:
        # No cache available, all servers failed. Return the last encountered error.
        if response_data["error"] is None: # Should be set, but as a fallback
            response_data["error"] = "No gRPC servers available or responded after multiple attempts."
        app.logger.error(f"All dataset servers failed and no cache available for zipcode {z}. Returning 503.")
        return jsonify(response_data), 503

if __name__ == '__main__':
    # Flask development server runs on 0.0.0.0:8080
    app.run(host='0.0.0.0', port=8080, debug=False, threaded=False)
