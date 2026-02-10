FROM p5-base

WORKDIR /spark-3.5.7-bin-hadoop3

CMD sh -c "/spark-3.5.7-bin-hadoop3/sbin/start-master.sh && sleep infinity"
