# Tests of the message layer (spec.md sections 5.4 step 8, 6.7, 7.3, 7.5, 9.2 and 9.3). Included from the top CMakeLists.txt.
foreach(t deliver_test publish_test result_test status_test)
  add_executable(messages_${t} ${t}.cc)
  target_include_directories(messages_${t} PRIVATE "${PROJECT_SOURCE_DIR}")
  target_compile_options(messages_${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
  target_link_libraries(messages_${t} PRIVATE tpp_link ${tpp_gtest} tpp_warnings)
  add_test(NAME messages_${t} COMMAND messages_${t})
endforeach()
