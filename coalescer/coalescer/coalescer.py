from .consts import *
from .mem_req import *


class MonoCoalescer:
    def __init__(self, size, window):
        self.size = size
        self.mask = (2 ** ADDR_WIDTH - 1) - (2 ** self.size - 1)  # ~(2 ** self.size - 1) for uint32
        print(f"initialized mono coalescer with size {size} and mask {hex(self.mask)}")
        self.window = window
        self.out_buffer = []

    def can_match(self, req0, req1):
        return (req0.op == req1.op) and \
            (req0.valid and req1.valid) and \
            (req0.addr & self.mask == req1.addr & self.mask)

    # fully combinational
    def coalesce(self):
        # note to self: potential clock gating opportunity here when no new requests
        # ignore invalid (including marked)
        buffer = self.window.buffer
        num_lanes = self.window.num_lanes

        # looks like a college list here
        targets = [lane[self.window.rptr[i]] for lane, i in zip(buffer, range(num_lanes))]
        # matches dimension = [lanes, lanes, depth]
        matches = [[[self.can_match(req, target) for req in lane] for lane in buffer] for target in targets]

        # store coalesce results

        # pick the best lane (with high water level)
        match_count = [sum([sum(mm) for mm in m]) for m in matches]  # PopCount in Chisel
        self.c_can_coalesce = [c > 1 for c in match_count]

        self.c_argmax = max(range(num_lanes), key=
        lambda i: match_count[i] if self.window.coalesce_en[i] else 0)

        self.c_base_addr = targets[self.c_argmax].addr & self.mask
        self.c_matches = matches[self.c_argmax]

        # if policy == 0:
        self.c_match_count = match_count[self.c_argmax]

        # if policy == 1: # calculate range coverage
        range_bits = 2 ** (self.size - WORD_WIDTH)  # check all word offsets
        get_offset_slice = lambda req: (req.addr >> WORD_WIDTH) & (range_bits - 1)  # [self.size-1:WORD_WIDTH]
        # offsets = [[get_offset_slice(req) for req in lane] for lane in buffer]
        self.c_hits = sum([  # for each offset, OR across buffer (addr = offset) and (match)
            any([any([(get_offset_slice(buffer[i][j]) == r) and self.c_matches[i][j]
                      for j in range(len(buffer[i]))])
                 for i in range(len(buffer))])
            for r in range(range_bits)])


class MultiCoalescer():
    def __init__(self, sizes, window, policy):
        self.sizes = list(sorted(sizes))
        self.coalescers = [MonoCoalescer(size, window) for size in self.sizes]
        self.policy = policy
        self.window = window
        self.chosen_size = -1
        self.out_coalescable = [False] * self.window.num_lanes
        self.out_invalidate = [False] * self.window.depth * self.window.num_lanes
        self.out_invalidate_valid = False
        self.out_req = None
        self.out_valid = False

    def comb(self):
        print("  low water level", self.window.low_water_level)
        print("  coalesce en    ", self.window.coalesce_en)
        if not any(self.window.coalesce_en):
            self.out_invalidate_valid = False
            self.out_valid = False
            self.chosen_size = -1
            return

        # consult each coalescer
        for coal in self.coalescers:
            coal.coalesce()

        coalescables, indices, base_addrs, matches, match_counts, hits = \
            zip(*[(c.c_can_coalesce, c.c_argmax, c.c_base_addr, c.c_matches, c.c_match_count, c.c_hits)
                  for c in self.coalescers])  # unzip

        chosen_size = -1
        # determine pick based on policy; each policy must at most 1 selection

        if self.policy == 0:  # threshold max
            # return the largest size result that meets its threshold
            for i in reversed(range(len(self.sizes))):
                if match_counts[i] >= THRESHOLDS[i]:
                    chosen_size = i
                    break
        elif self.policy == 1:  # coverage
            # returns the most covered coalescer result above bus width
            normalized_hits = [h << (MAX_SIZE - s) for h, s in zip(hits, self.sizes)]
            # require minimum 25% coverage
            print("  coverage       ", normalized_hits)
            if max(normalized_hits) > (2 ** (MAX_SIZE - 4)):
                # relies on behavior where ties resolve to first element
                # in HW, ties should resolve to the largest coalescer
                chosen_size = max(reversed(range(len(self.sizes))), key=lambda i: normalized_hits[i])

            if chosen_size == -1:
                normalized_match_counts = [match_counts[i] * 2 ** (3 - i) for i in range(len(match_counts))]
                chosen_candidate = max(list(range(len(match_counts))), key=lambda i: normalized_match_counts[i])
                if match_counts[chosen_candidate] > 1:
                    chosen_size = chosen_candidate

        elif self.policy == 2:  # max match min size
            # returns the smallest size result that has the maximum # of matches
            # TODO
            chosen_size = 0

        self.chosen_size = chosen_size

        if chosen_size != -1:
            base_addr = base_addrs[chosen_size]
            size = self.sizes[chosen_size]
            lane = indices[chosen_size]
            match = matches[chosen_size]

            # create coalesced request
            # TODO: this is janky
            head_req = self.window.buffer[lane][self.window.rptr[lane]]
            if head_req.op == 0:
                self.out_req = ReadReq(base_addr, size, get_new_id())
            elif head_req.op == 1:
                # per word data & mask mux
                # FIXME use active byte lanes
                coal_mask = 2 ** size - 1
                req_data, req_mask = [], []
                for i in range(2 ** (size - WORD_WIDTH)):
                    match_flattened = reduce(lambda x, y: x + y, match)
                    buffer_flattened = reduce(lambda x, y: x + y, self.window.buffer)

                    # one hot mux selection
                    # condition: matched & address fits
                    # matched: match_flattened

                    assert all([b.addr % WORD_SIZE == 0 for b in buffer_flattened]), f"addr not word-aligned"
                    # assert all([b.size >= WORD_WIDTH for b in buffer_flattened]), f"size not word-aligned"

                    sel_vec = [m and ((i << WORD_WIDTH) >= (b.addr & coal_mask))
                               and ((i << WORD_WIDTH) < (b.addr & coal_mask) + (2 ** b.size))
                               for m, b in zip(match_flattened, buffer_flattened)]

                    # priority encoder
                    pri_enc = max(range(len(sel_vec)), key=lambda i: sel_vec[i])
                    if any(sel_vec):
                        req_data.append(buffer_flattened[pri_enc].data)
                        req_mask.append(buffer_flattened[pri_enc].mask)
                    else:  # no writes on this word
                        req_data.append(0)  # could use x's
                        req_mask.append(0)  # must use 0s

                out_req_data = reduce(lambda x, y: (x << (WORD_SIZE * 8)) + y, reversed(req_data))  # concatenate
                out_req_mask = reduce(lambda x, y: (x << WORD_SIZE) + y, reversed(req_mask))  # concatenate

                self.out_req = WriteReq(base_addr, size, out_req_mask, out_req_data, get_new_id())

            else:
                assert False, "TODO: not implemented"

            self.out_invalidate = match

        self.out_valid = (chosen_size != -1)
        self.out_invalidate_valid = (chosen_size != -1)
        # transpose and then OR every coalescer for each lane
        self.out_coalescable = [any(lane) for lane in zip(*coalescables)]

    def tick(self):
        return
#         chosen_size = self.chosen_size

#         # mark coalesced results & invalidate
#         # note: this model assumes combinational invalidation, might need to update
#         if chosen_size != -1:
#             match = self.coalescers[chosen_size].c_matches

#             # update buffer state - invalidate coalesced requests
#             for i in range(self.window.num_lanes):
#                 for j in range(self.window.depth):
#                     if match[i][j]:
#                         self.window.buffer[i][j].valid = False
#             # TODO: mark per individual request segments
