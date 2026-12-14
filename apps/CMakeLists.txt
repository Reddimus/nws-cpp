add_executable(nws_cli nws_cli.cpp)
target_link_libraries(nws_cli PRIVATE nws)
nws_apply_warnings(nws_cli)
