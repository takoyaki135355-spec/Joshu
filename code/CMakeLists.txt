# Root ESP-IDF CMake project used by PlatformIO's framework=espidf.
# Run all build commands from /code; do not generate a second native
# ESP-IDF project over this tree.

cmake_minimum_required(VERSION 3.16.0)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(joshu_firmware)
