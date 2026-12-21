# Created by ktiays on 2026/11/18.
# Copyright (c) 2026 ktiays. All rights reserved.

cmake_minimum_required(VERSION 3.22)
project(KitGalleryAndroidRoot LANGUAGES CXX)

get_filename_component(UIUI_ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../../../../" ABSOLUTE)
add_subdirectory("${UIUI_ROOT_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/UiUi")
