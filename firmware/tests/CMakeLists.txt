# The tests of the firmware member: on a computer, over the simulated chip (hw/sim) and Link's memory transport, with the test framework of link
# (googletest when it is installed, else the stand-in link/tests/minigtest). Added from firmware/CMakeLists.txt inside "if(TPP_BUILD_TESTS)".
if(TARGET GTest::gtest_main)
  set(tpp_fw_gtest GTest::gtest_main)
else()
  find_package(GTest QUIET)
  if(GTest_FOUND)
    set(tpp_fw_gtest GTest::gtest_main)
  elseif(TARGET tpp_link_minigtest)
    set(tpp_fw_gtest tpp_link_minigtest)
  else()
    add_library(tpp_firmware_minigtest STATIC "${TPP_REPO_ROOT}/link/tests/minigtest/gtest_main.cc")
    target_include_directories(tpp_firmware_minigtest PUBLIC "${TPP_REPO_ROOT}/link/tests/minigtest")
    set(tpp_fw_gtest tpp_firmware_minigtest)
  endif()
endif()

# What the tests need of link: the posix OS port and the memory transport of the board "host" (a build for another board has no tests here).
if(NOT (TARGET tpp_link_os AND TARGET tpp_link_memory))
  message(STATUS "firmware tests: link has no OS port and no memory driver for this board, so no firmware test is built")
  return()
endif()
find_package(Threads REQUIRED)

# One test program: firmware_NAME from NAME.cpp, with the library, the simulated chip, the host of the tests and the Link code of tests/fixture.
add_library(tpp_firmware_test_support STATIC host.cpp)
target_include_directories(tpp_firmware_test_support PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/fixture")
target_compile_options(tpp_firmware_test_support PRIVATE -fno-exceptions -fno-rtti)
target_link_libraries(tpp_firmware_test_support PUBLIC tpp_firmware tpp_firmware_hw_sim tpp_link_memory tpp_link_cpp tpp_link ${tpp_fw_gtest} Threads::Threads PRIVATE tpp_firmware_warnings)
function(tpp_firmware_test name)
  add_executable(firmware_${name} ${name}.cpp)
  target_link_libraries(firmware_${name} PRIVATE tpp_firmware_test_support tpp_firmware_warnings)
  target_compile_options(firmware_${name} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
  add_test(NAME firmware_${name} COMMAND firmware_${name})
endfunction()

foreach(t alarms_test wiring_test retained_test hw_sim_test parts_test rgb_test life_test boot_test safe_test crash_test safe_mode_test watchdog_test post_test restart_test e2e_test refusals_test
          log_ring_test counts_test pin_desk_test listener_test dimmer_test analog_test)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${t}.cpp")
    tpp_firmware_test(${t})
  endif()
endforeach()

# The C interface: the test and the owner's half of it, which is C.
tpp_firmware_test(app_c_test)
target_sources(firmware_app_c_test PRIVATE app_c_owner.c)
tpp_firmware_test(app_c_parts_test)
target_sources(firmware_app_c_parts_test PRIVATE app_c_parts_owner.c)
tpp_firmware_test(app_c_settings_test)
target_sources(firmware_app_c_settings_test PRIVATE app_c_settings_owner.c)

tpp_firmware_test(remembered_test)  # the message Remembered of a product, with an owner in C
target_sources(firmware_remembered_test PRIVATE app_c_remembered_owner.c)
tpp_firmware_test(claim_remembered_test)  # and the claim: a factory reset erases them
target_sources(firmware_claim_remembered_test PRIVATE app_c_remembered_owner.c)

foreach(t store_test claim_test claim_store_test claim_hold_test)  # the store and the claim
  tpp_firmware_test(${t})
endforeach()

foreach(t pin_desk_analog_test settings_test settings_store_test settings_allowed_test settings_fault_test settings_doubt_test claim_clean_test owner_record_test store_room_test write_budget_test write_time_test)  # the analog and PWM pins of commands, the settings
  tpp_firmware_test(${t})
endforeach()

foreach(t close_test refused_wiring_test early_session_test drop_test pads_test pwm_range_test)  # what an independent review found
  tpp_firmware_test(${t})
endforeach()

foreach(t colour_test colour_wheel_test fade_test glow_test kept_test number_test peer_test hold_test)  # colours, smooth changes of them, a peer that goes silent, the hold times
  tpp_firmware_test(${t})
endforeach()

tpp_firmware_test(transport_test)  # USB or Bluetooth, kept in the store

if(TARGET tpp_link_bluetooth_fake)  # Link's own tests are built too, with googletest: the runner over their fake Bluetooth stack
  tpp_firmware_test(bluetooth_test)
  target_link_libraries(firmware_bluetooth_test PRIVATE tpp_link_bluetooth_fake)
  set_tests_properties(firmware_bluetooth_test PROPERTIES TIMEOUT 60)  # real time: about 2 s
endif()

if(TARGET tpp_firmware_crypto)  # -DTPP_LINK_SECURITY=ON and an Mbed TLS 4 (crypto/CMakeLists.txt): Link's own protection
  tpp_firmware_test(secure_test)
  tpp_firmware_test(crypto_test)
  target_link_libraries(firmware_crypto_test PRIVATE tpp_firmware_mbedtls)
endif()

add_subdirectory(arduino)  # hw/arduino over a fake Arduino core

# Every C++ header of the member compiles alone (check_headers.sh takes the C headers only: see checks.conf), with link's include root and the strict warnings.
file(GLOB_RECURSE tpp_fw_hpp RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/../include" "${CMAKE_CURRENT_SOURCE_DIR}/../include/*.hpp")
set(tpp_fw_alone "")
foreach(h IN LISTS tpp_fw_hpp)
  string(MAKE_C_IDENTIFIER "${h}" id)
  file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/alone/${id}.cpp" CONTENT "#include \"${h}\"\n")
  list(APPEND tpp_fw_alone "${CMAKE_CURRENT_BINARY_DIR}/alone/${id}.cpp")
endforeach()
add_library(tpp_firmware_headers_alone OBJECT ${tpp_fw_alone})
target_link_libraries(tpp_firmware_headers_alone PRIVATE tpp_firmware tpp_firmware_warnings)
target_compile_options(tpp_firmware_headers_alone PRIVATE -fno-exceptions -fno-rtti)
