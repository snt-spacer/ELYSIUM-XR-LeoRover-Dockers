import os

from ament_index_python.packages import get_package_share_directory

from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node


def generate_launch_description():
    config = os.path.join(get_package_share_directory('lander_theta'), 'config', 'theta.yaml')

    frame_id_arg = DeclareLaunchArgument(
        'frame_id', default_value='theta_link',
        description='frame_id stamped on the published images')

    theta_node = Node(
        package='lander_theta',
        executable='theta_node',
        name='theta_camera',
        namespace='theta',
        parameters=[config, {'frame_id': LaunchConfiguration('frame_id')}],
        output='screen',
        respawn=True,
        respawn_delay=3.0,
    )

    return LaunchDescription([frame_id_arg, theta_node])
