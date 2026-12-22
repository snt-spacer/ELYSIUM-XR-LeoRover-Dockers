#!/usr/bin/env bash
#xhost +local:docker

# Per-machine values (ROS_NAMESPACE, ROS_DOMAIN_ID, ROLE) from ../../.env or ~/.bashrc: see machine_env.sh
source "$(dirname "${BASH_SOURCE[0]}")/../../machine_env.sh" || exit 1
# The Mid-360's IP (.env LIDAR_IP) and this machine's own address on the 192.168.1.x LiDAR
# network (.env LIVOX_HOST_IP, else found here). entrypoint.sh writes both into MID360_config.json.
machine_value LIDAR_IP "" ""
machine_require LIDAR_IP "set LIDAR_IP (the Mid-360's 192.168.1.x address) in ${MACHINE_ENV_FILE}."
machine_value LIVOX_HOST_IP "$(ip -4 -o addr show | grep -oE '192\.168\.1\.[0-9]+/' | head -n 1 | tr -d /)" "found on this machine"
machine_require LIVOX_HOST_IP "no 192.168.1.x address on this machine: is the LiDAR network up? Or set LIVOX_HOST_IP in ${MACHINE_ENV_FILE}."
echo "${MACHINE_SUMMARY}"

# Note: replace --restart=always to --rm for testing
docker run -it \
    -d \
    --interactive \
    --rm \
    --network=host \
    --ipc=host \
    --privileged \
    --env ROS_NAMESPACE=${ROS_NAMESPACE} \
    --env ROS_DOMAIN_ID=${ROS_DOMAIN_ID} \
    --env LIDAR_IP=${LIDAR_IP} \
    --env LIVOX_HOST_IP=${LIVOX_HOST_IP} \
    --security-opt="seccomp=unconfined" \
    --volume="${PWD}/../ros2_ws/src/livox_ros_driver2:/root/ros2_ws/src/livox_ros_driver2" \
    --volume="${PWD}/../Livox-SDK2/:/root/Livox-SDK2" \
    --volume="/etc/localtime:/etc/localtime:ro" \
    --volume="/dev/shm:/dev/shm" \
    --name mid_360_zenoh \
    local/mid_360_zenoh:jazzy \
    #ros2 launch livox_ros_driver2 MID360_main_launch.py   
    #ros2 launch livox_ros_driver2 rviz_MID360_launch.py
