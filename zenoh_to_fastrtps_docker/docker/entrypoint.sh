#!/bin/bash
# Container entrypoint (copied into the image at build time: rebuild after changing it).
# Relays /<ROS_NAMESPACE>/cmd_vel from Zenoh to Fast DDS (the rover base); ROS_NAMESPACE comes from docker_run.sh.

set -e

export ROS2_INSTALL_PATH="/opt/ros/${ROS_DISTRO}"


export ROS_NAMESPACE=${ROS_NAMESPACE}
export ROS_DOMAIN_ID=${ROS_DOMAIN_ID}

if [ -z "${ROS_NAMESPACE}" ]; then
    echo "ROS_NAMESPACE is not set: start this container with docker_run.sh." >&2
    exit 1
fi

# kill ROS2 Process and any fast-DDS interference
pkill -9 -f ros && ros2 daemon stop


# setup ros2 environment
source "/opt/ros/${ROS_DISTRO}/setup.bash"


(
 export RMW_IMPLEMENTATION=rmw_zenoh_cpp
 export ROS_DOMAIN_ID="${ROS_DOMAIN_ID}"
 exec python3 /home/leo/relays/cmdvel_zenohtx.py --topic "/${ROS_NAMESPACE}/cmd_vel"
) & Z2U_PID=$!

(
export RMW_IMPLEMENTATION=rmw_fastrtps_cpp
export ROS_DOMAIN_ID="${ROS_DOMAIN_ID}"
exec python3 /home/leo/relays/cmdvel_fastrx.py --topic "/${ROS_NAMESPACE}/cmd_vel"
) & U2F_PID=$!




exec "$@"
