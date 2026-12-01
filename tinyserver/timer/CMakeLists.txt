file(GLOB SRCS *.cpp)

add_library(timer ${SRCS})

target_include_directories(
    timer
    PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
