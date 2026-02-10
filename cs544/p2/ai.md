# Aider usage

### Q1. What ideas did Aider have for reading the addresses.csv.gz file, and why did you select the approach that you did?

#### A:
Aider gave me a few ideas for reading the addresses.csv.gz file, including using pandas, the csv module with gzip, or manually parsing the gzip file. It explained the trade-offs between startup time, memory use, and code complexity. I chose pandas because it's fast, easy to use, and reliable for handling compressed CSVs. And since the dataset isn't very large, loading everything into memory won't be a problem. It front-loads the cost at initialization but makes lookups fast, and it fits the requirement that the data must be ready before the first request.

---

### Q2. When you asked Aider to generate a test program to make sure your part 1 is correct, what exactly was the test program evaluating?

#### A:
The test program connects to my gRPC server on localhost:5000 and calls the LookupByZip method with a sample zip code and limit. It checks that the server can handle requests correctly, return a valid response, and print out the list of addresses if they exist. It's literally a small end-to-end simulation to make sure everything works together as expected: the server is running, the RPC call succeeds, and the lookup result is returned.

---
### Q3. What suggestions did Aider have for improving the efficiency of your code, and did you agree with them?

Agreeing doesn't mean you actually have to do them for this project (you just think they would be good ideas if this were a real project).

#### A:
Aider suggested simplifying the LRU cache by replacing the dict + list structure with collections.OrderedDict. It automatically keeps track of order and has methods like `move_to_end()` and `popitem(last=False)` for marking recent items and removing the oldest ones. I kept my current small-scale "dict + list" version since the cache size is only 3, but OrderedDict approach would be cleaner and more scalable for larger caches.