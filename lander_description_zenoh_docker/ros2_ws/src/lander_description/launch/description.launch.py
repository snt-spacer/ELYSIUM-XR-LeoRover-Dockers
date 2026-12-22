import os

from ament_index_python.packages import get_package_share_directory

from launch import LaunchDescription
from launch.actions import GroupAction
from launch.substitutions import Command
from launch_ros.actions import Node, PushRosNamespace
from launch_ros.parameter_descriptions import ParameterValue


robot_namespace = os.environ.get('ROS_NAMESPACE') or 'lander'


def generate_launch_description():
    xacro_file = os.path.join(
        get_package_share_directory('lander_description'), 'urdf', 'lander.urdf.xacro')

    robot_state_publisher = Node(
        package='robot_state_publisher',
        executable='robot_state_publisher',
        name='robot_state_publisher',
        output='screen',
        parameters=[{
            'robot_description': ParameterValue(Command(['xacro ', xacro_file]), value_type=str),
            # Frame names become e.g. "lander/livox_frame" (matches the sensor drivers' frame_id)
            'frame_prefix': f'{robot_namespace}/',
        }],
    )

    bringup_with_namespace = GroupAction(
        actions=[
            PushRosNamespace(robot_namespace),
            robot_state_publisher,
        ]
    )

    return LaunchDescription([
        bringup_with_namespace
    ])
