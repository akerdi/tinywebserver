
file(GLOB SRCS *.cpp)

add_library(base ${SRCS})

target_include_directories(
    base
    PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(base helpers)
