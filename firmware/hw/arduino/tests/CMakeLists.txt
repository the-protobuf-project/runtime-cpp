# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# hw/arduino on a computer, over a small fake of the Arduino core (fake.cpp, fake_esp32.cpp and fake_ledc.cpp), and the check of the manifest. Each program has its own tpp_hw_*: the simulated chip is not
# linked. Added from firmware/CMakeLists.txt.
set(tpp_ard "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(tpp_ard_idf "${CMAKE_CURRENT_BINARY_DIR}/idf") # headers of ESP-IDF by name, each one line
foreach(h esp_err esp_log esp_partition esp_rom_sys nvs nvs_flash sdkconfig)
  file(GENERATE OUTPUT "${tpp_ard_idf}/${h}.h" CONTENT "#include \"idf_fake.h\"\n")
endforeach()

add_executable(firmware_arduino_pins_test pins_test.cpp fake.cpp fake_esp32.cpp fake_ledc.cpp "${tpp_ard}/pins.cpp" "${tpp_ard}/watch.cpp" "${tpp_ard}/pwm.cpp")
add_executable(firmware_arduino_analog_test analog_test.cpp fake.cpp fake_esp32.cpp fake_ledc.cpp "${tpp_ard}/pins.cpp" "${tpp_ard}/watch.cpp" "${tpp_ard}/pwm.cpp" "${tpp_ard}/adc.cpp"
               "${tpp_ard}/../esp-idf/entropy.c")
add_executable(firmware_arduino_adc_test adc_test.cpp fake.cpp fake_esp32.cpp fake_ledc.cpp "${tpp_ard}/pins.cpp" "${tpp_ard}/watch.cpp" "${tpp_ard}/pwm.cpp" "${tpp_ard}/adc.cpp"
               "${tpp_ard}/../esp-idf/entropy.c")
add_executable(firmware_arduino_entropy_test entropy_test.cpp "${tpp_ard}/../esp-idf/entropy.c") # the same file in both frameworks
add_executable(firmware_arduino_start_test start_test.cpp start_fake.cpp "${tpp_ard}/start.c" "${tpp_ard}/../esp-idf/store.c")
target_include_directories(firmware_arduino_start_test PRIVATE "${tpp_ard_idf}")
target_compile_definitions(firmware_arduino_start_test PRIVATE CONFIG_TPP_LINK_UART0=1 ARDUINO_USB_CDC_ON_BOOT=1 TPP_HW_ARDUINO=1)
set_source_files_properties("${tpp_ard}/start.c" PROPERTIES COMPILE_DEFINITIONS "freopen=tpp_test_freopen") # the test keeps its own output
foreach(t pins_test analog_test adc_test start_test entropy_test)
  # board.h is the one of the ESP32-S3: two declarations are used, and fake_esp32.cpp gives them.
  target_include_directories(firmware_arduino_${t} BEFORE PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${tpp_ard}" "${tpp_ard}/../esp-idf" "${CMAKE_CURRENT_SOURCE_DIR}/../../../include"
                             "${TPP_REPO_ROOT}/link/include" "${TPP_REPO_ROOT}/link/platforms/boards/esp32s3")
  target_compile_options(firmware_arduino_${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
  target_link_libraries(firmware_arduino_${t} PRIVATE tpp_firmware_gtest tpp_firmware_warnings)
  add_test(NAME firmware_arduino_${t} COMMAND firmware_arduino_${t})
endforeach()

add_test(NAME firmware_arduino_manifest COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/manifest.sh" "${TPP_REPO_ROOT}")
