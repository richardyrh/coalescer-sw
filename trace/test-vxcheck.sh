#!/bin/sh

set -ex

# --ignore=0x2000000-0x2100000   : CLINT registers
# --ignore=0x7fff0040-0x7fff0050 : argument binary with custom dest addr
# --ignore=0xff004040-0xff004050 : mcycle and minstret perf counter writes

build/vxcheck \
    --ignore=0x2000000-0x2100000 \
    --ignore=0x7fff0040-0x7fff0050 \
    --ignore=0xff004040-0xff004050 \
    --translate=0x20000-0x20100:0x100080-0x100180,0x28000-0x28100:0x100180-0x100280,0xc0100280-0xc0100380:0x100280-0x100380 \
    ../stimuli/vecadd.vcs.cores1.log \
    ../stimuli/vecadd.simx.cores1.log

build/vxcheck \
    --ignore=0x2000000-0x2100000 \
    --ignore=0x7fff0040-0x7fff0050 \
    --ignore=0xff004040-0xff004050 \
    --translate=0x20000-0x21000:0x101040-0x102040,0x28000-0x29000:0x102040-0x103040,0xc0103040-0xc0104040:0x103040-0x104040 \
    ../stimuli/sgemm.vcs.cores1.log \
    ../stimuli/sgemm.simx.cores1.log

# --ignore=0x2000000-0x2100000 \   # CLINT
# --ignore=0x7fff004c-0x7fff0064 \ # args.bin
# --ignore=0xff004000-0xff004800 \ # perf conuter
# --ignore=0x80002d00-0x80002f00 \ # fini_array
# --ignore=0xfef10000-0xfeffffff \ # register_exitproc
build/vxcheck \
    --ignore=0x2000000-0x2100000 \
    --ignore=0x7fff004c-0x7fff0064 \
    --ignore=0xff004000-0xff004800 \
    --ignore=0x80002d00-0x80002f00 \
    --ignore=0xfef10000-0xfeffffff \
    --translate=0x20000-0x20400:0x100080-0x100480,0x28000-0x28400:0x100480-0x100880,0xc0100880-0xc0100c80:0x100880-0x100c80 \
    ../stimuli/matmul.vcs.cores8.log \
    ../stimuli/matmul.simx.cores8.log

exit 0
# below are not guaranteed to work

build-release/vxcheck \
    --ignore=0x2000000-0x2100000 \
    --ignore=0x7fff0040-0x7fff0064 \
    --ignore=0xff004000-0xff004800 \
    --ignore=0x80002b00-0x80003fff \
    --ignore=0xfef10000-0xfeffffff \
    --translate=0x20000-0x20400:0x100080-0x100480,0xc0100180-0xc0100580:0x100180-0x100580 \
    /scratch/hansung/chipyard-gpu/sims/vcs/output/chipyard.harness.TestHarness.RadianceROMCacheConfig/sharedmem.bin.log \
    /scratch/hansung/src/vortex2/tests/opencl/sharedmem/sharedmem.simx.cores1.log

build-release/vxcheck \
    --ignore=0x2000000-0x2100000 \
    --ignore=0x7fff0040-0x7fff0064 \
    --ignore=0xff004000-0xff004800 \
    --ignore=0x80002b00-0x80003fff \
    --ignore=0xfef10000-0xfeffffff \
    --translate=0x20000-0x20100:0x100080-0x100180,0xc0100100-0xc0100200:0x100100-0x100200 \
    /scratch/hansung/chipyard-gpu/sims/vcs/output/chipyard.harness.TestHarness.RadianceROMCacheConfig/smemcoherence.bin.log \
    /scratch/hansung/src/vortex2/tests/opencl/smemcoherence/smemcoherence.simx.cores1.4warps.4threads.n16.log
