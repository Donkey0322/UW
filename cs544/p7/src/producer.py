import time

from kafka import KafkaProducer, KafkaAdminClient
from kafka.admin import NewTopic
from kafka.errors import UnknownTopicOrPartitionError

import weather
import report_pb2


BROKER = "localhost:9092"
TOPIC_NAME = "temperatures"


def init_topic():
    admin_client = KafkaAdminClient(bootstrap_servers=[BROKER])
    
    try:
        admin_client.delete_topics([TOPIC_NAME])
        print("Deleted topic successfully")
    except UnknownTopicOrPartitionError:
        print("Topic did not exist, nothing to delete")
        
    time.sleep(3)
    
    topic = NewTopic(
        name=TOPIC_NAME,
        num_partitions=4,
        replication_factor=1,
    )
    admin_client.create_topics([topic])
    print("Topics after creation:", admin_client.list_topics())


def create_producer():
    producer = KafkaProducer(
        bootstrap_servers=[BROKER],
        acks="all",
        retries=10,
    )
    return producer

def main():
    # Initialize topic
    init_topic()

    # Create producer
    producer = create_producer()
    print("Starting to produce weather data...")
    
    # Use weather to generate data and send to Kafka
    for date, degrees, station_id in weather.get_next_weather(delay_sec=0.1):
        report = report_pb2.Report(
            date=date,
            degrees=degrees,
            station_id=station_id,
        )
        
        producer.send(
            TOPIC_NAME,
            key=station_id.encode("utf-8"),
            value=report.SerializeToString(),
        )
        
        print(f"Sent: {date} {degrees:.2f} {station_id}")


if __name__ == "__main__":
    main()
