from . import *
import pickle

class FIFOReqWindow():
    def __init__(self, depth, num_lanes, wait_timeout, watermark):
        self.buffer = [[BlankReq() for __ in range(depth)] for _ in range(num_lanes)]
        self.countdown = [wait_timeout - 1] * num_lanes
        self.wait_timeout = wait_timeout
        self.rptr = [0] * num_lanes
        self.wptr = [0] * num_lanes
        self.empty = [True] * num_lanes
        self.num_lanes = num_lanes
        self.depth = depth
        self.watermark = watermark
        self.low_water_level = [True] * num_lanes
        self.coalesce_en = [False] * num_lanes
        
        self.in_invalidate = [False] * depth * num_lanes
        self.in_invalidate_valid = False
        self.out_evicted = [BlankReq()] * self.num_lanes
        # TODO: maybe assert depth is pow of 2 for optimized r/w ptr logic
    
    def fifo_debug(self):
        for d in range(self.depth):
            for i in range(self.num_lanes):
                print("R" if self.rptr[i] == d else "-", end="")
                print("W" if self.wptr[i] == d else "-", end="")
                print("V" if self.buffer[i][d].valid else "-", end=" ")
                print(f"%{ADDR_WIDTH / 4}x" % self.buffer[i][d].addr, end=" ")
            print("")
        print("  countdown      ", self.countdown)
            
    def comb(self):
        for i in range(self.num_lanes):
            # enable coalescing when either fifo is high water level OR head is about to be evicted
            if self.wptr[i] == self.rptr[i]:
                self.low_water_level[i] = self.empty[i]
            else:
                self.low_water_level[i] = \
                    (((self.wptr[i] - self.rptr[i] + self.depth) % self.depth) < self.watermark)
            self.coalesce_en[i] = (not self.low_water_level[i]) or (not self.empty[i] and self.countdown[i] == 0)
        
                
    def tick(self):
        # note: due to forced eviction, these FIFOs will not create backpressure (i.e. always ready)
        #       however, TL can be congested, so will need to passthru ready from output
        #       if any lane is currently full and TL is not ready
        # note: in this scheme, when entries in the FIFO are invalidated due to being
        #       coalesced, they still take up a spot. this is not 100% efficient use of space
        
        # in practice, will not need to force zeros for no eviction; just force valid = 0
        evicted = [BlankReq() for _ in range(self.num_lanes)]
        prev_rptr = [x for x in self.rptr]

        reset_timer_global = False
        for i in range(self.num_lanes):
            lane = self.buffer[i]
            req = self.in_new_reqs[i]
            reset_timer = self.empty[i]
            if self.empty[i]:
                reset_timer_global = True
            full_evict = False
            if req.valid:
                # evict oldest request if fifo is full
                if (self.rptr[i] == self.wptr[i]) and (not self.empty[i]):
                    evicted[i] = lane[self.rptr[i]]
                    self.rptr[i] = (self.rptr[i] + 1) % self.depth
                    # set flags
                    reset_timer = True
                    reset_timer_global = True
                    full_evict = True
                    
                # fifo enqueue
                self.buffer[i][self.wptr[i]] = req
                self.wptr[i] = (self.wptr[i] + 1) % self.depth
                self.empty[i] = False                

                # do not reset countdown timer for every enq to reduce maximum latency
                # if reset here: max latency would be WAIT_TIMEOUT * DEPTH * 2
            
            if (self.countdown[i] == 0 or (not lane[self.rptr[i]].valid)) and \
                (not self.empty[i]) and (not full_evict):
                # no double eviction
                assert not evicted[i].valid
                
                # fifo dequeue
                evicted[i] = lane[self.rptr[i]]
                lane[self.rptr[i]] = BlankReq() # need to invalidate after updating evicted
                self.rptr[i] = (self.rptr[i] + 1) % self.depth
                self.empty[i] = (self.rptr[i] == self.wptr[i])
                
                reset_timer = True
                reset_timer_global = True

        # need to be making steady progress so update countdown
        # Synchronize countdown across all queues to disallow drift.  To allow
        # drift, update countdown individually in the above loop.
        for i in range(self.num_lanes):
            if reset_timer_global:
                self.countdown[i] = self.wait_timeout - 1
            else:
                self.countdown[i] = self.countdown[i] - 1
        
        if self.in_invalidate_valid:
            for i in range(self.num_lanes):
                for j in range(self.depth):
                    if self.in_invalidate[i][j]:
                        self.buffer[i][j].valid = False
                        if prev_rptr[i] == j:
                            evicted[i].valid = False
        
        self.out_evicted = evicted
        
class ShiftRegReqWindow():
    def __init__(self, depth, num_lanes, wait_timeout, watermark):
        self.buffer = [[BlankReq() for __ in range(depth)] for _ in range(num_lanes)]
        self.wait_timeout = wait_timeout
        self.countdown = [wait_timeout - 1] * num_lanes
        self.rptr = [0] * num_lanes
        self.wptr = [0] * num_lanes
        self.empty = [True] * num_lanes
        self.num_lanes = num_lanes
        self.depth = depth
        self.watermark = watermark
        self.low_water_level = [True] * num_lanes
        self.coalesce_en = [False] * num_lanes
        self.shift = [False] * self.num_lanes
        self.deq_done = [False] * self.num_lanes

        self.in_coalescable = [False] * self.num_lanes
        self.in_enq = [BlankReq()] * self.num_lanes
        self.out_enq_ready = [True] * self.num_lanes
        self.in_invalidate = [False] * depth * num_lanes
        self.in_invalidate_valid = False
        self.in_deq_ready = [False] * self.num_lanes
        self.out_deq = [BlankReq()] * self.num_lanes
        self.out_deq_valid = [False] * self.num_lanes
    
    def fifo_debug(self):
        for d in range(self.depth):
            for i in range(self.num_lanes):
                print("W" if self.wptr[i] == d else "-", end="")
                print("V" if self.buffer[i][d].valid else "-", end=" ")
                print(f"%{ADDR_WIDTH / 4}x" % self.buffer[i][d].addr, end=" ")
            print("")
        print(f"  countdown {self.countdown} shift {self.shift} empty {self.empty}")
        print(f"  invalidate {self.in_invalidate} inv_val {self.in_invalidate_valid} coalescable {self.in_coalescable}")
        print(f"  deq valid {self.out_deq_valid}")
            
    def comb(self):
        self.comb_single()
        self.comb_single()

        old = pickle.dumps(self)
        self.comb_single()
        new = pickle.dumps(self)
        if (old != new):
            raise RuntimeError("combinational logic not converged")

    def comb_single(self):
        shift_hint = not any([c and not (inv[0] and self.in_invalidate_valid)
                              for c, inv in zip(self.in_coalescable, self.in_invalidate)])
        synced_deq_valid = any([o and (not i) for o, i in zip(self.out_deq_valid, self.in_deq_ready)])

        for i in range(self.num_lanes):
            self.empty[i] = self.wptr[i] == 0
            self.shift[i] = (not synced_deq_valid) and (shift_hint or self.countdown[i] == 0) and (not self.empty[i])
            self.out_deq[i] = self.buffer[i][0]
            self.out_deq_valid[i] = self.buffer[i][0].valid and (not self.deq_done[i]) and (not self.in_coalescable[i])
            self.out_enq_ready[i] = (self.wptr[i] < self.depth) or self.shift[i]

            # enable coalescing when either buffer is high water level OR head is about to be evicted
            self.low_water_level[i] = self.empty[i] if self.wptr[i] == 0 else self.wptr[i] < self.watermark
            self.coalesce_en[i] = (not self.low_water_level[i]) or (not self.empty[i] and self.countdown[i] == 0)

    def tick(self):
        synced_enq_valid = any([x.valid for x in self.in_enq])

        reset_timer = False
        for i in range(self.num_lanes):
            if ENABLE_TIMER:
                if self.shift[i] or self.empty[i]:
                    self.countdown[i] = self.wait_timeout - 1
                else:
                    self.countdown[i] = self.countdown[i] - 1
            
            if self.shift[i]:
                self.buffer[i] = self.buffer[i][1:] + [BlankReq()]
                self.deq_done[i] = False
                if self.out_enq_ready[i] and synced_enq_valid: # swap for req.valid to allow drift
                    self.buffer[i][self.wptr[i] - 1] = self.in_enq[i]
                else:
                    self.wptr[i] -= 1
            else:
                if self.out_enq_ready[i] and synced_enq_valid: # swap for req.valid to allow drift
                    self.buffer[i][self.wptr[i]] = self.in_enq[i]
                    self.wptr[i] += 1
                self.deq_done[i] = self.deq_done[i] or (self.in_deq_ready[i] and self.out_deq_valid[i])

        if self.in_invalidate_valid:
            for i in range(self.num_lanes):
                for j in range(self.depth):
                    if self.in_invalidate[i][j]:
                        if self.shift[i] and j > 0:
                            self.buffer[i][j - 1].valid = False
                        elif not self.shift[i]:
                            self.buffer[i][j].valid = False

        # assert for synchronization
        assert all(self.shift) or (not any(self.shift)), "shift signals not in sync"
        assert all([wptr == self.wptr[0] for wptr in self.wptr]), "write pointers not in sync"