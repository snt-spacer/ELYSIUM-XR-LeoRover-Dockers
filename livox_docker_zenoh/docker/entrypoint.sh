#!/bin/bash

set -e

export ROS2_INSTALL_PATH="/opt/ros/jazzy"
export ROS_NAMESPACE=${ROS_NAMESPACE}
export ROS_DOMAIN_ID=${ROS_DOMAIN_ID}



# Configure DDS
#export RMW_IMPLEMENTATION=rmw_fastrtps_cpp
#export FASTRTPS_DEFAULT_PROFILES_FILE=/home/leo/config/fastrtps-profile.xml


# setup sdk
cd /root/Livox-SDK2/
mkdir -p build
cd build
cmake .. && make -j3
sudo make install


# setup ros2 environment
cd /root/ros2_ws/src/livox_ros_driver2
source "${ROS2_INSTALL_PATH}/setup.bash"
bash build.sh jazzy
source "/root/ros2_ws/install/setup.bash"
export LD_LIBRARY_PATH=${LD_LIBRARY_PATH}:/usr/local/lib

# setup zenoh configuration
pkill -9 -f ros && ros2 daemon stop
export RMW_IMPLEMENTATION=rmw_zenoh_cpp

# This machine's LiDAR config: fill the template's @LIDAR_IP@ / @HOST_IP@ with the values
# docker_run.sh passes (from .env). MID360_launch.py reads the result via LIVOX_USER_CONFIG.
if [ -z "${LIDAR_IP}" ] || [ -z "${LIVOX_HOST_IP}" ]; then
    echo "LIDAR_IP / LIVOX_HOST_IP not set: start this container with docker_run.sh (see .env.example)." >&2
    exit 1
fi
export LIVOX_USER_CONFIG=/tmp/MID360_config.json
sed -e "s/@LIDAR_IP@/${LIDAR_IP}/g" -e "s/@HOST_IP@/${LIVOX_HOST_IP}/g" \
    /root/ros2_ws/src/livox_ros_driver2/config/MID360_config.json > "${LIVOX_USER_CONFIG}"

# Start Livox lidar (namespace and frame from ROS_NAMESPACE)
ros2 launch livox_ros_driver2 MID360_main_launch.py


exec "$@"
