#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

void parse_error(const char *line) {
  fprintf(stderr, "error: failed to parse line: [%s]\n", line);
  exit(EXIT_FAILURE);
}

void write_line(long cycle, bool is_store, const std::vector<long> &warp) {
  for (size_t lane = 0; lane < warp.size(); lane++) {
    printf("%ld %s 0 %ld ", cycle, (is_store ? "STORE" : "LOAD"), lane);
    printf("0x%lx ", warp[lane]);
    printf("0x0 "); // bogus data
    printf("4\n"); // size
  }
}

// currently just writing to stdout
bool process_line(long cycle, const char *line) {
  if (!strstr(line, "MEMTRACE:"))
    parse_error(line);

  // search for load/store first
  const char *needle_load = "LDG";
  const char *needle_store = "STG";
  bool is_store = false;
  const char *found = nullptr;
  if ((found = strstr(line, needle_load))) {
    is_store = false;
  } else if ((found = strstr(line, needle_store))) {
    is_store = true;
  } else {
    return false;
    parse_error(line);
  }

  std::vector<long> warp;

  const char *curr = found + 1;
  for (;;) {
    if (!(found = strstr(curr, "0x"))) {
      break;
    }

    long address = -1;
    int match = sscanf(found, "0x%lx", &address);
    if (match < 1) {
      // this shouldn't really happen
      parse_error(line);
    }

    warp.push_back(address);
    // advance to prevent double find
    curr = found + 1;
  }

  write_line(cycle, is_store, warp);

  return true;
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: %s filename\n", argv[0]);
    exit(EXIT_FAILURE);
  }

  FILE *fp = fopen(argv[1], "r");
  if (!fp) {
    fprintf(stderr, "error: failed to open file: %s\n", argv[1]);
    exit(EXIT_FAILURE);
  }

  char line[1000];

  long cycle = 0;
  while (fgets(line, sizeof(line), fp)) {
    cycle++;
    process_line(cycle, line);
  }

  fclose(fp);

  return 0;
}
