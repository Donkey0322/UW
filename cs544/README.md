# CS544 — Big Data Systems

Fall 2025. Eight projects, each in its own folder. Most of them ship a Dockerfile and a small service or notebook that talks to a real data system.

Python · Docker · gRPC · HDFS · Spark · Cassandra · Kafka · BigQuery

## Projects

| | What it is |
| --- | --- |
| [p1](p1) | Docker images: one with Ollama and `gemma3:1b` already pulled, and one that asks the model to summarize a git diff |
| [p2](p2) | gRPC `LookupByZip` over a compressed address file, with a small LRU cache in front |
| [p3](p3) | Multi-threaded word count. One thread per `.txt.gz` file. Output is CSV, Parquet, or Arrow from the output extension |
| [p4](p4) | NameNode, DataNodes, and MySQL, with a lender gRPC service over the HDMA loan tables and an HDFS Parquet file |
| [p5](p5) | Spark on a cluster with Hive. Programming problems and solutions land in HDFS, then get queried as tables |
| [p6](p6) | Weather stations: Cassandra with replication factor 3, Spark for the load, gRPC for station name, schema, max, and temperature records |
| [p7](p7) | Kafka topic `temperatures` (4 partitions). A producer publishes protobuf reports and a consumer reads them |
| [p8](p8) | GCS for the raw parquet, Dataform for the SQL pipeline, BigQuery for the queries |

`p3/spec.md` is the word-count spec. The other folders keep their report notes in `ai.md` where the assignment asked for one.
