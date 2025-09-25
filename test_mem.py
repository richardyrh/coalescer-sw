#!/usr/bin/env python3

import argparse

def parse_memory_trace_line(line, buf_start):
    if ("STORE HEAP MEM" not in line) and ("STORE MEM" not in line):
        return None
    parts = line[line.find("THREAD=")+8:].strip().split(", ")
    address = int(parts[1][10:], 16)
    data = int(parts[2][5:], 16)

    region = address // 0x10000
    if region != 0xc010 and region != 0x0010:
        return None

    offset = address % 0x10000
    if (offset < buf_start):
        return None

    return offset - buf_start, data

def main():
    parser = argparse.ArgumentParser(description='''
Parses memory write traces from Vortex simX and VCS sim log and verifies
equivalence of the destination buffer content.''')
    parser.add_argument('a', type=str, help='input file A')
    parser.add_argument('b', type=str, help='input file B')
    parser.add_argument('-b', '--buf_start', type=int, help='buffer starting address', default=0x0240)
    parser.add_argument('-s', '--buf_size', type=int, help='buffer size in float32', default=64)
    parser.add_argument('-v', help='verbose', default=False)

    args = parser.parse_args()

    memory = [[0] * args.buf_size, [0] * args.buf_size]
    files = [args.a, args.b]
    for i in range(2):
        with open(files[i], 'r') as f:
            for line in f:
                memory_trace = parse_memory_trace_line(line, args.buf_start)
                if memory_trace is not None:
                    offset, data = memory_trace
                    memory[i][offset // 4] = data
        if args.v:
            print("file", i)
            for ii in range(0, len(memory[0]), 4):
                print(f'{ii * 4:08x}:', end=' ')
                for j in range(4):
                    index = ii + j
                    if index < len(memory[0]):
                        print(f'{memory[i][index]:08x}', end=' ')
                print()

    for i in range(len(memory[0])):
        if memory[0][i] != memory[1][i]:
            print(f"FAILED at index 0x{i:08x}")
            return
    print("SUCCESS: heap mem match")

if __name__ == "__main__":
    main()

