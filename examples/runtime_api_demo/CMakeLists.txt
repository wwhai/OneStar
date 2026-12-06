cmake_minimum_required(VERSION 3.16)
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../components/OneStar"
    "${CMAKE_CURRENT_LIST_DIR}/../../pal/pal_esp32")
set(COMPONENTS main)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(onestar_runtime_api_demo)
