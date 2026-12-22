#!/usr/bin/env bash

# Per-machine values (ROS_NAMESPACE, ROS_DOMAIN_ID, ROLE) from ../../.env or ~/.bashrc: see machine_env.sh
source "$(dirname "${BASH_SOURCE[0]}")/../../machine_env.sh" || exit 1
echo "${MACHINE_SUMMARY}"

IMG="local/lander_description_zenoh:jazzy"
CONTAINER_NAME="lander_description_zenoh"

DOCKER_RUN_CMD=(
    docker run
    --interactive
    --tty
    --name "${CONTAINER_NAME}"
    --network host
    --rm
    --stop-signal SIGINT
    --ipc host
    -d
    --security-opt "seccomp=unconfined"
    --volume "/etc/localtime:/etc/localtime:ro"
    --volume "/dev/shm:/dev/shm"
    --volume "${PWD}/../ros2_ws/src/lander_description:/home/lander/ros2_ws/src/lander_description"
    --env "ROS_NAMESPACE=${ROS_NAMESPACE}"
    --env "ROS_DOMAIN_ID=${ROS_DOMAIN_ID}"
    --env "ROS_LOCALHOST_ONLY=${ROS_LOCALHOST_ONLY}"
    "${IMG}"
)

echo -e "\033[1;30m${DOCKER_RUN_CMD[*]}\033[0m"

exec "${DOCKER_RUN_CMD[@]}"
