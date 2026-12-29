# The tests of the hw/sim module (the simulated chip itself), over the support of firmware/testing.
foreach(t hw_sim_test)
  tpp_firmware_test(${t})
endforeach()
