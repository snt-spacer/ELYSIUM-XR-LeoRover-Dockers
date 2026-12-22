#!/usr/bin/env bash
# Starts this machine's Zenoh router. The config in ../zenoh_config/ depends on ROLE:
#   rover   zenoh_config_wifi_rover.json5   listens on loopback + this rover's 192.168.88.x address
#   lander  zenoh_config_wifi.json5         also dials the three rovers' routers
# .env ZENOH_CONFIG=<file> overrides it (e.g. zenoh_config.json5, the older wired setup).
# ROBOT_IP in the config is replaced with this machine's 192.168.88.x address.
# The image's entrypoint is bypassed (it hard-codes zenoh_config.json5), so changing the
# config or this script needs no rebuild. Stop it with ./docker_stop.sh.

DOCKER_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CONFIG_DIR="$(cd "${DOCKER_DIR}/../zenoh_config" && pwd)"

# Per-machine values (ROS_NAMESPACE, ROS_DOMAIN_ID, ROLE) from ../../.env or ~/.bashrc: see machine_env.sh
source "${DOCKER_DIR}/../../machine_env.sh" || exit 1
if [ "${ROLE}" = "lander" ]; then
    machine_value ZENOH_CONFIG zenoh_config_wifi.json5 "lander default"
else
    machine_value ZENOH_CONFIG zenoh_config_wifi_rover.json5 "rover default"
fi
if [ ! -f "${CONFIG_DIR}/${ZENOH_CONFIG}" ]; then
    echo "Missing ${CONFIG_DIR}/${ZENOH_CONFIG}: check ZENOH_CONFIG in ${MACHINE_ENV_FILE}." >&2
    exit 1
fi
ROBOT_IP=$(ip -4 -o addr show | grep -oE '192\.168\.88\.[0-9]+/' | head -n 1 | tr -d '/')
if grep -q 'ROBOT_IP' "${CONFIG_DIR}/${ZENOH_CONFIG}" && [ -z "${ROBOT_IP}" ]; then
    echo "${ZENOH_CONFIG} needs this machine's 192.168.88.x address, and there is none: not starting the router." >&2
    exit 1
fi
echo "${MACHINE_SUMMARY}, ROBOT_IP=${ROBOT_IP:-none}"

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
    --volume "${CONFIG_DIR}/:/home/leo/zenoh_config/" \
    --env "ROS_NAMESPACE=${ROS_NAMESPACE}" \
    --env "ROS_DOMAIN_ID=${ROS_DOMAIN_ID}" \
    --env "ROBOT_IP=${ROBOT_IP}" \
    --env "CONFIG=${ZENOH_CONFIG}" \
    --entrypoint bash \
    "local/zenohrouter:jazzy" \
    -c 'sed "s/ROBOT_IP:7447/${ROBOT_IP}:7447/" "/home/leo/zenoh_config/${CONFIG}" > /tmp/zenoh_router.json5 && source /opt/ros/${ROS_DISTRO}/setup.bash && export RMW_IMPLEMENTATION=rmw_zenoh_cpp ZENOH_ROUTER_CONFIG_URI=/tmp/zenoh_router.json5 && exec ros2 run rmw_zenoh_cpp rmw_zenohd'
