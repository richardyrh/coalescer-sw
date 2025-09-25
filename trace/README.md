# trace

Verification utilities for post-processing RTL microarchitecture traces.

## Build

```
mkdir build
cmake -B build
cmake --build build -j
```

## golden

`golden` is a tool that parses memory writes from the RTL simulation trace, and
compares them against a binary file that contains the golden reference values
for those writes.

For a config with 2 cores, 8 warps, 8 threads and 4 LSU lanes:

```
build/golden -c2 -w8 -t8 -l4 --target=0xc0000000-0xc0001000 <rtl-trace>.log <golden-binary-file>.bin
```

## vxcheck

`vxcheck` is a tool that parses both the RTL simulation trace and the simX
simulation trace for memory accesses, and matches them against each other to
verify that the simulations exhibit identical memory behavior.

`vxcheck` supports ignoring accesses to specific address regions, or accesses
executed by instructions from specific PC regions, in the matching process.  It
also supports translating contiguous memory address regions between the two
simulations, which is handy when they use different memory maps.

```
build/vxcheck -c2 -w8 -t8 -l4 --ignore=0x0-0x40 --ignore=0xc040-0xbfffffff --ignore=0xc1000000-0xffffffff --translate=0x20000-0x24000:0x00040-0x04040,0x28000-0x2c000:0x4040-0x8040,0xc0000000-0xc0004000:0x8040-0xc040 <rtl-trace>.log <simx-trace>.log
```
