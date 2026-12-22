#!/usr/bin/env bash
# Starts this rover's Zenoh router with ../zenoh_config/zenoh_config_wifi_rover.json5
# instead of zenoh_config.json5 (docker_run.sh / the image's entrypoint are unchanged).
# Run it on the ROVER, from this directory:  bash ./docker_run_wifi_rover.sh
# Stop it with ./docker_stop.sh as usual (same container name).
# To go back to the old config, start with docker_run.sh again.

CONFIG="zenoh_config_wifi_rover.json5"

if [ ! -f "${PWD}/../zenoh_config/${CONFIG}" ]; then
    echo "Missing ${PWD}/../zenoh_config/${CONFIG}: run this from zenoh_docker/docker/." >&2
    exit 1
fi

ROBOT_IP=$(ip -4 -o addr show | grep -oE '192\.168\.88\.[0-9]+/' | head -1 | tr -d '/')
if [ -z "${ROBOT_IP}" ]; then
    echo "No 192.168.88.x address found on this machine: not starting the router." >&2
    exit 1
fi
if [ "${ROBOT_IP}" = "192.168.88.92" ]; then
    echo "This is the lander (192.168.88.92): use docker_run_wifi.sh here." >&2
    exit 1
fi
echo "Robot network address: ${ROBOT_IP}"

docker run \
    --interactive --tty -d --rm \
    --name "zenoh_router" \
    --network host \
    --ipc host \
    --privileged \
    --security-opt "seccomp=unconfined" \
    --volume "/etc/localtime:/etc/localtime:ro" \
    --volume "/dev:/dev" \
    --volume "/dev/shm:/dev/shm" \
    --volume "${PWD}/../zenoh_config/:/home/leo/zenoh_config/" \
    --env "ROS_NAMESPACE=${ROS_NAMESPACE}" \
    --env "ROS_DOMAIN_ID=${ROS_DOMAIN_ID}" \
    --env "ROBOT_IP=${ROBOT_IP}" \
    --env "CONFIG=${CONFIG}" \
    --entrypoint bash \
    "local/zenohrouter:jazzy" \
    -c 'sed "s/ROBOT_IP:7447/${ROBOT_IP}:7447/" "/home/leo/zenoh_config/${CONFIG}" > /tmp/zenoh_router.json5 && source /opt/ros/${ROS_DISTRO}/setup.bash && export RMW_IMPLEMENTATION=rmw_zenoh_cpp ZENOH_ROUTER_CONFIG_URI=/tmp/zenoh_router.json5 && exec ros2 run rmw_zenoh_cpp rmw_zenohd'
