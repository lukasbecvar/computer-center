# computer-center compiler fedora image
FROM fedora:latest

# install necessary packages
RUN dnf install -y \
    gcc-c++ \
    cmake \
    ninja-build \
    pkg-config \
    git \
    ca-certificates \
    file \
    rpm-build \
    SDL3-devel \
    dbus-devel \
    gtest-devel \
    json-devel \
    procps-ng \
    dbus-daemon \
    && dnf clean all

# set working directory
WORKDIR /work
