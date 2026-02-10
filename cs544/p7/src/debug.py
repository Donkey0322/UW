from kafka import KafkaConsumer
import report_pb2

BROKER = "localhost:9092"
TOPIC = "temperatures"

def main():
    consumer = KafkaConsumer(
        TOPIC,
        bootstrap_servers=[BROKER],
        group_id="debug",
        auto_offset_reset="latest",
        enable_auto_commit=True,
    )

    for msg in consumer:
        # decode protobuf
        report = report_pb2.Report()
        report.ParseFromString(msg.value)

        out = {
            "station_id": report.station_id,
            "date": report.date,
            "degrees": report.degrees,
            "partition": msg.partition,
        }

        print(out)

if __name__ == "__main__":
    main()
