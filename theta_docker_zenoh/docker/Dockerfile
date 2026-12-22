ARG PARENT_IMAGE=ros
ARG PARENT_TAG=jazzy
FROM ${PARENT_IMAGE}:${PARENT_TAG}

### Use bash by default
SHELL ["/bin/bash", "-c"]

### Set non-interactive installation
ARG DEBIAN_FRONTEND=noninteractive


### Build tools, libusb, GStreamer (H.264 decoding) and image_transport plugins (raw + compressed)
RUN apt-get update && \
    apt-get install -yq vim && \
    apt-get install -yq --no-install-recommends \
    git build-essential cmake pkg-config \
    libusb-1.0-0-dev libjpeg-dev \
    libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev \
    gstreamer1.0-tools gstreamer1.0-plugins-base gstreamer1.0-plugins-good \
    gstreamer1.0-plugins-bad gstreamer1.0-libav \
    ros-jazzy-image-transport ros-jazzy-image-transport-plugins && \
    apt-get install -yq python3-colcon-common-extensions && \
    rm -rf /var/lib/apt/lists/*

# Install Zenoh RMW
RUN apt update && apt install -y \
ros-jazzy-rmw-zenoh-cpp && \
rm -rf /var/lib/apt/lists/*

### RICOH libuvc-theta (UVC 1.5 H.264 for THETA V/Z1) + thetauvc helper from libuvc-theta-sample
### Pinned to fixed commits for reproducible builds. Installed in /usr/local INSIDE the image only.
ARG LIBUVC_THETA_COMMIT=e4c9786064bf120abf054df412c820b8813d27b0
ARG THETA_SAMPLE_COMMIT=f8c3caa32bf996b29c741827bd552be605e3e2e2
RUN git clone https://github.com/ricohapi/libuvc-theta.git /tmp/libuvc-theta && \
    cd /tmp/libuvc-theta && git checkout ${LIBUVC_THETA_COMMIT} && \
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local -DBUILD_EXAMPLE=OFF && \
    cmake --build build -j"$(nproc)" && cmake --install build && \
    git clone https://github.com/ricohapi/libuvc-theta-sample.git /tmp/theta-sample && \
    cd /tmp/theta-sample && git checkout ${THETA_SAMPLE_COMMIT} && \
    gcc -O2 -fPIC -I/usr/local/include -c gst/thetauvc.c -o thetauvc.o && \
    ar rcs /usr/local/lib/libthetauvc.a thetauvc.o && \
    ldconfig && \
    rm -rf /tmp/libuvc-theta /tmp/theta-sample

### Copy over launch scripts
COPY ./entrypoint.sh /
RUN chmod +x /entrypoint.sh
ENTRYPOINT ["/entrypoint.sh"]

WORKDIR /home/lander

### Set default command
CMD ["bash"]
