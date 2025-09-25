#include "SimMemTrace.h"

// Simple program that simulates how the Verilog side will use the DPI calls
int main(int argc, char **argv) {
  std::string filename = "../tracefiles/vecadd.core1.thread4.trace";
  if (argc > 1) {
    filename = argv[1];
  }

  unsigned char valid = 0;
  unsigned char ready = 1;
  unsigned long address = 0;
  unsigned char is_store = 0;
  int store_mask = 0;
  unsigned long data = 0;
  unsigned char finished = 0;

  memtrace_init(filename.c_str(), false);

  long cycle = 0;
  while (!finished) {
    for (int tid = 0; tid < 4; tid++) {
      memtrace_query(ready, cycle, tid, &valid, &address, &is_store,
                     &store_mask, &data, &finished);
    }
    cycle++;
  }

  return 0;
}
