# computer-center compiler debian image
ARG BASE_IMAGE=ubuntu:26.04
FROM ${BASE_IMAGE}

# set non interactive output
ENV DEBIAN_FRONTEND=noninteractive

# install necessary packages
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    cmake \
    ninja-build \
    pkg-config \
    git \
    ca-certificates \
    file \
    dpkg-dev \
    libsdl3-dev \
    libdbus-1-dev \
    libgtest-dev \
    nlohmann-json3-dev \
    && rm -rf /var/lib/apt/lists/*

# set working directory
WORKDIR /work
