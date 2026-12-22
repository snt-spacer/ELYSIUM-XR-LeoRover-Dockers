import os
from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch_ros.actions import Node, PushRosNamespace
from launch.actions import IncludeLaunchDescription, GroupAction
from launch.launch_description_sources import PythonLaunchDescriptionSource
import launch

def generate_launch_description():

    # Namespace from ROS_NAMESPACE ('lander' or the rover's name), passed in by docker_run.sh
    robot_namespace = os.environ.get('ROS_NAMESPACE', '').strip('/')
    if not robot_namespace:
        raise RuntimeError('ROS_NAMESPACE is not set: start the container with docker_run.sh')

    livox_main_launch_node = IncludeLaunchDescription(
            PythonLaunchDescriptionSource([os.path.join(
                get_package_share_directory('livox_ros_driver2'), 'launch_ROS2'),
                '/MID360_launch.py'])
    )

    bringup_with_namespace = GroupAction(
            actions=[
                PushRosNamespace(robot_namespace),
                livox_main_launch_node,
                ]
    )

    return LaunchDescription([
        bringup_with_namespace
        ])
