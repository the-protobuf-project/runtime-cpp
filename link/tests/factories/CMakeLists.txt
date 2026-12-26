# The factories of udp, serial and memory over two links (Bazel: //link/tests/factories). Added from link/tests/CMakeLists.txt.
add_executable(factories_test factories_test.cc)
target_include_directories(factories_test PRIVATE "${TPP_REPO_ROOT}")
target_compile_options(factories_test PRIVATE -fno-exceptions -fno-rtti)
target_link_libraries(factories_test PRIVATE tpp_link_cpp tpp_link_udp tpp_link_serial tpp_link_memory tpp_link ${tpp_gtest} tpp_link_warnings)
add_test(NAME factories_test COMMAND factories_test)
