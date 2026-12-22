#!/usr/bin/env python3
"""
rtabmap_livox.launch.py

SLAM mapping using RTAB-MAP on a Leo Rover equiped with a Livox MID 360 LiDAR 

Usage:

    ros2 launch rtabmap_livox_realsense rtabmap_livox.launch

Notes:
    - Use the --show-args command when launching the file to see launch parameters


Author: Alexandre Frantz
Created: 2026-01-29
Updated: 2026-01-29
"""

import os

from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration, PythonExpression
from launch_ros.actions import Node
from launch_ros.actions import SetParameter


def generate_launch_description():
    
    # robot_namespace="leo04"
    robot_namespace = LaunchConfiguration('robot_namespace')
    use_sim_time = LaunchConfiguration('use_sim_time')
    deskewing = LaunchConfiguration('deskewing')
    # EXPERIMENTAL: 'downstream' runs scan_filter AFTER icp_odometry (exact own pose at
    # scan time, see scan_filter.py docstring). Start the filter with -p downstream:=true.
    downstream = PythonExpression(["'", LaunchConfiguration('scan_filter_mode'), "' == 'downstream'"])

    return LaunchDescription([

        # Launch arguments
        DeclareLaunchArgument(
            'use_sim_time', default_value='true',
            description='Use simulation (Gazebo) clock if true'),
  
        DeclareLaunchArgument(
            'robot_namespace', 
            default_value='leo04',
            description='The robot namespace'),

        DeclareLaunchArgument(
            'deskewing', default_value='false',
            description='Enable lidar deskewing'),

        DeclareLaunchArgument(
            'scan_filter_mode', default_value='upstream',
            description="'upstream' (filter -> icp_odometry) or 'downstream' "
                        "(icp_odometry -> filter -> assembler); scan_filter needs -p downstream:=true"),
        
        SetParameter(name='use_sim_time', value=LaunchConfiguration('use_sim_time')),
        
        Node(
            package='rtabmap_slam', executable='rtabmap', output='screen', namespace=robot_namespace,
            parameters=[{
              # 'frame_id':f'{robot_namespace}/base_footprint',
              'frame_id' : [robot_namespace, '/base_footprint'],
              'map_frame_id' : [robot_namespace, '/map'],
              # one DB per instance: all four default to ~/.ros/rtabmap.db and -d wipes it
              'database_path' : [os.path.expanduser('~/.ros/rtabmap_'), robot_namespace, '.db'],
              'subscribe_scan_cloud':True,
              'subscribe_depth':False,
              'subscribe_rgb': False,
              'approx_sync':True,
              'wait_for_transform':0.2,
              # RTAB-Map's internal parameters are strings:
              'RGBD/ProximityMaxGraphDepth': '0',
              'RGBD/ProximityPathMaxNeighbors': '1',
              'RGBD/AngularUpdate': '0.05',
              'RGBD/LinearUpdate': '0.05',
              'Mem/NotLinkedNodesKept': 'false',
              'Mem/STMSize': '30',
              'Mem/LaserScanNormalK': '20',
              'Reg/Strategy': '1',
              'Icp/VoxelSize': '0.1',
              'Icp/RangeMin': '0.7', # Ignore laser scan points on the robot itself
              'Icp/PointToPlaneK': '20',
              'Icp/PointToPlaneRadius': '0',
              'Icp/PointToPlane': 'true',
              'Icp/Iterations': '10',
              'Icp/Epsilon': '0.001',
              'Icp/MaxTranslation': '3',
              'Icp/MaxCorrespondenceDistance': '1',
              'Icp/Strategy': '1',
              'Icp/OutlierRatio': '0.7',
              'Icp/CorrespondenceRatio': '0.2',
              # Occupancy Grid / Map parameters
              'RGBD/CreateOccupancyGrid': 'true',
              'Grid/CellSize': '0.03',
              'Grid/Sensor': '0',
              'Grid/MaxObstacleHeight': '1.0',
              'Grid/MinGrounHeight':'-0.4',
              'Grid/MaxGroundHeight':'0.07',
              'Grid/MaxGroundAngle':'45',
              'Grid/RangeMin' : '0.7',
              'Grid/RangeMax' : '5',
              # 'Grid/RangeMax': '2.5',
              # 'Grid/ClusterRadious':'0.2',
              # 'Grid/MinClusterSize':'5'
              }],
            remappings=[
              # ('scan_cloud', f'{robot_namespace}/points_color'),
              ('scan_cloud', 'assembled_cloud'),

            ],
            arguments=[
              '-d' # This will delete the previous database (~/.ros/rtabmap_<ns>.db)
            ]), 

        Node(
            package='rtabmap_odom', executable='icp_odometry', output='screen', namespace=robot_namespace,
            parameters=[{
              # 'frame_id':f'{robot_namespace}/base_footprint',
              'frame_id' : [robot_namespace, '/base_footprint'],
              'odom_frame_id' : [robot_namespace, '/odom'],
              'wait_for_transform':0.2,
              'expected_update_rate':15.0,
              'deskewing':deskewing,
              # RTAB-Map's internal parameters are strings:
              'Icp/PointToPlane': 'true',
              'Icp/Iterations': '10',
              'Icp/VoxelSize': '0.1',
              'Icp/Epsilon': '0.001',
              'Icp/PointToPlaneK': '20',
              'Icp/PointToPlaneRadius': '0',
              'Icp/MaxTranslation': '2',
              'Icp/MaxCorrespondenceDistance': '1',
              'Icp/RangeMin': '0.7', # Ignore laser scan points on the robot itself
              'Icp/Strategy': '1',
              'Icp/OutlierRatio': '0.7',
              'Icp/CorrespondenceRatio': '0.01',
              'Odom/ScanKeyFrameThr': '0.4',
              'OdomF2M/ScanSubtractRadius': '0.1',
              'OdomF2M/ScanMaxSize': '15000',
              'OdomF2M/BundleAdjustment': 'false',
            }],
            remappings=[
              # ('scan_cloud', f'{robot_namespace}/livox/lidar'),
              # ('scan_cloud', 'livox/lidar'),   # raw scan — swap back to bypass the filter
              # Milestone 6 item (9) part 2 — robot-silhouette filtering. ACTIVE.
              # ⚠️ scan_filter.py MUST be running for this rover, else icp_odometry sits
              # on a topic with no publisher and SLAM stops SILENTLY (no error).
              # (A 2026-09-22 throttling regression here was an rclpy bug in the filter —
              #  assigning bytes to a uint8[] field; fixed, see scan_filter.py.)
              # downstream mode: icp_odometry takes the raw scan, the filter runs after it
              ('scan_cloud', PythonExpression(["'livox/lidar' if ", downstream, " else 'livox/lidar_filtered'"])),
            ]),

        Node(
            package='rtabmap_util', executable='point_cloud_assembler', output='screen', namespace=robot_namespace,
            parameters=[{
              'max_clouds':10,
              'fixed_frame_id':'',
              'use_sim_time':use_sim_time,
            }],
            remappings=[
              ('cloud', PythonExpression(["'odom_filtered_input_scan_masked' if ", downstream,
                                          " else 'odom_filtered_input_scan'"])),
            ]),


        # Forwards cloud_map to the lander as cloud_map_relay from its OWN process (own Zenoh
        # session), at most every 5 s, xyz only. Wi-Fi back-pressure from latched subscribers
        # can then stall only this relay, never rtabmap (map->odom) or Nav2.
        # Remote consumers (lander, RViz, Unity) must use cloud_map_relay, not cloud_map.
        Node(
            package='rtabmap_livox', executable='cloud_map_relay', output='screen', namespace=robot_namespace,
            parameters=[{'period': 5.0}]),

        # Uncomment this to show the RTAB-MAP GUI 
        # Node(
        #     package='rtabmap_viz', executable='rtabmap_viz', output='screen',
        #     parameters=[{
        #       'frame_id': f'{robot_namespace}/base_footprint',
        #       'odom_frame_id':'odom',
        #       'subscribe_odom_info':True,
        #       'subscribe_scan_cloud':True,
        #       'approx_sync':False
        #     }],
        #     remappings=[
        #        ('scan_cloud', 'odom_filtered_input_scan')
        #     ]),
    ])
