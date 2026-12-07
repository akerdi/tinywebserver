
file(GLOB SRCS *.cpp)

add_library(webserver ${SRCS})

target_include_directories(
    webserver
    PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(webserver helpers base timer)
