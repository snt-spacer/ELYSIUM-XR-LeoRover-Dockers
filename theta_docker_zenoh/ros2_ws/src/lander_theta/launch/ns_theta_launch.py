import os

from ament_index_python.packages import get_package_share_directory

from launch import LaunchDescription
from launch.actions import IncludeLaunchDescription
from launch.launch_description_sources import PythonLaunchDescriptionSource
from launch.actions import GroupAction
from launch_ros.actions import PushRosNamespace


robot_namespace = os.environ.get('ROS_NAMESPACE', 'lander')


def generate_launch_description():
    frame_id = f'{robot_namespace}/theta_link' if robot_namespace else 'theta_link'

    lander_theta_node = IncludeLaunchDescription(
        PythonLaunchDescriptionSource([os.path.join(
            get_package_share_directory('lander_theta'), 'launch'),
            '/theta_launch.py']),
        launch_arguments={'frame_id': frame_id}.items(),
    )

    bringup_with_namespace = GroupAction(
        actions=[
            PushRosNamespace(robot_namespace),
            lander_theta_node,
        ]
    )

    return LaunchDescription([
        bringup_with_namespace
    ])
