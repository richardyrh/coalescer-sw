# rocket-gpu

## Memory Coalescing Unit

The coalescing unit currently lives in rocket-chip:
`generators/rocket-chip/src/main/scala/tilelink/Coalescing.scala`.

To run unit tests for the coalescing unit inside rocket-chip:

```bash
$ cd <chipyard-root>/sims/vcs
$ make SUB_PROJECT=coalescer run-binary BINARY=none
```

We also have a Chipyard SoC configuration where the coalescing unit is
integrated to the rest of the memory system.  We use C++ memtrace DPI module as
a "fake" core to drive the coalescing unit and everything down below.
To run this configuration:

```bash
$ cd <chipyard-root>/sims/vcs
$ make CONFIG=MemtraceCoreConfig run-binary BINARY=none
```

### Python reference model

Source: [coalescer/](coalescer/)

```bash
$ cd coalescer/
$ python run_file.py -i ../tracefiles/vecadd.core1.thread4.trace \
      -oc ../tracefiles/vecadd.core1.thread4.trace.coal.reference \
      -oe ../tracefiles/vecadd.core1.thread4.trace.evicted.reference
```

### Memtrace verification tests

Source: [trace/tester.cc](trace/tester.cc)

#### Building memtrace checker

```bash
$ cd trace/
$ mkdir build
$ cd build/
$ cmake ..
$ make
```

#### Running memtrace checker

Need to run the [Python reference model](#python-reference-model) first to generate golden trace
files that contain the expected memory requests.

```bash
$ cd trace/
$ build/tracetester ../tracefiles/vecadd.core1.thread4.trace.{coal,evicted}.reference \
      [path-to-chipyard]/sims/vcs/vecadd.core1.thread4.trace.memside.req
```
