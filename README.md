# ELYSIUM-XR LeoRover Dockers

## Description
This repository contains the docker containers to launch the Leo Rover with the ELYSIUM-XR project configuration. The docker containers are based on ROS 2 Jazzy and use the `rmw_zenoh_cpp` ROS 2 middleware to communicate with each other. 

Inside this repo you will find the following docker containers:

- `livox_docker_zenoh`: contains the Livox MID 360 3D LiDAR docker to launch the sensor
- `zenoh_docker`: contains the Zenoh router configuration and launches a Zenoh router 
- `leorover_description_zenoh_docker`: contains the Leo Rover URDF description with the inverted mount for the Livox LiDAR (ELYSIUM-XR project configuration) 
- `realsense_docker_zenoh`: contains the RGB-D Realsense D455 launch and config files to run the camera with ROS 2
- `zenoh_to_fastrtps_docker`: contains Python relay scripts that publish `cmd_vel` data from Zenoh to Fast DDS over Jazzy in ROS 2 
- `rtabmap_livox_docker_zenoh`: contains the installation of `rtabmap_ros` with a custom ROS2 workspace that launches RTAB-Map for the Livox MID 360 LiDAR (multi-robot mapping + namespaced Nav2 on a rover, lander mapping on the lander). 
- `lander_description_zenoh_docker` (lander only): the lander's URDF description and static TFs
- `theta_docker_zenoh` (lander only): the lander's 360-degree Theta camera

## Pre-requisites

This repo assumes the following:

1. The Leo rover has been mounted with the appropriate hardware configuration (ELYSIUM-XR project configuration)
2. A static IP has been assigned to the on-board Nvidia Jetson and Rasberry Pi for the LunaLab network
3. The ROS 2 environment variables have been properly configured

For more questions regarding the ELYSIUM-XR project configuration for the Leo rover and the above listed pre-requisites, please contact: 

```
Alexandre Frantz 
alexandre.frantz@uni.lu
```

## Part 1 : First setup for Leo rover Docker containers

To launch all the docker containers and essentially initialize your ROS 2 nodes to work with the Leo you must first setup and configure the Docker containers on the Leo rover

1. Remotely connect to the rover via `ssh`

```bash
ssh <username>@<robot_ip>
```

2. Create a folder in side the `home/user` directory and clone the repo (`user` might be different depending on your Jetson config)

```bash 
mkdir LeoRover-Dockers && cd LeoRover-Dockers 
git clone https://github.com/snt-spacer/ELYSIUM-XR-LeoRover-Dockers.git
```

3. Setup environment variables for the Jetson in the `.bashrc`

Add the two lines at the end: 

```bash
export ROS_DOMAIN_ID=10
export ROS_NAMESPACE="leo0X"
```
The namespace is the rover's name: `Leo-06` → `ROS_NAMESPACE="leo06"`; on the lander it is `lander`. All machines of the multi-robot setup (rovers, lander, remote PC) use the same `ROS_DOMAIN_ID` (10).

4. Navigate to each docker container and build them (see README.md for each docker container)

Example (for each docker container): 

```bash
cd LeoRover-Dockers/ELYSIUM-XR-LeoRover-Dockers/leorover_description_zenoh_docker/docker
bash ./docker_build.sh
```
> Hint: Make sure you are connected to internet when building the docker containers, as you are pulling the `ros-jazzy` image and related ROS 2 packages.

### (Optional) If building on Nvidia Jetson Xavier NGX Tips 


### FIX: Default power mode throttling performance

When building the `livox_docker_zenoh` docker container, it is recommended to check your board's power mode. 

```bash
sudo nvpmodel -q 
```

If this output is anything else but this: 

```
MODE_20W_6CORE
8
```

Then make sure you switch your power mode to 20W with all 6 cores enabled by running this command: 

```bash
sudo nvpmodel -m 8
```

## Part 2: Per-machine settings (`.env`)

All tracked files are the same on every rover and on the lander; nothing is edited by hand per machine. Each container's `docker_run.sh` gets the machine's values through `machine_env.sh` (repo root), from a `.env` file next to it if set there, otherwise from `~/.bashrc`, and prints the values it uses and where each came from:

| Value | From | Used for |
|---|---|---|
| `ROS_NAMESPACE` | `.env`, else `~/.bashrc` (required) | topic namespace, TF prefix (`leo08/base_footprint`), Livox `frame_id`, Nav2, `cmd_vel` relay |
| `ROS_DOMAIN_ID` | `.env`, else `~/.bashrc` (required) | passed to every container |
| `ROLE` | `.env`, else `lander` if the namespace is `lander`, otherwise `rover` | RTAB-Map launch (lander vs multi-robot + Nav2), Zenoh router config |
| `LIDAR_IP` | `.env` (required for `livox_docker_zenoh`) | the Mid-360's address on the 192.168.1.x LiDAR network |
| `LIVOX_HOST_IP` | `.env`, else this machine's 192.168.1.x address | the Jetson's address on the LiDAR network |
| `ZENOH_CONFIG` | `.env`, else `zenoh_config_wifi_rover.json5` (rover) / `zenoh_config_wifi.json5` (lander) | router config in `zenoh_docker/zenoh_config/` |

Create `.env` once per machine from the template (it is git-ignored):

```bash
cd ELYSIUM-XR-LeoRover-Dockers
cp .env.example .env
vim .env        # set LIDAR_IP for this machine's Mid-360
```

`MID360_config.json` is a template (`@LIDAR_IP@`, `@HOST_IP@`): the Livox entrypoint writes the filled-in copy to `/tmp/MID360_config.json` inside the container at start-up.

Changing `.env` takes effect at the next `docker_run.sh` (no rebuild). Changing an `entrypoint.sh` needs a rebuild of that image (`docker_build.sh`), because it is copied into the image; launch files, configs and `ros2_ws/src` are mounted and only need a container restart.

### Updating with git

Machines only pull; changes are made and committed from a development PC (or committed on a robot and pushed right away), never left as local edits:

```bash
cd ELYSIUM-XR-LeoRover-Dockers
git status            # must show no modified files (.env is ignored)
git pull --ff-only
```

Then rebuild the images whose `entrypoint.sh` or `Dockerfile` changed and restart the containers.

## Part 3: Working with the Leo rover

You may directly skip to this section if Parts 1 and 2 have already been completed.

### Start the Leo rover Docker containers

Now that the docker containers have been built and configured accordingly, you can start them one by one, in this order: `zenoh_docker` (the router) first, then `leorover_description_zenoh_docker` (`lander_description_zenoh_docker` on the lander), `livox_docker_zenoh`, `rtabmap_livox_docker_zenoh`, `zenoh_to_fastrtps_docker` (rovers), and the `multi_robot_fusion` container last.

Navigate into the `/docker` sub-directory of each container and start them by executing the `docker_run.sh` script.

Example:

```bash
cd ELYSIUM-XR-LeoRover-Dockers/zenoh_to_fastrtps_docker/docker
bash ./docker_run.sh
```

You can check that the what docker container is running by typing `docker ps` in the terminal inside the Jetson.  

If you want to see what is happening inside the docker container without entering, you can use `docker logs container_name`.

You can also enter the docker container and run things alongside youself by running `docker exec -ti container_name bash` 

### Access ROS 2 topics through Zenoh

Once the docker containers are running on the rover, go ahead and start your Zenoh router on the remote PC. This Zenoh router connects to the one on the Leo rover, allowing you to visualize the ROS 2 topics from the rover.

In terminal 1 execute:

```bash

export RMW_IMPLEMENTATION=rmw_zenoh_cpp

export ZENOH_CONFIG_OVERRIDE='connect/endpoints=["tcp/192.168.88.XXX:7447"]'

export ROS_DOMAIN_ID=10

ros2 run rmw_zenoh_cpp rmw_zenohd
```

Then in terminal 2: 

```bash

export RMW_IMPLEMENTATION=rmw_zenoh_cpp

export ROS_DOMAIN_ID=10
```

For any ROS 2 command that you want to run henceforth, you will need to set the `RMW_IMPLEMENTATION` and `ROS_DOMAIN_ID`, each time. 

> Hint 1: if you haven't downloaded Zenoh for ROS 2 yet, go to this link:https://docs.ros.org/en/jazzy/Installation/RMW-Implementations/Non-DDS-Implementations/Working-with-Zenoh.html

> Hint 2: The IP-address for the `ZENOH_CONFIG_OVERRIDE` should be the correct IP address of your Leo Rover. The format is usually `192.168.88.1X3`, where `X` is the number ID of the Leo Rover (sticker on the back).

Once you have the Zenoh router running, go ahead and check if the topics are visible:

```bash
ros2 topic list 
```

You should see something along the lines of: 

```
/leo0X/cmd_vel
/leo0X/livox/lidar
/leo0X/cloud_map
....
```

> CAUTION: The LiDAR topic can take some time to appear and populate with data, therefore you can wait a couple of minutes. 
