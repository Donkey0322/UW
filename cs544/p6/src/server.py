import grpc
from concurrent import futures
import station_pb2
import station_pb2_grpc

from cassandra.cluster import Cluster, NoHostAvailable
from cassandra.query import ConsistencyLevel, SimpleStatement
from cassandra import Unavailable

from pyspark.sql import SparkSession
from pyspark.sql.functions import substring, col

import os


class StationService(station_pb2_grpc.StationServicer):
    def __init__(self):
        project_prefix = os.environ.get("PROJECT", "p6")
        hosts = [
            f"{project_prefix}-db-1",
            f"{project_prefix}-db-2",
            f"{project_prefix}-db-3",
        ]
        
        self.cluster = Cluster(hosts)
        self.session = self.cluster.connect()
        self.spark = SparkSession.builder.appName("p6").getOrCreate()

        self.session.execute("DROP KEYSPACE IF EXISTS weather")
        self.session.execute(
            """
            CREATE KEYSPACE weather
            WITH REPLICATION = {
                'class': 'SimpleStrategy',
                'replication_factor': 3
            }
            """
        )
        
        # Create schema for weather data
        self.session.set_keyspace("weather")
        self.session.execute(
            """
            CREATE TYPE IF NOT EXISTS station_record (
                tmin int,
                tmax int
            )
            """
        )
        self.session.execute(
            """
            CREATE TABLE IF NOT EXISTS stations (
                id text,
                date date,
                name text static,
                record station_record,
                PRIMARY KEY (id, date)
            ) WITH CLUSTERING ORDER BY (date ASC)
            """
        )
        
        raw_stations = self.spark.read.text("/src/ghcnd-stations.txt")
        wi_stations = raw_stations.select(
            substring(col("value"), 1, 11).alias("id"),
            substring(col("value"), 39, 2).alias("state"),
            substring(col("value"), 42, 30).alias("name")
        ).filter(col("state") == "WI")
        wi_rows = wi_stations.collect()
        
        insert_station_statement = self.session.prepare(
            "INSERT INTO stations (id, name) VALUES (?, ?)"
        )
        
        for r in wi_rows:
            station_id = r.id.strip() if r.id is not None else None
            station_name = r.name.strip() if r.name is not None else None

            if station_id and station_name:
                self.session.execute(insert_station_statement, [station_id, station_name])

        self.select_max_strong = self.session.prepare(
            "SELECT max(record.tmax) FROM stations WHERE id = ?"
        )
        self.select_max_strong.consistency_level = ConsistencyLevel.THREE
        self.select_max_available = self.session.prepare(
            "SELECT max(record.tmax) FROM stations WHERE id = ?"
        )
        self.select_max_available.consistency_level = ConsistencyLevel.ONE

        # ============ Server Stated Successfully =============
        print("Server started") # Don't delete this line!


    def StationSchema(self, request, context):
        try:
            rows = self.session.execute("DESCRIBE TABLE weather.stations")
            
            first_row = rows[0]
            create_statement = first_row.create_statement

            return station_pb2.StationSchemaReply(
                schema=create_statement,
                error=""
            )
        except Exception as e:
            return station_pb2.StationSchemaReply(
                schema="",
                error=str(e)
            )


    def StationName(self, request, context):
        try:
            station_id = request.station
            row = self.session.execute(
                "SELECT name FROM stations WHERE id = %s",
                [station_id],
            ).one()
            
            if row is None or row.name is None:
                return station_pb2.StationNameReply(
                    name="",
                    error="not_found",
                )
                
            return station_pb2.StationNameReply(
                name=row.name,
                error="",
            )
            
        except Exception as e:
            return station_pb2.StationNameReply(
                name="",
                error=str(e),
            )


    def RecordTemps(self, request, context):
        try:
            cql = (
                "INSERT INTO stations (id, date, record) VALUES "
                "('%s', '%s', {tmin: %d, tmax: %d})"
            ) % (request.station, request.date, request.tmin, request.tmax)
            statement = SimpleStatement(cql, consistency_level=ConsistencyLevel.ONE)
            self.session.execute(statement)

            return station_pb2.RecordTempsReply(error="")
        except (Unavailable, NoHostAvailable):
            return station_pb2.RecordTempsReply(error="unavailable")
        except Exception as e:
            return station_pb2.RecordTempsReply(error=str(e))



    def StationMax(self, request, context):
        sid = request.station
        try: # strong read
            row = self.session.execute(self.select_max_strong, [sid]).one()
            if not row or row[0] is None:
                return station_pb2.StationMaxReply(tmax=-1, error="not_found")
            return station_pb2.StationMaxReply(tmax=row[0], error="")
        except (Unavailable, NoHostAvailable):
            pass
        try: # available read
            row = self.session.execute(self.select_max_available, [sid]).one()
            if not row or row[0] is None:
                return station_pb2.StationMaxReply(tmax=-1, error="not_found")
            return station_pb2.StationMaxReply(tmax=row[0], error="fallback_to_available")
        except (Unavailable, NoHostAvailable):
            return station_pb2.StationMaxReply(tmax=-1, error="unavailable")
        except Exception as e:
            return station_pb2.StationMaxReply(tmax=-1, error=str(e))


def serve():
    server = grpc.server(
        futures.ThreadPoolExecutor(max_workers=9),
        options=[("grpc.so_reuseport", 0)],
    )
    station_pb2_grpc.add_StationServicer_to_server(StationService(), server)
    server.add_insecure_port('0.0.0.0:5440')
    server.start()
    server.wait_for_termination()

if __name__ == '__main__':
    serve()

