# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The MQTT client port (mqtt.h) and the minimal MQTT 5 client of our own that stands behind it on a computer (client/). A port for esp-mqtt or Zephyr is source only and not built
# here: see link/platforms/ports.md. Added from link/platforms/CMakeLists.txt for every board: the port and the codec need no OS and no board; the client needs the sockets port
# of the board.
add_library(tpp_link_mqtt_port INTERFACE) # the interface of the port: a header; a build adds the client of its stack
target_include_directories(tpp_link_mqtt_port INTERFACE "${TPP_REPO_ROOT}")
target_link_libraries(tpp_link_mqtt_port INTERFACE tpp_link_headers)

# The codec: the variable byte integer, the framing, the properties, the packets a client writes and the ones a broker sends. Pure, no socket, no allocation.
add_library(tpp_link_mqtt_codec STATIC client/decode.c client/encode.c client/props.c client/wire.c)
target_link_libraries(tpp_link_mqtt_codec PUBLIC tpp_link_mqtt_port PRIVATE tpp_link_warnings)

if(TARGET tpp_link_sockets AND TARGET tpp_link_os)
  add_library(tpp_link_mqtt_client STATIC client/client.c client/io.c client/receive.c)
  target_link_libraries(tpp_link_mqtt_client PUBLIC tpp_link_mqtt_codec tpp_link_sockets tpp_link_os PRIVATE tpp_link_warnings)
endif()

if(TPP_BUILD_TESTS)
  # The side of a broker in the codec: tests only.
  add_library(tpp_link_mqtt_peer STATIC client/peer.c client/peer_enc.c)
  target_link_libraries(tpp_link_mqtt_peer PUBLIC tpp_link_mqtt_codec PRIVATE tpp_link_warnings)
  tpp_link_host_test(mqtt_codec_test client/codec_test.cc tpp_link_mqtt_peer)
  tpp_link_host_test(mqtt_codec_broker_test client/codec_broker_test.cc tpp_link_mqtt_peer)
  if(TARGET tpp_link_mqtt_client)
    tpp_link_host_test(mqtt_client_test client/client_test.cc tpp_link_mqtt_client tpp_link_mqtt_peer)
    tpp_link_host_test(mqtt_client_fault_test client/client_fault_test.cc tpp_link_mqtt_client tpp_link_mqtt_peer)
  endif()
endif()
