import argparse

from coalescer.mem_resp import *
from coalescer.mem_req import *
from coalescer.consts import *
from coalescer.dut import *
import math

op_source = 0


def extract_info(line: str, word_size=WORD_WIDTH):
    tokens = line.strip().split()
    cycle = int(tokens[0])
    operation = tokens[1]
    lane = int(tokens[3])
    addr = int(tokens[4], 16)
    size = int(math.ceil(math.log2(int(tokens[6]))))
    data = int(tokens[5], 16)

    if size < word_size:
        # produce mask & shift data
        offset = addr % 4
        addr = addr - offset
        mask = ((1 << size) - 1) << offset
        data <<= offset * 8
    elif size == word_size:
        mask = (1 << size) - 1
        if addr % 4 != 0:
            raise ValueError(f"Unaligned 4-byte access at {hex(addr)}")
    else:
        mask = (1 << size) - 1
        print(f"Unsupported size {size} at cycle {cycle}")

    global op_source
    src_id = op_source
    op_source = (op_source + 1) % NUM_OLD_IDS
    if operation == "STORE":
        return lane, WriteReq(addr, word_size, mask, data, src_id)
    else:
        return lane, ReadReq(addr, word_size, src_id)


def read_file(filename: str):
    """a generator that returns stimuli for the current cycle when called"""
    cycle = 0
    with open(filename) as f:
        reqs = list([BlankReq() for _ in range(NUM_LANES)])
        for line in f:
            cycle_num = int(line.strip().split()[0])
            if cycle_num > cycle:
                yield reqs
                reqs = list([BlankReq() for _ in range(NUM_LANES)])
                for _ in range(cycle_num - cycle - 1):
                    yield reqs
                cycle = cycle_num

            assert cycle_num == cycle, "bug yikes"
            try:
                lane, req = extract_info(line)
                reqs[lane] = req
            except ValueError as e:
                print(f"Error processing line '{line.strip()}': {e}")
                continue


def req2trace(r, cycle, lane):
    return (
        f"{cycle} {'STORE' if r.op else 'LOAD'} 0 {lane} "
        f"{hex(r.addr)} {hex(r.data) if r.op else '0x0'} {2 ** r.size}\n"
    )


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("-i", "--input-file", help="Input file name", required=True)
    parser.add_argument("-o", "--output-file", help="Output file name. \
                If given, both evicted and coalesced requests will be \
                written to this file", nargs="?", default=None)
    parser.add_argument("-oe", "--output-evicted", help="Non coalesced output \
                file name, default stdout", nargs="?", default="evicted.trace")
    parser.add_argument("-oc", "--output-coal", help="Coalesced output file \
                name, default stdout", nargs="?", default="coal.trace")
    args = parser.parse_args()

    dut = Dut()

    cycle = 0

    if args.output_file:
        evicted_file = open(args.output_file, "w")
        coal_file = evicted_file
    else:
        evicted_file = open(args.output_evicted, "w")
        coal_file = open(args.output_coal, "w")

    for reqs in read_file(args.input_file):
        # print(cycle, ",".join(map(str, reqs)))
        accepted = False
        while not accepted:
            accepted, non_coal_out, coal_out = dut.tick(reqs, BlankResp())

            for i in range(len(non_coal_out)):
                e = non_coal_out[i]
                if e.valid:
                    evicted_file.write(req2trace(e, cycle, i))

            for i in range(len(coal_out)):
                c = coal_out[i]
                if c.valid:
                    coal_file.write(req2trace(c, cycle, i + len(non_coal_out)))

            cycle += 1

    if evicted_file:
        evicted_file.close()
    if coal_file:
        coal_file.close()


if __name__ == "__main__":
    main()
