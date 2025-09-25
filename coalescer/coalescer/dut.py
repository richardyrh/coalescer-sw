from .consts import *
from .lsq import *
from .coalescer import *
from .window import *
from .writer import *


class Dut():
    def __init__(self):
        self.window = ShiftRegReqWindow(DEPTH, NUM_LANES, WAIT_TIMEOUT, WATERMARK)
        self.coal = MultiCoalescer(COAL_SIZES, self.window, COAL_POLICY)
        self.single_req_writers = [SingleReqWriter() for _ in range(2)]
        self.req_writer = MultiOutFIFO(MemReq, self.single_req_writers, 4)
        self.lsq = LSQ(NUM_NEW_IDS, NUM_LANES, NUM_OLD_IDS, self.window)

        self.cycle_count = 0

    def tick_spin(self, cycles=1):
        for _ in range(cycles):
            self.tick([BlankReq() for _ in range(NUM_LANES)], BlankResp())

    def tick(self, new_reqs, new_resp):
        print(f"\n======CYCLE {self.cycle_count}======")
        self.cycle_count += 1

        # combinational
        self.window.in_enq = new_reqs
        self.window.comb()
        self.coal.comb()
        self.window.in_invalidate = self.coal.out_invalidate
        self.window.in_invalidate_valid = self.coal.out_invalidate_valid
        self.window.in_coalescable = self.coal.out_coalescable
        self.window.in_deq_ready = [True] * NUM_LANES
        self.window.comb()
        self.window.fifo_debug()
        coal_req, coal_val = self.coal.out_req, self.coal.out_valid

        self.lsq.in_coal_req, self.lsq.in_coal_val = coal_req, self.coal.out_invalidate_valid
        self.lsq.in_resp = new_resp
        self.lsq.out_ready = [True] * NUM_LANES

        # self.lsq.print_debug()
        self.lsq.comb()  # calculate in_ready
        self.lsq.comb()  # use updated in_ready

        req_accepted = all([(not req.valid) or ready for req, ready in
                            zip(new_reqs, self.window.out_enq_ready)])

        resp_accepted = not new_resp.valid or self.lsq.in_ready

        # disabling req writer for now since we do not support multi-beat currently
        # self.req_writer.in_entry = self.coal.out_req
        # self.req_writer.in_valid = self.coal.out_valid

        # for w in self.single_req_writers:
        #     w.out_ready = True
        # self.req_writer.comb()

        self.lsq.in_matches = self.coal.out_invalidate

        if coal_val:
            print(f"{GREEN}[O] new coalesced request is generated:\n {str(coal_req)}{ENDC}")

        if any(self.window.out_deq_valid):
            print(f"{GREEN}[O] dequeued non-coalescable request:\n ",
                  "\n  ".join(map(lambda d: str(d), self.window.out_deq)), f"\n{self.window.out_deq_valid}{ENDC}")

        if new_resp.valid:
            print(f"{CYAN}[U] new resp\n {str(new_resp)}{ENDC}")

        if any([o.valid and r for o, r in zip(self.lsq.out_entries, self.lsq.out_ready)]):
            print("[I] lsq resp:\n ", "\n  ".join(map(lambda w: str(w), self.lsq.out_entries)))

        # if any(map(lambda w: w.out_req.valid, self.single_req_writers)):
        #     print("[W] req writer output:\n ", "\n  ".join(map(lambda w: str(w.out_req), self.single_req_writers)))

        print(f"{CYAN}[U] new reqs\n ", '\n  '.join(map(str, new_reqs)), ENDC)

        # sequential
        self.lsq.tick()
        self.window.tick()
        self.coal.tick()
        # self.req_writer.tick()

        # assert req_accepted, "stimulus request is dropped"
        # assert resp_accepted, "stimulus response is dropped"

        return req_accepted,\
            [d if v else BlankReq() for d, v in zip(self.window.out_deq, self.window.out_deq_valid)],\
            [(coal_val and coal_req) or BlankReq()]
