// linkvec_run.cc: main of the command-line runner: linkvec_run FILE [CASE].
#include "driver.h"
#include "frame_real.h"

int main(int argc, char* const* argv) {
  return linkvec::RunMain(argc, argv, linkvec::RealFrame());
}
