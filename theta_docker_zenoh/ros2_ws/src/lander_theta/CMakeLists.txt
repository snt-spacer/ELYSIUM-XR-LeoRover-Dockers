cmake_minimum_required(VERSION 3.18)
project(lander_theta)

if(NOT CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 17)
endif()

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra)
endif()

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(image_transport REQUIRED)

# System libraries installed in the Docker image (see docker/Dockerfile)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GST REQUIRED IMPORTED_TARGET gstreamer-1.0 gstreamer-app-1.0 gstreamer-video-1.0)
pkg_check_modules(LIBUVC REQUIRED IMPORTED_TARGET libuvc)
pkg_check_modules(LIBUSB REQUIRED IMPORTED_TARGET libusb-1.0)
find_library(THETAUVC_LIB NAMES libthetauvc.a thetauvc REQUIRED)

add_executable(theta_node src/theta_node.cpp)
target_link_libraries(theta_node
  ${THETAUVC_LIB}
  PkgConfig::LIBUVC
  PkgConfig::LIBUSB
  PkgConfig::GST
)
ament_target_dependencies(theta_node rclcpp sensor_msgs image_transport)

install(TARGETS theta_node DESTINATION lib/${PROJECT_NAME})

install(
  DIRECTORY
    launch
    config
  DESTINATION
    share/${PROJECT_NAME}/
)

ament_package()
