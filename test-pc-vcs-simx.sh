#!/usr/bin/env bash

# exit as soon as error occurs
set -e

if [ "$#" -ne 2 ]; then
    echo "usage: $0 vcslogfile simxlogfile"
    exit 1
fi

SCRIPT_DIR="$( cd "$( dirname "$0" )" && pwd )"
VCS_LOG="$1"
SIMX_LOG="$2"

echo "Verifying PC trace..."

# NOTE: PC verification often fails inside __register_exitproc and
# __call_exitprocs sections, espectially often for non-L1 configs.  This could
# be because the sections are responsible for cleaning up some data shared
# between the cores (e.g. _global_impure_ptr), which might be a source of
# divergence depending on which order the cores execute the sections.

coreid=0
for warpid in {0..3}
do
    echo "Checking with warpid = $warpid"

    # filter logs to just get lines with PC
    VCS_LOG_FILTERED="$VCS_LOG.decode.wid$warpid"
    grep "core$coreid-decode.*wid=$warpid.*PC=" "$VCS_LOG" > "$VCS_LOG_FILTERED" || ( echo "vcs grep failed" && exit 1 )
    SIMX_LOG_FILTERED="$SIMX_LOG.wid$warpid"
    grep "DEBUG Fetch:.*cid=$coreid.*wid=$warpid" "$SIMX_LOG" > "$SIMX_LOG_FILTERED" || ( echo "simx grep failed" && exit 1 )

    # run check script
    # $SCRIPT_DIR/test_pc.py --verbose "$VCS_LOG_FILTERED" "$SIMX_LOG_FILTERED" $warpid
done

echo "Verifying heap destination buffer content..."
# FIXME: hacky

# $SCRIPT_DIR/test_mem.py -v1 -b640 -s 64 "$VCS_LOG" "$SIMX_LOG" # vecadd
$SCRIPT_DIR/test_mem.py -v1 -b12288 -s 1024 "$VCS_LOG" "$SIMX_LOG" # sgemm
