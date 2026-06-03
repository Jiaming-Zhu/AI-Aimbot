cmake_minimum_required(VERSION 3.18)
project(AI_Aimbot_CPP LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

# --- Fetch ImGui (Auto Download) ---
include(FetchContent)
message(STATUS "Fetching ImGui...")
FetchContent_Declare(
  imgui
  URL      https://github.com/ocornut/imgui/archive/refs/tags/v1.90.4.zip
)
FetchContent_MakeAvailable(imgui)

# Define ImGui Sources
set(IMGUI_DIR ${imgui_SOURCE_DIR})
set(IMGUI_SOURCES
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_demo.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_dx11.cpp
    ${IMGUI_DIR}/backends/imgui_impl_win32.cpp
)

# --- Dependencies ---
# CUDA
if(DEFINED CUDA_TOOLKIT_ROOT_DIR)
    include_directories("${CUDA_TOOLKIT_ROOT_DIR}/include")
else()
    include_directories("C:/Program Files/NVIDIA GPU Computing Toolkit/CUDA/v13.1/include")
endif()
find_library(CUDART_LIB cudart HINTS "${CUDA_TOOLKIT_ROOT_DIR}/lib/x64" "C:/Program Files/NVIDIA GPU Computing Toolkit/CUDA/v13.1/lib/x64")

# OpenCV
find_package(OpenCV REQUIRED)
include_directories(${OpenCV_INCLUDE_DIRS})

# TensorRT
include_directories(${TRT_INCLUDE_DIR})
set(NVINFER_LIB "${TRT_LIB_DIR}/nvinfer_10.lib")
set(NVINFER_PLUGIN_LIB "${TRT_LIB_DIR}/nvinfer_plugin_10.lib")
set(NVONNXPARSER_LIB "${TRT_LIB_DIR}/nvonnxparser_10.lib")

# --- Include Directories ---
include_directories(src)
include_directories(${IMGUI_DIR})
include_directories(${IMGUI_DIR}/backends)

# --- Source Files ---
file(GLOB SOURCES_CPP "src/*.cpp")
file(GLOB HEADERS "src/*.h")
set(MAKCU_SOURCES
    src/makcu/MakcuProtocol.cpp
    src/makcu/MakcuSerialPort.cpp
)

# --- Executable ---
add_executable(${PROJECT_NAME} ${SOURCES_CPP} ${IMGUI_SOURCES} ${HEADERS})
target_sources(${PROJECT_NAME} PRIVATE ${MAKCU_SOURCES})

# --- Linking ---
target_link_libraries(${PROJECT_NAME} 
    ${OpenCV_LIBS}
    ${NVINFER_LIB}
    ${NVINFER_PLUGIN_LIB}
    ${NVONNXPARSER_LIB}
    ${CUDART_LIB}
    d3d11
    d3dcompiler
    dxgi
    dwmapi
)

# --- Lightweight algorithm tests (no TensorRT dependency) ---
option(BUILD_CONTROL_TESTS "Build control algorithm tests" ON)
if(BUILD_CONTROL_TESTS)
    add_executable(ControlAlgorithmTests tests/ControlAlgorithmTests.cpp)
    target_include_directories(ControlAlgorithmTests PRIVATE src ${OpenCV_INCLUDE_DIRS})
    target_link_libraries(ControlAlgorithmTests PRIVATE ${OpenCV_LIBS})

    add_executable(ControlRuntimeTests tests/ControlRuntimeTests.cpp)
    target_include_directories(ControlRuntimeTests PRIVATE src)
    target_sources(ControlRuntimeTests PRIVATE
        src/Config.cpp
        src/ControlLoop.cpp
        src/MouseOutput.cpp
        ${MAKCU_SOURCES}
    )
endif()
