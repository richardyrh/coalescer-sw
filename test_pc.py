#!/usr/bin/env python3

import argparse
import re

def parse_trace_line(line, wid):
    if ("PC=" not in line):
        return None
    m = re.search(rf"wid={wid}.*PC=(\w+)", line)
    assert(m.group)
    pc = int(m.group(1), 16)
    return pc


def main():
    parser = argparse.ArgumentParser(description='''
Parses debug traces from Vortex simX and VCS sim log and verifies
architectural state equivalence.''')
    parser.add_argument('a', type=str, help='input file A')
    parser.add_argument('b', type=str, help='input file B')
    parser.add_argument('warpid', type=str, help='warp ID for which to check PCs')
    parser.add_argument('--verbose', help='print parsed PCs', action="store_true")

    args = parser.parse_args()

    file_a = open(args.a, 'r')
    file_b = open(args.b, 'r')
    while True:
        line_a = file_a.readline()
        line_b = file_b.readline()
        if not line_a or not line_b:
            if line_a:
                print(f"FAIL: remaining lines in '{args.a}'.")
                exit(1)
            if line_b:
                print(f"FAIL: remaining lines in '{args.b}'.")
                exit(1)
            break

        pc_a = parse_trace_line(line_a, args.warpid)
        pc_b = parse_trace_line(line_b, args.warpid)
        if not pc_a or not pc_b:
            if pc_a:
                print(f"FAIL: remaining pc in '{args.a}'.")
                exit(1)
            if pc_b:
                print(f"FAIL: remaining pc in '{args.b}'.")
                exit(1)
            break

        if args.verbose:
            print(f"{pc_a:x}, {pc_b:x}")

        if pc_a != pc_b:
            print(f"FAIL: pc mismatch: {pc_a:x} != {pc_b:x}")
            exit(1)

    file_a.close()
    file_b.close()

    print(f"SUCCESS: pc match {args.a} == {args.b}")
    exit(0)


if __name__ == "__main__":
    main()
