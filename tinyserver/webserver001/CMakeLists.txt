
file(GLOB SRCS *.cpp)

message(STATIS "=================" ${SRCS})

add_library(webserver001 ${SRCS})

target_include_directories(
    webserver001
    PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(webserver001 webserver timer)
