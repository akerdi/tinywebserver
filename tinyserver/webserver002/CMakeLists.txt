
file(GLOB SRCS *.cpp)

add_library(webserver002 ${SRCS})

target_include_directories(
    webserver002
    PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(webserver002 webserver webserver001 timer)
