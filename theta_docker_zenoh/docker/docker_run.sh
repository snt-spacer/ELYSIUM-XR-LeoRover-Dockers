#!/usr/bin/env bash

IMG="local/theta_zenoh:jazzy"
CONTAINER_NAME="lander_theta_zenoh"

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
    --privileged
    --security-opt "seccomp=unconfined"
    --volume "/etc/localtime:/etc/localtime:ro"
    --volume "/dev:/dev"
    --volume "/dev/shm:/dev/shm"
    --volume "${PWD}/../ros2_ws/src/lander_theta:/home/lander/ros2_ws/src/lander_theta"
    --env "ROS_NAMESPACE=${ROS_NAMESPACE:-lander}"
    --env "ROS_DOMAIN_ID=${ROS_DOMAIN_ID}"
    --env "ROS_LOCALHOST_ONLY=${ROS_LOCALHOST_ONLY}"
    "${IMG}"
)

echo -e "\033[1;30m${DOCKER_RUN_CMD[*]}\033[0m"

exec "${DOCKER_RUN_CMD[@]}"
