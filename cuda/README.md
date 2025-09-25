This directory contains a simple CUDA workload to be used for memtrace
generation using NVBit, and then a C++ program that converts the NVBit output
to a trace file format that our simulation can understand.

Step 1: run vectoradd workload with NVBit trace enabled.
Use grep to filter by specific SM number:

```
LD_PRELOAD=/scratch/hansung/build/nvbit-1.5.5/tools/mem_trace_sm/mem_trace_sm.so ./vectoradd | grep "sm 0" > nvbit.vecadd.n100000.filter_sm0.log
```

Step 2: convert the log output into a trace file:
```
./tracegen nvbit.vecadd.n100000.filter_sm0.log > nvbit.vecadd.n100000.filter_sm0.trace
```
