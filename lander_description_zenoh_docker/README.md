# lander_description_zenoh_docker

## Description
This directory contains the files to build a Docker image that publishes the URDF description of the **ELYSIUM-XR lander** and its sensors with `robot_state_publisher` (ROS 2 Jazzy, Zenoh middleware `rmw_zenoh_cpp`). It publishes `/<ns>/robot_description` and the static transforms between the sensors on `/tf_static`.

## TF tree
All joints are fixed. Frame names get the `ROS_NAMESPACE` as prefix (default `lander`), matching the `frame_id` of the sensor drivers (`livox_docker_zenoh`, `theta_docker_zenoh`).

```
lander/base_footprint          floor, directly below the LiDAR
 ├─ lander/livox_frame         Livox MID-360 point cloud origin (sensor mounted upside down)
 └─ lander/theta_link          RICOH THETA V (upright, above the LiDAR)
```

| Child frame | xyz [m] | rpy [rad] | Source |
|---|---|---|---|
| `livox_frame` | (0, 0, **1.538**) | (**π**, 0, **−π/2**) | Height calibrated by fitting the floor plane in the point cloud (tape: 1.540 m to dome tip + 0.013 m datasheet = 1.553 m); upside down (measured tilt 0.24°, neglected); cable exits to the lander's left |
| `theta_link` | (0, 0, **1.800**) | (0, 0, **+π/2**) | 1.800 m floor to middle of the lenses (measured); image centre looks to the lander's left (verified) |

Conventions:
- Lander frame (`base_footprint`): +X = lander front, +Y = left, +Z = up.
- Livox MID-360: origin O is 47.0 mm above the bottom (mounting) face and 13.0 mm below the dome tip; +X points away from the M12 cable connector, +Z out of the dome (Livox Mid-360 User Manual v1.2, pp. 9 and 12).
- THETA V `theta_link`: +X = direction of the centre of the equirectangular image, +Y = left, +Z = up.

All measurements are xacro properties at the top of `ros2_ws/src/lander_description/urdf/lander.urdf.xacro`. The workspace is mounted into the container, so after editing only a container restart is needed (no rebuild).

Visuals are simplified boxes/cylinders (approximate sensor sizes), only for rviz.

## Getting started

```bash
cd lander_description_zenoh_docker/docker/
bash ./docker_build.sh     # build image local/lander_description_zenoh:jazzy
bash ./docker_run.sh       # start container lander_description_zenoh (detached)
bash ./docker_stop.sh      # stop (and remove) the container
```

Logs: `docker logs -f lander_description_zenoh`

Check the transforms (with the Zenoh router running):

```bash
export RMW_IMPLEMENTATION=rmw_zenoh_cpp
ros2 run tf2_ros tf2_echo lander/base_footprint lander/livox_frame
ros2 run tf2_ros tf2_echo lander/base_footprint lander/theta_link
```

In rviz, set the fixed frame to `lander/base_footprint`: an object in front of the lander must appear along +X in the Livox point cloud.

## Project structure
- `docker/`: `Dockerfile`, `entrypoint.sh` and the build/run/stop scripts. Changes to these require a rebuild of the image.
- `ros2_ws/src/lander_description/`: ROS 2 package (`urdf/lander.urdf.xacro`, `launch/description.launch.py`). Mounted into the container and built by `colcon build` at every start.
