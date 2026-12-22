// ROS 2 driver for the RICOH THETA V (live-streaming mode, UVC 1.5 H.264).
//
// Pipeline:  libuvc-theta (H.264 frames)  ->  GStreamer appsrc ! h264parse ! decoder
//            ! videorate (publish_rate) ! videoscale (output_width) ! videoconvert (BGR)
//            ! appsink  ->  image_transport (best-effort QoS)
//
// Publishes (relative to the node namespace):
//   image_raw             sensor_msgs/Image (bgr8, equirectangular)
//   image_raw/compressed  sensor_msgs/CompressedImage (JPEG, via image_transport plugin)

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <gst/app/gstappsink.h>
#include <gst/app/gstappsrc.h>
#include <gst/gst.h>
#include <gst/video/video.h>
#include <libusb-1.0/libusb.h>
#include <libuvc/libuvc.h>

#include <image_transport/image_transport.hpp>
#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/image.hpp>

// From ricohapi/libuvc-theta-sample (gst/thetauvc.h, built into libthetauvc.a in the image).
// Declared here because the upstream header's C++ guard has a typo (__cplsplus).
extern "C" {
uvc_error_t thetauvc_find_device(uvc_context_t *, uvc_device_t **, unsigned int);
uvc_error_t thetauvc_get_stream_ctrl_format_size(
  uvc_device_handle_t *, unsigned int, uvc_stream_ctrl_t *);
}

namespace
{
constexpr unsigned int THETAUVC_MODE_UHD_2997 = 0;  // 3840x1920 @ 29.97
constexpr unsigned int THETAUVC_MODE_FHD_2997 = 1;  // 1920x960  @ 29.97

constexpr uint16_t RICOH_VID = 0x05ca;
constexpr uint16_t THETA_V_STILL_PID = 0x0368;  // still-image (PTP/MTP) mode

// PTP (ISO 15740) constants
constexpr uint16_t PTP_CONTAINER_COMMAND = 1;
constexpr uint16_t PTP_CONTAINER_DATA = 2;
constexpr uint16_t PTP_CONTAINER_RESPONSE = 3;
constexpr uint16_t PTP_OP_OPEN_SESSION = 0x1002;
constexpr uint16_t PTP_OP_CLOSE_SESSION = 0x1003;
constexpr uint16_t PTP_OP_SET_DEVICE_PROP_VALUE = 0x1016;
constexpr uint16_t PTP_RC_OK = 0x2001;
constexpr uint16_t PTP_RC_SESSION_ALREADY_OPEN = 0x201E;
constexpr uint16_t PTP_RC_DEVICE_BUSY = 0x2019;
constexpr uint16_t THETA_PROP_SLEEP_STATE = 0xD80E;   // UINT8: 0 = awake, 1 = asleep
constexpr uint16_t THETA_PROP_CAPTURE_MODE = 0x5013;  // StillCaptureMode
constexpr uint16_t THETA_CAPTURE_MODE_LIVE = 0x8005;  // live streaming

void put_u16(std::vector<uint8_t> & b, uint16_t v)
{
  b.push_back(v & 0xff);
  b.push_back((v >> 8) & 0xff);
}

void put_u32(std::vector<uint8_t> & b, uint32_t v)
{
  for (int i = 0; i < 4; ++i) {b.push_back((v >> (8 * i)) & 0xff);}
}

// Switches a THETA V that is in still-image mode into live-streaming mode by sending the
// PTP command SetDevicePropValue(0x5013 = 0x8005) over USB. The camera then re-enumerates
// as 05ca:2712. Returns true if the command was accepted.
bool switch_theta_to_live(const rclcpp::Logger & log)
{
  libusb_context * ctx = nullptr;
  if (libusb_init(&ctx) != 0) {return false;}
  libusb_device_handle * h = libusb_open_device_with_vid_pid(ctx, RICOH_VID, THETA_V_STILL_PID);
  if (!h) {
    libusb_exit(ctx);
    return false;  // no camera in still-image mode
  }

  int iface = -1;
  uint8_t ep_in = 0, ep_out = 0;
  libusb_config_descriptor * cfg = nullptr;
  if (libusb_get_active_config_descriptor(libusb_get_device(h), &cfg) == 0) {
    for (int i = 0; i < cfg->bNumInterfaces && iface < 0; ++i) {
      const libusb_interface_descriptor & alt = cfg->interface[i].altsetting[0];
      if (alt.bInterfaceClass != LIBUSB_CLASS_IMAGE) {continue;}
      for (int e = 0; e < alt.bNumEndpoints; ++e) {
        const libusb_endpoint_descriptor & ep = alt.endpoint[e];
        if ((ep.bmAttributes & LIBUSB_TRANSFER_TYPE_MASK) != LIBUSB_TRANSFER_TYPE_BULK) {continue;}
        if (ep.bEndpointAddress & LIBUSB_ENDPOINT_IN) {
          ep_in = ep.bEndpointAddress;
        } else {
          ep_out = ep.bEndpointAddress;
        }
      }
      iface = alt.bInterfaceNumber;
    }
    libusb_free_config_descriptor(cfg);
  }

  bool claimed = false;
  bool ok = false;
  auto send = [&](uint16_t type, uint16_t code, uint32_t tid, const std::vector<uint8_t> & payload) {
      std::vector<uint8_t> b;
      put_u32(b, static_cast<uint32_t>(12 + payload.size()));
      put_u16(b, type);
      put_u16(b, code);
      put_u32(b, tid);
      b.insert(b.end(), payload.begin(), payload.end());
      int n = 0;
      return libusb_bulk_transfer(h, ep_out, b.data(), static_cast<int>(b.size()), &n, 2000) == 0 &&
             n == static_cast<int>(b.size());
    };
  auto response = [&](uint16_t & code) {
      uint8_t buf[512];
      int n = 0;
      if (libusb_bulk_transfer(h, ep_in, buf, sizeof(buf), &n, 5000) != 0 || n < 12) {return false;}
      const uint16_t type = buf[4] | (buf[5] << 8);
      code = buf[6] | (buf[7] << 8);
      return type == PTP_CONTAINER_RESPONSE;
    };

  do {
    if (iface < 0 || !ep_in || !ep_out) {
      RCLCPP_ERROR(log, "THETA (still mode) found, but no PTP bulk interface.");
      break;
    }
    libusb_set_auto_detach_kernel_driver(h, 1);
    if (libusb_claim_interface(h, iface) != 0) {
      RCLCPP_ERROR(log, "Cannot claim THETA PTP interface (is another process using the camera?).");
      break;
    }
    claimed = true;

    uint16_t rc = 0;
    std::vector<uint8_t> p;
    put_u32(p, 1);  // session id
    if (!send(PTP_CONTAINER_COMMAND, PTP_OP_OPEN_SESSION, 0, p) || !response(rc) ||
      (rc != PTP_RC_OK && rc != PTP_RC_SESSION_ALREADY_OPEN))
    {
      RCLCPP_ERROR(log, "PTP OpenSession failed (rc=0x%04x).", rc);
      break;
    }

    uint32_t tid = 1;
    // Wake the camera first: while asleep it answers every request with DeviceBusy.
    p.clear();
    put_u32(p, THETA_PROP_SLEEP_STATE);
    std::vector<uint8_t> d{0x00};  // UINT8 0 = awake
    if (send(PTP_CONTAINER_COMMAND, PTP_OP_SET_DEVICE_PROP_VALUE, tid, p) &&
      send(PTP_CONTAINER_DATA, PTP_OP_SET_DEVICE_PROP_VALUE, tid, d) && response(rc))
    {
      RCLCPP_INFO(log, "Wake-up request sent to THETA (rc=0x%04x).", rc);
    }
    ++tid;

    // Switch to live streaming; retry while the camera is still waking up (DeviceBusy).
    p.clear();
    put_u32(p, THETA_PROP_CAPTURE_MODE);
    d.clear();
    put_u16(d, THETA_CAPTURE_MODE_LIVE);
    for (int attempt = 0; attempt < 10; ++attempt, ++tid) {
      if (!send(PTP_CONTAINER_COMMAND, PTP_OP_SET_DEVICE_PROP_VALUE, tid, p) ||
        !send(PTP_CONTAINER_DATA, PTP_OP_SET_DEVICE_PROP_VALUE, tid, d) || !response(rc))
      {
        rc = 0;
        break;
      }
      if (rc != PTP_RC_DEVICE_BUSY) {break;}
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    if (rc != PTP_RC_OK) {
      RCLCPP_ERROR(log, "PTP SetDevicePropValue(0x5013=0x8005) failed (rc=0x%04x).", rc);
      break;
    }
    ok = true;

    // The camera usually drops off the bus right away; errors here are expected and ignored.
    if (send(PTP_CONTAINER_COMMAND, PTP_OP_CLOSE_SESSION, tid, {})) {response(rc);}
  } while (false);

  if (claimed) {libusb_release_interface(h, iface);}
  libusb_close(h);
  libusb_exit(ctx);
  return ok;
}
}  // namespace

class ThetaCameraNode : public rclcpp::Node
{
public:
  explicit ThetaCameraNode(const rclcpp::NodeOptions & options = rclcpp::NodeOptions())
  : Node("theta_camera", options)
  {
    camera_mode_ = normalize_mode(declare_parameter<std::string>("camera_mode", "2K"));
    output_width_ = declare_parameter<int>("output_width", 0);
    frame_id_ = declare_parameter<std::string>("frame_id", "theta_link");
    device_index_ = declare_parameter<int>("device_index", 0);
    decoder_ = declare_parameter<std::string>("decoder", "avdec_h264");
    auto_live_mode_ = declare_parameter<bool>("auto_live_mode", true);
    frame_timeout_ = declare_parameter<double>("frame_timeout", 5.0);
    publish_rate_ = declare_parameter<int>("publish_rate", 10);
    jpeg_quality_ = declare_parameter<int>("jpeg_quality", 70);

    std::string err;
    if (camera_mode_.empty() || !valid_width(output_width_, err) || !valid_rate(publish_rate_) ||
      !valid_quality(jpeg_quality_))
    {
      throw std::invalid_argument(
              "Invalid parameters: camera_mode must be '2K' or '4K'; output_width must be 0 or a "
              "multiple of 4 in [64, 3840]; publish_rate in [0, 30]; jpeg_quality in [1, 100]");
    }

    param_cb_ = add_on_set_parameters_callback(
      [this](const std::vector<rclcpp::Parameter> & params) {return on_set_params(params);});

    // Best effort, keep-last 1: on a slow link (WiFi) old frames are dropped instead of queued,
    // so latency stays low. Set best-effort reliability on the subscriber side (e.g. rviz) too.
    rmw_qos_profile_t qos = rmw_qos_profile_sensor_data;
    qos.depth = 1;
    pub_ = image_transport::create_publisher(this, "image_raw", qos);
    apply_jpeg_quality();

    if (uvc_init(&uvc_ctx_, nullptr) != UVC_SUCCESS) {
      throw std::runtime_error("uvc_init failed");
    }

    timer_ = create_wall_timer(std::chrono::seconds(1), [this]() {supervise();});
    RCLCPP_INFO(
      get_logger(), "THETA driver started (camera_mode=%s, output_width=%d, decoder=%s).",
      camera_mode_.c_str(), output_width_, decoder_.c_str());
  }

  // No destructor cleanup on purpose: libuvc-theta's uvc_stop_streaming() can deadlock and does not
  // stop the camera side of a bulk stream (the THETA then sends nothing after an in-process restart).
  // The process therefore never stops the stream itself: it exits and the OS releases the USB device.

  // Exit so that the launch file respawns the node with a fresh USB/UVC state.
  [[noreturn]] void restart_process(const std::string & reason)
  {
    RCLCPP_ERROR(get_logger(), "%s Restarting the driver process.", reason.c_str());
    std::fflush(stdout);
    std::fflush(stderr);
    std::_Exit(1);
  }

private:
  static std::string normalize_mode(const std::string & m)
  {
    if (m == "2K" || m == "2k" || m == "FHD") {return "2K";}
    if (m == "4K" || m == "4k" || m == "UHD") {return "4K";}
    return "";
  }

  static bool valid_width(int w, std::string & err)
  {
    if (w == 0 || (w >= 64 && w <= 3840 && w % 4 == 0)) {return true;}
    err = "must be 0 (native) or a multiple of 4 in [64, 3840]";
    return false;
  }

  static bool valid_rate(int r) {return r >= 0 && r <= 30;}
  static bool valid_quality(int q) {return q >= 1 && q <= 100;}

  // Forwards our jpeg_quality to the image_transport "compressed" plugin. The plugin's own
  // parameter name depends on the namespace (e.g. ".image_raw.compressed.jpeg_quality"), so it
  // is looked up instead of hard-coded.
  void apply_jpeg_quality()
  {
    int q;
    {
      std::lock_guard<std::mutex> lk(cfg_mutex_);
      q = jpeg_quality_;
    }
    const auto names = list_parameters({}, 0).names;
    for (const auto & name : names) {
      if (name != "jpeg_quality" && name.size() > 13 &&
        name.compare(name.size() - 13, 13, ".jpeg_quality") == 0)
      {
        set_parameter(rclcpp::Parameter(name, q));
      }
    }
  }

  rcl_interfaces::msg::SetParametersResult on_set_params(const std::vector<rclcpp::Parameter> & params)
  {
    rcl_interfaces::msg::SetParametersResult res;
    res.successful = true;
    std::string err;
    for (const auto & p : params) {
      const auto & n = p.get_name();
      if (n == "camera_mode" || n == "decoder" || n == "device_index") {
        // Changing these needs a new UVC stream, which only works reliably in a fresh process.
        res.successful = false;
        res.reason = n + " cannot be changed at runtime: set it in config/theta.yaml and restart "
          "the container";
      } else if (n == "output_width" && !valid_width(static_cast<int>(p.as_int()), err)) {
        res.successful = false;
        res.reason = "output_width " + err;
      } else if (n == "publish_rate" && !valid_rate(static_cast<int>(p.as_int()))) {
        res.successful = false;
        res.reason = "publish_rate must be in [0, 30] (0 = full camera rate)";
      } else if (n == "jpeg_quality" && !valid_quality(static_cast<int>(p.as_int()))) {
        res.successful = false;
        res.reason = "jpeg_quality must be in [1, 100]";
      }
    }
    if (!res.successful) {return res;}

    std::lock_guard<std::mutex> lk(cfg_mutex_);
    for (const auto & p : params) {
      const auto & n = p.get_name();
      if (n == "output_width") {
        output_width_ = static_cast<int>(p.as_int());
        width_changed_ = true;  // applied live to the scaler caps, the camera stream keeps running
      } else if (n == "frame_id") {
        frame_id_ = p.as_string();
      } else if (n == "auto_live_mode") {
        auto_live_mode_ = p.as_bool();
      } else if (n == "frame_timeout") {
        frame_timeout_ = p.as_double();
      } else if (n == "publish_rate") {
        publish_rate_ = static_cast<int>(p.as_int());
        rate_changed_ = true;
      } else if (n == "jpeg_quality") {
        jpeg_quality_ = static_cast<int>(p.as_int());
        jpeg_changed_ = true;  // forwarded from the timer (no set_parameter inside this callback)
      }
    }
    return res;
  }

  static std::string scale_caps(int out_w)
  {
    return out_w > 0 ?
           "video/x-raw,width=" + std::to_string(out_w) + ",height=" + std::to_string(out_w / 2) :
           "video/x-raw";  // native size (videoscale passes through)
  }

  // GStreamer videorate max-rate value for a publish_rate (0 = unlimited)
  static int max_rate(int publish_rate) {return publish_rate > 0 ? publish_rate : G_MAXINT;}

  // Runs every second: connects, applies live parameter changes, watchdog on frame flow.
  void supervise()
  {
    poll_bus();

    if (jpeg_changed_.exchange(false)) {
      apply_jpeg_quality();
      RCLCPP_INFO(get_logger(), "JPEG quality updated.");
    }

    if (!streaming_) {
      start_stream();
      return;
    }

    if (width_changed_.exchange(false)) {
      int out_w;
      {
        std::lock_guard<std::mutex> lk(cfg_mutex_);
        out_w = output_width_;
      }
      GstCaps * caps = gst_caps_from_string(scale_caps(out_w).c_str());
      g_object_set(scalecaps_, "caps", caps, nullptr);
      gst_caps_unref(caps);
      last_frame_ns_ = now_ns();  // allow time for renegotiation
      RCLCPP_INFO(
        get_logger(), "Output resolution set to %s.",
        out_w > 0 ? (std::to_string(out_w) + "x" + std::to_string(out_w / 2)).c_str() : "native");
    }

    if (rate_changed_.exchange(false)) {
      int rate;
      {
        std::lock_guard<std::mutex> lk(cfg_mutex_);
        rate = publish_rate_;
      }
      g_object_set(videorate_, "max-rate", max_rate(rate), nullptr);
      RCLCPP_INFO(get_logger(), "Publish rate set to %s.",
        rate > 0 ? (std::to_string(rate) + " Hz").c_str() : "full camera rate");
    }

    const double since = (now_ns() - last_frame_ns_.load()) * 1e-9;
    if (since > frame_timeout_) {
      restart_process("No frames for " + std::to_string(since) + " s.");
    }
    const uint64_t n = frame_count_.exchange(0);
    RCLCPP_INFO_THROTTLE(
      get_logger(), *get_clock(), 60000, "Publishing %ux%u at ~%lu fps.",
      out_w_.load(), out_h_.load(), static_cast<unsigned long>(n));
  }

  void start_stream()
  {
    std::string mode, decoder;
    int out_w, index, rate;
    bool auto_live;
    {
      std::lock_guard<std::mutex> lk(cfg_mutex_);
      mode = camera_mode_;
      decoder = decoder_;
      out_w = output_width_;
      rate = publish_rate_;
      index = device_index_;
      auto_live = auto_live_mode_;
    }

    if (thetauvc_find_device(uvc_ctx_, &dev_, static_cast<unsigned int>(index)) != UVC_SUCCESS) {
      dev_ = nullptr;
      const int64_t t = now_ns();
      const bool try_switch = auto_live && (t - last_switch_ns_) > 5'000'000'000LL;
      if (try_switch) {last_switch_ns_ = t;}
      if (try_switch && switch_theta_to_live(get_logger())) {
        RCLCPP_INFO(get_logger(), "Sent live-mode command to THETA, waiting for it to re-enumerate.");
      } else {
        RCLCPP_WARN_THROTTLE(
          get_logger(), *get_clock(), 10000,
          "No THETA in live-streaming mode found (USB 05ca:2712). Is the camera on and connected?");
      }
      return;
    }

    uvc_error_t r = uvc_open(dev_, &devh_);
    if (r != UVC_SUCCESS) {
      RCLCPP_ERROR(get_logger(), "uvc_open failed: %s", uvc_strerror(r));
      devh_ = nullptr;
      teardown();
      return;
    }

    uvc_stream_ctrl_t ctrl;
    const unsigned int theta_mode = (mode == "4K") ? THETAUVC_MODE_UHD_2997 : THETAUVC_MODE_FHD_2997;
    r = thetauvc_get_stream_ctrl_format_size(devh_, theta_mode, &ctrl);
    if (r != UVC_SUCCESS) {
      RCLCPP_ERROR(get_logger(), "Cannot negotiate %s H.264 stream: %s", mode.c_str(), uvc_strerror(r));
      teardown();
      return;
    }
    frame_interval_ns_ = static_cast<uint64_t>(ctrl.dwFrameInterval) * 100;

    const std::string desc =
      "appsrc name=src is-live=true format=time max-buffers=60 leaky-type=downstream ! "
      "h264parse ! queue max-size-buffers=10 ! " + decoder + " ! "
      // Every H.264 frame must be decoded, but frames above publish_rate are dropped right here,
      // before scaling, colour conversion, publishing and JPEG encoding.
      "videorate name=rate drop-only=true ! "
      "videoscale n-threads=2 ! capsfilter name=scalecaps ! "
      "videoconvert n-threads=2 ! video/x-raw,format=BGR ! "
      "appsink name=sink max-buffers=1 drop=true sync=false";

    GError * gerr = nullptr;
    pipeline_ = gst_parse_launch(desc.c_str(), &gerr);
    if (gerr) {
      RCLCPP_ERROR(get_logger(), "GStreamer pipeline error: %s\n  %s", gerr->message, desc.c_str());
      g_error_free(gerr);
      teardown();
      return;
    }
    appsrc_ = gst_bin_get_by_name(GST_BIN(pipeline_), "src");
    appsink_ = gst_bin_get_by_name(GST_BIN(pipeline_), "sink");
    scalecaps_ = gst_bin_get_by_name(GST_BIN(pipeline_), "scalecaps");
    videorate_ = gst_bin_get_by_name(GST_BIN(pipeline_), "rate");
    g_object_set(videorate_, "max-rate", max_rate(rate), nullptr);
    bus_ = gst_pipeline_get_bus(GST_PIPELINE(pipeline_));

    GstCaps * scaled = gst_caps_from_string(scale_caps(out_w).c_str());
    g_object_set(scalecaps_, "caps", scaled, nullptr);
    gst_caps_unref(scaled);

    GstCaps * caps = gst_caps_new_simple(
      "video/x-h264", "stream-format", G_TYPE_STRING, "byte-stream",
      "framerate", GST_TYPE_FRACTION, 30000, 1001, nullptr);
    gst_app_src_set_caps(GST_APP_SRC(appsrc_), caps);
    gst_caps_unref(caps);

    GstAppSinkCallbacks cbs{};
    cbs.new_sample = &ThetaCameraNode::on_new_sample;
    gst_app_sink_set_callbacks(GST_APP_SINK(appsink_), &cbs, this, nullptr);

    if (gst_element_set_state(pipeline_, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
      RCLCPP_ERROR(get_logger(), "Cannot start GStreamer pipeline:\n  %s", desc.c_str());
      teardown();
      return;
    }

    last_frame_ns_ = now_ns();  // first frame gets frame_timeout to arrive
    r = uvc_start_streaming(devh_, &ctrl, &ThetaCameraNode::on_uvc_frame, this, 0);
    if (r != UVC_SUCCESS) {
      RCLCPP_ERROR(get_logger(), "uvc_start_streaming failed: %s", uvc_strerror(r));
      teardown();
      return;
    }
    streaming_ = true;
    RCLCPP_INFO(
      get_logger(), "THETA streaming: camera %s (%s), output %s at %s.", mode.c_str(),
      mode == "4K" ? "3840x1920" : "1920x960",
      out_w > 0 ? (std::to_string(out_w) + "x" + std::to_string(out_w / 2)).c_str() : "native",
      rate > 0 ? (std::to_string(rate) + " Hz").c_str() : "full camera rate");
  }

  // Cleanup after a failed start (only called before uvc_start_streaming succeeded).
  void teardown()
  {
    streaming_ = false;
    if (pipeline_) {gst_element_set_state(pipeline_, GST_STATE_NULL);}
    if (appsrc_) {gst_object_unref(appsrc_); appsrc_ = nullptr;}
    if (appsink_) {gst_object_unref(appsink_); appsink_ = nullptr;}
    if (scalecaps_) {gst_object_unref(scalecaps_); scalecaps_ = nullptr;}
    if (videorate_) {gst_object_unref(videorate_); videorate_ = nullptr;}
    if (bus_) {gst_object_unref(bus_); bus_ = nullptr;}
    if (pipeline_) {gst_object_unref(pipeline_); pipeline_ = nullptr;}
    if (devh_) {uvc_close(devh_); devh_ = nullptr;}
    if (dev_) {uvc_unref_device(dev_); dev_ = nullptr;}
  }

  void poll_bus()
  {
    if (!bus_) {return;}
    while (GstMessage * msg = gst_bus_pop_filtered(
        bus_, static_cast<GstMessageType>(GST_MESSAGE_ERROR | GST_MESSAGE_WARNING)))
    {
      GError * e = nullptr;
      gchar * dbg = nullptr;
      const bool is_err = GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR;
      if (is_err) {gst_message_parse_error(msg, &e, &dbg);} else {gst_message_parse_warning(msg, &e, &dbg);}
      if (is_err) {
        RCLCPP_ERROR(get_logger(), "GStreamer: %s (%s)", e->message, dbg ? dbg : "");
      } else {
        RCLCPP_WARN(get_logger(), "GStreamer: %s (%s)", e->message, dbg ? dbg : "");
      }
      g_error_free(e);
      g_free(dbg);
      gst_message_unref(msg);
      if (is_err) {restart_process("GStreamer pipeline error.");}
    }
  }

  // libuvc thread: one H.264 access unit per UVC frame -> appsrc
  static void on_uvc_frame(uvc_frame_t * frame, void * ptr)
  {
    auto * self = static_cast<ThetaCameraNode *>(ptr);
    if (!frame || frame->data_bytes == 0 || !self->appsrc_) {return;}
    GstBuffer * buf = gst_buffer_new_allocate(nullptr, frame->data_bytes, nullptr);
    gst_buffer_fill(buf, 0, frame->data, frame->data_bytes);
    GST_BUFFER_PTS(buf) = frame->sequence * self->frame_interval_ns_;
    GST_BUFFER_DTS(buf) = GST_CLOCK_TIME_NONE;
    GST_BUFFER_DURATION(buf) = self->frame_interval_ns_;
    gst_app_src_push_buffer(GST_APP_SRC(self->appsrc_), buf);  // takes ownership
  }

  // GStreamer streaming thread: decoded BGR frame -> sensor_msgs/Image
  static GstFlowReturn on_new_sample(GstAppSink * sink, gpointer ptr)
  {
    auto * self = static_cast<ThetaCameraNode *>(ptr);
    GstSample * sample = gst_app_sink_pull_sample(sink);
    if (!sample) {return GST_FLOW_ERROR;}

    GstVideoInfo info;
    GstVideoFrame vf;
    if (!gst_video_info_from_caps(&info, gst_sample_get_caps(sample)) ||
      !gst_video_frame_map(&vf, &info, gst_sample_get_buffer(sample), GST_MAP_READ))
    {
      gst_sample_unref(sample);
      return GST_FLOW_OK;
    }

    const uint32_t w = GST_VIDEO_INFO_WIDTH(&info);
    const uint32_t h = GST_VIDEO_INFO_HEIGHT(&info);
    const uint32_t step = w * 3;
    const int src_stride = GST_VIDEO_FRAME_PLANE_STRIDE(&vf, 0);
    const auto * src = static_cast<const uint8_t *>(GST_VIDEO_FRAME_PLANE_DATA(&vf, 0));

    auto msg = std::make_unique<sensor_msgs::msg::Image>();
    msg->header.stamp = self->now();
    {
      std::lock_guard<std::mutex> lk(self->cfg_mutex_);
      msg->header.frame_id = self->frame_id_;
    }
    msg->width = w;
    msg->height = h;
    msg->encoding = "bgr8";
    msg->is_bigendian = 0;
    msg->step = step;
    msg->data.resize(static_cast<size_t>(step) * h);
    if (static_cast<uint32_t>(src_stride) == step) {
      std::memcpy(msg->data.data(), src, msg->data.size());
    } else {
      for (uint32_t y = 0; y < h; ++y) {
        std::memcpy(&msg->data[y * step], src + static_cast<size_t>(y) * src_stride, step);
      }
    }
    gst_video_frame_unmap(&vf);
    gst_sample_unref(sample);

    self->out_w_ = w;
    self->out_h_ = h;
    self->last_frame_ns_ = self->now_ns();
    self->frame_count_++;
    self->pub_.publish(*msg);
    return GST_FLOW_OK;
  }

  int64_t now_ns() const
  {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count();
  }

  // Parameters (guarded by cfg_mutex_)
  std::mutex cfg_mutex_;
  std::string camera_mode_, frame_id_, decoder_;
  int output_width_{0}, device_index_{0};
  bool auto_live_mode_{true};
  double frame_timeout_{5.0};
  int publish_rate_{10}, jpeg_quality_{70};
  std::atomic<bool> width_changed_{false}, rate_changed_{false}, jpeg_changed_{false};

  // ROS
  image_transport::Publisher pub_;
  rclcpp::TimerBase::SharedPtr timer_;
  rclcpp::node_interfaces::OnSetParametersCallbackHandle::SharedPtr param_cb_;

  // Camera / pipeline state
  uvc_context_t * uvc_ctx_{nullptr};
  uvc_device_t * dev_{nullptr};
  uvc_device_handle_t * devh_{nullptr};
  bool streaming_{false};
  uint64_t frame_interval_ns_{33366667};
  GstElement * pipeline_{nullptr};
  GstElement * appsrc_{nullptr};
  GstElement * appsink_{nullptr};
  GstElement * scalecaps_{nullptr};
  GstElement * videorate_{nullptr};
  GstBus * bus_{nullptr};
  std::atomic<int64_t> last_frame_ns_{0};
  int64_t last_switch_ns_{0};
  std::atomic<uint64_t> frame_count_{0};
  std::atomic<uint32_t> out_w_{0}, out_h_{0};
};

int main(int argc, char ** argv)
{
  gst_init(&argc, &argv);
  rclcpp::init(argc, argv);
  int ret = 0;
  try {
    auto node = std::make_shared<ThetaCameraNode>();
    rclcpp::spin(node);
  } catch (const std::exception & e) {
    RCLCPP_FATAL(rclcpp::get_logger("theta_camera"), "%s", e.what());
    ret = 1;
  }
  rclcpp::shutdown();
  // Skip destructors / uvc_stop_streaming (see restart_process); the OS releases the camera.
  std::fflush(stdout);
  std::fflush(stderr);
  std::_Exit(ret);
}
