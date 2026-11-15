cmake_minimum_required(VERSION 3.16)

# One sdkconfig per build directory, so node 1 and node 2 keep their own Node ID.
set(SDKCONFIG "${CMAKE_BINARY_DIR}/sdkconfig" CACHE FILEPATH "Per-build configuration")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(cyber_link_433)
