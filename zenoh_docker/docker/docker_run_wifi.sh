#!/usr/bin/env bash
# Same as docker_run.sh, but starts the router with ../zenoh_config/zenoh_config_wifi.json5
# instead of zenoh_config.json5 (the image's entrypoint hard-codes zenoh_config.json5).
# Stop it with ./docker_stop.sh as usual (same container name).

IMG="local/zenohrouter:jazzy"
CONFIG="/home/leo/zenoh_config/zenoh_config_wifi.json5"

DOCKER_RUN_CMD=(
    docker run
    --interactive
    --tty
    --name "zenoh_router"
    --network host
    --rm
    --ipc host
    -d
    --privileged
    --security-opt "seccomp=unconfined"
    --volume "/etc/localtime:/etc/localtime:ro"
    --volume "/dev:/dev"
    --volume "/dev/shm:/dev/shm"
    --volume "${PWD}/../zenoh_config/:/home/leo/zenoh_config/"
    --env "ROS_NAMESPACE=${ROS_NAMESPACE}"
    --env "ROS_DOMAIN_ID=${ROS_DOMAIN_ID}"
    --entrypoint bash
    "${IMG}"
    -c "source /opt/ros/\${ROS_DISTRO}/setup.bash && export RMW_IMPLEMENTATION=rmw_zenoh_cpp && export ZENOH_ROUTER_CONFIG_URI=${CONFIG} && exec ros2 run rmw_zenoh_cpp rmw_zenohd"
)

echo -e "\033[1;30m${DOCKER_RUN_CMD[*]}\033[0m"

exec "${DOCKER_RUN_CMD[@]}"
