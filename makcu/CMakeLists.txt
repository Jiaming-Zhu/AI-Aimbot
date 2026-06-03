cmake_minimum_required(VERSION 3.16)
project(MakcuDebuger VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets SerialPort)

add_executable(makcu_debuger src/main.cpp)
target_link_libraries(makcu_debuger PRIVATE Qt6::Widgets)
