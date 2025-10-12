FROM ubuntu:24.04

# Set environment variables
ENV DEBIAN_FRONTEND=noninteractive

# Install basic build tools and libraries
RUN apt-get update && \
    apt-get install -y --no-install-recommends \
    curl \
    wget \
    build-essential \
    libffi-dev \
    software-properties-common \
    git && \
    rm -rf /var/lib/apt/lists/*

# Add deadsnakes PPA and install Python 3.13 versions
# The request explicitly includes:
# RUN add-apt-repository -y ppa:deadsnakes/ppa && apt-get update && apt-get install -y --no-install-recommends python3.13 python3.13-dev python3.13-nogil && rm -rf /var/lib/apt/lists/*
RUN add-apt-repository -y ppa:deadsnakes/ppa && \
    apt-get update && \
    apt-get install -y --no-install-recommends \
    python3.13 \
    python3.13-dev \
    python3.13-nogil && \
    rm -rf /var/lib/apt/lists/*

# Install pip for python3.13
RUN python3.13 -m ensurepip

# Set up working directory
WORKDIR /app

# Copy the application code
COPY app/ ./app

# Copy the requirements file to install Python dependencies
COPY requirements-dev.txt .

# Install Python packages using pip for python3.13
# This will also install autobadger, which requires git, already installed above.
RUN python3.13 -m pip install --no-cache-dir -r requirements-dev.txt

# Create directories for inputs and outputs to ensure they exist for volume mounting
RUN mkdir -p /inputs /outputs
