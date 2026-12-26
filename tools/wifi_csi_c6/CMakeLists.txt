# SPDX-License-Identifier: LicenseRef-FNCL-1.1
# Independent coprocessor project. Never included in a panel build.
cmake_minimum_required(VERSION 3.16)
set(IDF_TARGET esp32c6)
set(PROJECT_VER "3.1.0")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(betta_csi_c6)
