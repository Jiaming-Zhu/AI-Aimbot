cmake_minimum_required(VERSION 3.16)
project(MakcuDebuger VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets SerialPort)

set(LIB_SOURCES
    src/lib/SerialPort.cpp
    src/lib/AsciiProtocol.cpp
    src/lib/V2Protocol.cpp
    src/lib/MakcuClient.cpp
)

add_library(makcu_lib STATIC ${LIB_SOURCES})
target_include_directories(makcu_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/lib)
target_link_libraries(makcu_lib PUBLIC Qt6::SerialPort)

set(UI_SOURCES
    src/ui/MainWindow.cpp
    src/ui/SerialPanel.cpp
    src/ui/ConsolePanel.cpp
    src/ui/MousePanel.cpp
    src/ui/LogPanel.cpp
)

add_executable(makcu_debuger src/main.cpp ${UI_SOURCES})
target_include_directories(makcu_debuger PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/ui)
target_link_libraries(makcu_debuger PRIVATE makcu_lib Qt6::Widgets)
