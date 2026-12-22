# theta_docker_zenoh

## Description
This directory contains the files to build a Docker image that runs a ROS 2 driver for the **RICOH THETA V** 360° camera over USB. The camera's live H.264 stream is read with RICOH's [`libuvc-theta`](https://github.com/ricohapi/libuvc-theta), decoded with GStreamer and published as equirectangular images. The Docker uses ROS 2 Jazzy and Zenoh as the middleware (`rmw_zenoh_cpp`). Everything (libuvc-theta, GStreamer, decoders, ROS packages) is installed inside the image; nothing is installed on the Jetson.

Published topics (with `ROS_NAMESPACE=lander`):

| Topic | Type | Content |
|---|---|---|
| `/lander/theta/image_raw` | `sensor_msgs/Image` | `bgr8` equirectangular frames |
| `/lander/theta/image_raw/compressed` | `sensor_msgs/CompressedImage` | JPEG (encoded only while someone subscribes) |

Frame id: `lander/theta_link`. Default output: **1280x640 at 10 Hz**, JPEG quality 70 (~76 KB per frame, **~0.76 MB/s ≈ 6 Mbit/s** on the compressed topic).

QoS is **best effort, keep-last 1**: on a slow link (WiFi) old frames are dropped instead of queued, so the latency stays low. If a viewer shows nothing, set its reliability to *Best Effort* (e.g. rviz Image display → Topic → Reliability Policy).

> Over WiFi, only view the `compressed` topic: a raw 1280x640 frame is ~2.5 MB (~25 MB/s at 10 Hz).

There is no `camera_info` topic on purpose: the image is an already-stitched equirectangular 360° panorama, which has no valid pinhole/fisheye calibration model.

## Getting started

```bash
cd theta_docker_zenoh/docker/
bash ./docker_build.sh     # build image local/theta_zenoh:jazzy
bash ./docker_run.sh       # start container lander_theta_zenoh (detached)
bash ./docker_stop.sh      # stop (and remove) the container
```

Logs: `docker logs -f lander_theta_zenoh` — Shell: `docker exec -ti lander_theta_zenoh bash`

The Zenoh router (`zenoh_docker`) must be running for the topics to be visible to other nodes.

## Camera live-streaming mode
The THETA V only streams video in **live mode** (USB ID `05ca:2712`). When powered on normally it is in still-image mode (`05ca:0368`).
With `auto_live_mode: true` (default) the driver automatically sends the PTP command that switches the camera into live mode, then waits for it to reconnect. You can also switch manually: with the camera off, hold the **Mode** button and press **Power** until "LIVE" is shown.

Check the current mode on the Jetson with `lsusb | grep -i ricoh`.

The driver reconnects automatically if the camera is unplugged or stops sending frames.

## Configuration (no rebuild needed)
Parameters live in `ros2_ws/src/lander_theta/config/theta.yaml`, which is mounted into the container. Edit it, then restart the container (`docker_stop.sh` + `docker_run.sh`).

| Parameter | Default | Live change | Description |
|---|---|---|---|
| `camera_mode` | `"2K"` | no | Camera stream: `"2K"` = 1920x960, `"4K"` = 3840x1920 (always 29.97 fps). The THETA V only provides these two. |
| `output_width` | `1280` | **yes** | `0` = native. Otherwise downscale to `output_width x output_width/2`, e.g. `1280`, `960`, `640` (multiple of 4). |
| `publish_rate` | `10` | **yes** | Published frame rate in Hz (1-30), `0` = full camera rate. Extra frames are dropped right after H.264 decoding. |
| `jpeg_quality` | `70` | **yes** | JPEG quality (1-100) of the `compressed` topic. |
| `image_raw.enable_pub_plugins` | raw, compressed | no | image_transport plugins to advertise (theora / zstd / compressedDepth disabled). |
| `device_index` | `0` | no | Which THETA, if several are connected. |
| `auto_live_mode` | `true` | yes | Auto-switch the camera from still-image to live mode. |
| `decoder` | `"avdec_h264"` | no | GStreamer H.264 decoder element (CPU). |
| `frame_timeout` | `5.0` | yes | Restart the driver if no frame for this many seconds. |

Change resolution, rate and JPEG quality **live**, without restarting anything (they reset to the YAML values when the container restarts):

```bash
ros2 param set /lander/theta/theta_camera output_width 960   # 960x480
ros2 param set /lander/theta/theta_camera output_width 0     # back to native 1920x960
ros2 param set /lander/theta/theta_camera publish_rate 5     # 5 Hz (0 = full ~30 Hz)
ros2 param set /lander/theta/theta_camera jpeg_quality 50
```

`camera_mode`, `decoder` and `device_index` are rejected at runtime: set them in the YAML and restart the container. (libuvc-theta cannot reliably stop and restart the camera stream inside a running process, so the driver never does; on camera loss or no frames it exits and the launch file respawns it after 3 s.)

Measured on the Orin Nano (CPU decoding):

| Setting | `image_raw` | `image_raw/compressed` |
|---|---|---|
| **Default: 2K -> 1280x640, 10 Hz, JPEG 70** | 10 fps | 10 fps, ~0.76 MB/s (~0.52 MB/s at JPEG 40) |
| 2K native (1920x960), full rate | ~28-30 fps | ~20 fps (JPEG encoding is CPU-bound) |
| 2K -> 960x480, full rate | ~30 fps | ~30 fps |
| 4K native (3840x1920), full rate | ~7 fps | — |
| 4K -> 1920x960, full rate | ~13 fps | — |

## Project structure
- `docker/` — `Dockerfile`, `entrypoint.sh` and the build/run/stop scripts. Changes to `Dockerfile` or `entrypoint.sh` require a rebuild of the image.
- `ros2_ws/src/lander_theta/` — ROS 2 package (C++ driver node, launch files, config). Mounted into the container and compiled by `colcon build` at every container start (~30 s), so code/config changes only need a container restart.

## Notes
- The Orin Nano has no hardware video encoder; H.264 decoding (and JPEG compression) run on the CPU (~1 core at 2K). 2K is the recommended setting; 4K does not reach 30 fps.
- `docker_run.sh` uses `--stop-signal SIGINT` so `docker stop` shuts the ROS 2 launch down cleanly (~5 s).
- Topics are only visible to other nodes when a Zenoh router is running (`zenoh_docker`).
- The THETA V needs firmware 3.x or newer for USB live streaming (UVC 1.5 H.264).
- The camera is powered/charged over USB while streaming; it gets warm during long sessions.

## Future milestones

### Depth for the 360° image from the Livox MID-360
The THETA V cannot produce depth: its two back-to-back fisheye lenses face opposite directions and only overlap in a thin strip at the stitching seam, so there is no usable stereo baseline. Depth will instead come from the Livox MID-360 already running on the lander (`livox_docker_zenoh`), which also has a 360° field of view.

Planned approach:
1. **Extrinsic calibration** of the THETA with respect to the MID-360 (rotation + translation between `lander/theta_link` and the LiDAR frame), published as a static TF.
2. **Projection node** that transforms each LiDAR point into the camera frame and projects it onto the equirectangular image (longitude/latitude → pixel), matching LiDAR scans and camera frames by timestamp.
3. **Outputs:**
   - a sparse metric depth image aligned with `image_raw` (e.g. `/lander/theta/depth`, `32FC1`, metres),
   - a colourised point cloud (RGB from the THETA image on each LiDAR point).
4. Optionally densify the sparse depth (interpolation or a learned depth-completion model guided by the image).

Needed: the MID-360 point cloud topic and frame name, and an initial measurement of the camera mounting offset relative to the LiDAR.
