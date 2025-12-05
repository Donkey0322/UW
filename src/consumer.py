import sys
import json
import os

from kafka import KafkaConsumer, TopicPartition
import report_pb2

BROKER = "localhost:9092"
TOPIC = "temperatures"


def parse_partitions_from_argv():
    if len(sys.argv) < 2:
        print("Usage: python3 consumer.py <partition> [<partition> ...]")
        sys.exit(1)

    partitions = []
    for arg in sys.argv[1:]:
        try:
            part = int(arg)
        except ValueError:
            print(f"Invalid partition: {arg}")
            sys.exit(1)
        partitions.append(part)

    return partitions


def create_consumer(partitions):
    consumer = KafkaConsumer(
        bootstrap_servers=[BROKER],
        enable_auto_commit=True,
        auto_offset_reset="earliest",
    )

    tps = [TopicPartition(TOPIC, p) for p in partitions]
    consumer.assign(tps)

    print(f"Assigned partitions: {partitions}")
    return consumer


def load_state_and_seek(consumer, partitions):
    """
    When starting:
    - If there is /src/partition-N.json
      - Read out offset and station stats
      - consumer.seek to that offset
    - If not
      - stats = {}
      - seek to offset 0
    Return:
    - stats: { partition: { station_id: {...} } }
    - offsets: { partition: offset_int }
    """
    stats = {}
    offsets = {}

    for p in partitions:
        path = f"/src/partition-{p}.json"
        tp = TopicPartition(TOPIC, p)

        if os.path.exists(path):
            with open(path, "r") as f:
                data = json.load(f)

            offset = data.get("offset", 0)

            station_stats = {
                station_id: value
                for station_id, value in data.items()
                if station_id != "offset"
            }

            stats[p] = station_stats
            offsets[p] = offset

            consumer.seek(tp, offset)
            print(f"Partition {p}: loaded state from {path}, seek to offset {offset}")
        else:
            stats[p] = {}
            offsets[p] = 0
            consumer.seek(tp, 0)
            print(f"Partition {p}: no previous state, seek to offset 0")

    return stats, offsets


def update_station_stats(station_stats, date, degrees):
    if "count" not in station_stats:
        station_stats["count"] = 1
        station_stats["sum"] = float(degrees)
        station_stats["avg"] = float(degrees)
        station_stats["start"] = date
        station_stats["end"] = date
        return

    station_stats["count"] += 1
    station_stats["sum"] += float(degrees)
    station_stats["avg"] = station_stats["sum"] / station_stats["count"]

    if date < station_stats["start"]:
        station_stats["start"] = date
    if date > station_stats["end"]:
        station_stats["end"] = date


def write_partition_file(partition, station_stats_for_partition, offset):
    """
    Write the statistics and offset of a partition to /src/partition-N.json atomically

    JSON structure:
    {
      "offset": 123,
      "StationA": {...},
      "StationC": {...}
    }
    """
    path = f"/src/partition-{partition}.json"
    tmp_path = path + ".tmp"

    data_to_write = {"offset": int(offset)}
    for station_id, stats in station_stats_for_partition.items():
        data_to_write[station_id] = stats

    with open(tmp_path, "w") as f:
        json.dump(data_to_write, f)

    os.rename(tmp_path, path)
    print(f"Wrote stats for partition {partition} to {path} with offset {offset}")


def run_consumer(consumer, stats, offsets):
    print("Consumer started, begin polling...")

    while True:
        records = consumer.poll(timeout_ms=1000)

        if not records:
            continue

        for tp, messages in records.items():
            partition = tp.partition
            partition_stats = stats[partition]

            for msg in messages:
                report = report_pb2.Report()
                report.ParseFromString(msg.value)

                station_id = report.station_id
                date = report.date
                degrees = report.degrees

                station_stats = partition_stats.get(station_id, {})
                update_station_stats(station_stats, date, degrees)
                partition_stats[station_id] = station_stats

            current_offset = consumer.position(tp)
            offsets[partition] = current_offset

            write_partition_file(partition, partition_stats, current_offset)


def main():
    partitions = parse_partitions_from_argv()
    consumer = create_consumer(partitions)
    stats, offsets = load_state_and_seek(consumer, partitions)

    run_consumer(consumer, stats, offsets)


if __name__ == "__main__":
    main()
