#!/usr/bin/env python3
"""
cloud_map_relay.py

Forwards rtabmap's cloud_map to the lander as <ns>/cloud_map_relay.

Why: the lander (lander_alignment, fusion) subscribes latched (TRANSIENT_LOCAL) over
the Wi-Fi. With rmw_zenoh, the latched publisher then sends missed-sample resends and
heartbeats as non-droppable messages. When those were sent from inside rtabmap, Wi-Fi
congestion blocked rtabmap's Zenoh session for up to 60 s (wait_before_close). That
stopped map->odom, and Nav2 aborted its goals.

This relay runs as its own process, so it has its own Zenoh session. If the link
stalls, only this relay blocks, never rtabmap or Nav2. It also cuts the Wi-Fi load:
  - at most one cloud every `period` s (alignment and fusion run on 5 s timers anyway);
  - xyz only (alignment and fusion read only x, y, z), ~2.7x smaller than XYZRGB.
Resolution is unchanged (no downsampling).

Subscribe to <ns>/cloud_map_relay (latched) on the lander, RViz and Unity, never to
<ns>/cloud_map from across the Wi-Fi.
"""

import numpy as np
import rclpy
from rclpy.node import Node
from rclpy.qos import QoSProfile, ReliabilityPolicy, DurabilityPolicy, HistoryPolicy
from sensor_msgs.msg import PointCloud2
from sensor_msgs_py import point_cloud2 as pc2

LATCHED = QoSProfile(
    depth=1,
    reliability=ReliabilityPolicy.RELIABLE,
    durability=DurabilityPolicy.TRANSIENT_LOCAL,
    history=HistoryPolicy.KEEP_LAST,
)


class CloudMapRelay(Node):

    def __init__(self):
        super().__init__('cloud_map_relay')
        self.period = float(self.declare_parameter('period', 5.0).value)
        self.latest = None
        # Same machine as rtabmap, so latching here never crosses the Wi-Fi.
        self.create_subscription(PointCloud2, 'cloud_map', self.cb, LATCHED)
        self.pub = self.create_publisher(PointCloud2, 'cloud_map_relay', LATCHED)
        self.create_timer(self.period, self.tick)
        self.get_logger().info(f'relaying cloud_map -> cloud_map_relay every <= {self.period:.1f} s (xyz only)')

    def cb(self, msg):
        # Cheap: just keep the newest map, convert only when sending.
        self.latest = msg

    def tick(self):
        if self.latest is None:
            return  # map unchanged since the last send; latching serves late joiners
        msg, self.latest = self.latest, None
        p = pc2.read_points(msg, field_names=('x', 'y', 'z'), skip_nans=True)
        xyz = np.stack([p['x'], p['y'], p['z']], axis=-1).astype(np.float32)
        self.pub.publish(pc2.create_cloud_xyz32(msg.header, xyz))


def main(args=None):
    rclpy.init(args=args)
    node = CloudMapRelay()
    try:
        rclpy.spin(node)
    except (KeyboardInterrupt, rclpy.executors.ExternalShutdownException):
        pass
    finally:
        node.destroy_node()
        rclpy.try_shutdown()


if __name__ == '__main__':
    main()
