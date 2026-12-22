#!/bin/bash

set -e

export ROS2_INSTALL_PATH="/opt/ros/${ROS_DISTRO}"
export ROS_NAMESPACE=${ROS_NAMESPACE}
export ROS_DOMAIN_ID=${ROS_DOMAIN_ID}

# setup zenoh middleware
export RMW_IMPLEMENTATION=rmw_zenoh_cpp

# setup ros2 environment and build the mounted workspace
cd /home/lander/ros2_ws
source "/opt/ros/${ROS_DISTRO}/setup.bash"
colcon build --cmake-args -DCMAKE_BUILD_TYPE=Release
source "/home/lander/ros2_ws/install/setup.bash"

# Start RICOH THETA V camera
# (exec: ros2 launch becomes PID 1 and receives docker stop's SIGTERM for a clean, fast shutdown)
exec ros2 launch lander_theta ns_theta_launch.py
