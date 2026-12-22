ARG PARENT_IMAGE=ros
ARG PARENT_TAG=jazzy
FROM ${PARENT_IMAGE}:${PARENT_TAG}

### Use bash by default
SHELL ["/bin/bash", "-c"]

### Set non-interactive installation
ARG DEBIAN_FRONTEND=noninteractive

### robot_state_publisher + xacro to publish the lander description (static TFs)
RUN apt-get update && \
    apt-get install -yq vim && \
    apt-get install -yq --no-install-recommends \
    ros-jazzy-robot-state-publisher \
    ros-jazzy-xacro && \
    apt-get install -yq python3-colcon-common-extensions && \
    rm -rf /var/lib/apt/lists/*

# Install Zenoh RMW
RUN apt update && apt install -y \
ros-jazzy-rmw-zenoh-cpp && \
rm -rf /var/lib/apt/lists/*

### Copy over launch scripts
COPY ./entrypoint.sh /
RUN chmod +x /entrypoint.sh
ENTRYPOINT ["/entrypoint.sh"]

WORKDIR /home/lander

### Set default command
CMD ["bash"]
