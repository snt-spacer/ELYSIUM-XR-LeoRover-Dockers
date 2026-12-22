#!/usr/bin/env bash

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
    --env "ROS_NAMESPACE=${ROS_NAMESPACE:-lander}"
    --env "ROS_DOMAIN_ID=${ROS_DOMAIN_ID}"
    --env "ROS_LOCALHOST_ONLY=${ROS_LOCALHOST_ONLY}"
    "${IMG}"
)

echo -e "\033[1;30m${DOCKER_RUN_CMD[*]}\033[0m"

exec "${DOCKER_RUN_CMD[@]}"
