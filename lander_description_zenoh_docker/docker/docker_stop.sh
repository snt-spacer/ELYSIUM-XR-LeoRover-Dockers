#!/bin/bash

CONTAINER_NAME="lander_description_zenoh"

# Container is started with --rm, so stopping it also removes it
if docker inspect -f '{{.State.Running}}' ${CONTAINER_NAME} &>/dev/null; then
    echo "Container '${CONTAINER_NAME}' is running."
    echo -n "Stopping container: "
    docker stop ${CONTAINER_NAME}
else
    echo "Container '${CONTAINER_NAME}' is not running."
fi
