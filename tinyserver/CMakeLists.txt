
add_subdirectory(helpers)
add_subdirectory(timer)
add_subdirectory(base)
add_subdirectory(webserver)
add_subdirectory(webserver001)
add_subdirectory(webserver002)


# add_executable(tinyserver001 main.cpp)
# target_link_libraries(tinyserver001 helpers webserver001)

add_executable(tinyserver main.cpp)
target_link_libraries(tinyserver helpers timer base webserver webserver001 webserver002)
