FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive \
    PIP_DISABLE_PIP_VERSION_CHECK=1 \
    PIP_NO_CACHE_DIR=1

RUN apt-get update && \
    apt-get install -y --no-install-recommends \
      curl wget ca-certificates \
      build-essential libffi-dev \
      software-properties-common git && \
    rm -rf /var/lib/apt/lists/*

RUN add-apt-repository -y ppa:deadsnakes/ppa && \
    apt-get update && \
    apt-get install -y --no-install-recommends \
      python3.13 python3.13-dev python3.13-nogil && \
    rm -rf /var/lib/apt/lists/*

RUN curl -fsSL https://bootstrap.pypa.io/get-pip.py -o /tmp/get-pip.py && \
    python3.13 /tmp/get-pip.py && \
    python3.13-nogil /tmp/get-pip.py && \
    rm -f /tmp/get-pip.py

WORKDIR /app

COPY app/ .

RUN if [ -f /app/requirements.txt ]; then \
      python3.13 -m pip install -r /app/requirements.txt && \
      python3.13-nogil -m pip install -r /app/requirements.txt ; \
    fi

RUN mkdir -p /inputs /outputs