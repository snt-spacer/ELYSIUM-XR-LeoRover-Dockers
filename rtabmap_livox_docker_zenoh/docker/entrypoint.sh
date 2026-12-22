#!/bin/bash
# Container entrypoint (copied into the image at build time: rebuild after changing it).
# ROLE and ROS_NAMESPACE come from docker_run.sh (../../.env or ~/.bashrc, see machine_env.sh).

set -e

export ROS2_INSTALL_PATH="/opt/ros/${ROS_DISTRO}"
export ROS_NAMESPACE=${ROS_NAMESPACE}
export ROS_DOMAIN_ID=${ROS_DOMAIN_ID}

if [ -z "${ROS_NAMESPACE}" ]; then
    echo "ROS_NAMESPACE is not set: start this container with docker_run.sh." >&2
    exit 1
fi
case "${ROLE}" in
    lander|rover) ;;
    *) echo "ROLE='${ROLE}': must be 'lander' or 'rover' (set by docker_run.sh)." >&2; exit 1 ;;
esac

# kill ROS2 Process and any fast-DDS interference
pkill -9 -f ros && ros2 daemon stop

# Configure DDS
export RMW_IMPLEMENTATION=rmw_zenoh_cpp

# setup ros2 environment
cd /home/leo/ros2_ws
source "/opt/ros/${ROS_DISTRO}/setup.bash"
colcon build
source "/home/leo/ros2_ws/install/setup.bash"

if [ "${ROLE}" = "lander" ]; then
    # Lander: RTAB-Map on the lander's Mid-360 (no Nav2)
    ros2 launch rtabmap_livox rtabmap_livox_lander.launch.py robot_namespace:=${ROS_NAMESPACE}
else
    # Rover: multi-robot RTAB-Map (scan filtered downstream by multi_robot_fusion's scan_filter)
    # (single-rover alternative: ros2 launch rtabmap_livox rtabmap_livox.launch.py)
    (
    ros2 launch rtabmap_livox rtabmap_livox_multi.launch.py robot_namespace:=${ROS_NAMESPACE} scan_filter_mode:=downstream use_sim_time:=false
    ) & SLAM_PID=$!

    # Rover: namespaced Nav2
    (
    ros2 launch rtabmap_livox custom_nav2_namespaced.launch.py robot_namespace:=${ROS_NAMESPACE} use_sim_time:=false params_file:=/home/leo/nav2_params.yaml
    ) & NAV_PID=$!
fi

exec "$@"
