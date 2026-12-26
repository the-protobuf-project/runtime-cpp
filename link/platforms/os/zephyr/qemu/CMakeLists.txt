# The QEMU test of the Zephyr OS port (link/platforms/os/zephyr/os.c) and of the hand-over queue, for the board qemu_cortex_m3 (a Cortex-M3, machine lm3s6965evb).
# run.sh configures, builds and runs it; the module of Link is named below, the two lines that an application adds (see link/platforms/zephyr/zephyr/module.yml).
cmake_minimum_required(VERSION 3.20.0)
get_filename_component(tpp_module "${CMAKE_CURRENT_LIST_DIR}/../../../zephyr" ABSOLUTE)
list(APPEND ZEPHYR_EXTRA_MODULES "${tpp_module}")
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(tpp_os_zephyr_qemu LANGUAGES C)
target_sources(app PRIVATE src/main.c src/test_clock.c src/test_os.c src/test_handover.c)
tpp_link_strict(src/main.c src/test_clock.c src/test_os.c src/test_handover.c) # the warnings of the repository, as errors, on our files (defined by the module)
