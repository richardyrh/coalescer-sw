from . import *

class SingleReqWriter():
    def __init__(self):
        self.curr_req = BlankReq()
        self.counter = 0
        self.state = 0
        
        self.counter_next = 0

        # req's include valid signal
        self.in_entry = BlankReq()
        self.in_ready = True
        self.out_req = BlankReq()
        self.out_ready = True

    # TODO: factor in output backpressure & do not countdown/passthru requests
    def comb(self):
        # self.in_ready = (self.state == 0)

        # new multi-beat burst write
        new_wr_req = self.in_entry.valid and self.in_ready and self.in_entry.op == 1 and self.in_entry.size > DATA_BUS_SIZE
        print(f"single writer debug: state {self.state}, in_entry {self.in_entry}, counter {self.counter}")
        if self.state == 0: # IDLE
            self.state_next = 1 if new_wr_req else 0
            # we want to flop input req because multicoalescer output is combinational
            self.curr_req_next = self.in_entry
            self.out_req = self.curr_req
            if new_wr_req:
                self.counter_next = 2 ** (self.in_entry.size - DATA_BUS_SIZE) - 1
        elif self.state == 1: # WRITE_BURST
            # self.curr_req_next = self.curr_req >> DATA_BUS_SIZE
            # self.out_req = self.curr_req % (2 ** DATA_BUS_SIZE)

            cr = self.curr_req
            data_bus_bytes = 2 ** DATA_BUS_SIZE
            # lsb_mask = mask[2**DATA_BUS_SIZE-1:0], mask_next = mask[:2**DATA_BUS_SIZE]
            # lsb_data = data[(2**DATA_BUS_SIZE)*8-1:0], data_next = data[:(2**DATA_BUS_SIZE)*8]
            lsb_req = WriteReq(cr.addr, cr.size, cr.mask % (2 ** data_bus_bytes), cr.data % (2 ** (data_bus_bytes * 8)))
            self.curr_req_next = WriteReq(cr.addr, cr.size, cr.mask >> data_bus_bytes, cr.data >> (data_bus_bytes * 8)) \
                                 if self.counter != 0 else self.in_entry

            self.out_req = lsb_req

            self.counter_next = self.counter - 1
            self.state_next = 0 if self.counter == 0 else 1

    def tick(self):
        self.curr_req = self.curr_req_next
        self.counter = self.counter_next
        self.state = self.state_next
        self.in_ready = (self.state == 0)
      
class SingleRespWriter():
    def __init__(self):
        self.in_ready = True
        self.in_entry = BlankResp()
        self.out_ready = True
        self.out_valid = None

    def comb(self):
        self.in_ready = self.out_ready
        self.out_entry = self.in_entry

    def tick(self):
        self.comb()

class MultiInFIFO():

    def __init__(self, data_type, consumer, max_in, capacity):
        self.data_type = data_type
        self.consumer = consumer
        self.capacity = capacity

        self.wptr = 0
        self.rptr = 0
        self.level = 0
        self.buffer = [data_type.blank() for _ in range(capacity)]

        self.in_available = capacity
        # assuming all valids are loaded at the front (i.e. no invalid gaps, starting @ 0)
        self.in_entries = [data_type.blank() for _ in range(max_in)]

    # TODO: empty 1 cycle rw
    def comb(self):
        self.num_valids = sum(map(lambda x: 1 if x.valid else 0, self.in_entries))
        self.wen = self.num_valids > 0 and self.num_valids <= self.in_available
        self.ren = self.consumer.in_ready and self.level > 0
        # print(f"  multi-in fifo: num valids {self.num_valids}, wen {self.wen}, ren {self.ren}, rptr {self.rptr}, wptr {self.wptr}")

        self.rptr_next = (self.rptr + 1) % self.capacity if self.ren else self.rptr
        self.wptr_next = (self.wptr + self.num_valids) % self.capacity if self.wen else self.wptr
        self.level_next = self.level + (self.num_valids if self.wen else 0) - (1 if self.ren else 0)

        self.consumer.in_entry = self.buffer[self.rptr] # TODO: passthrough logic
        self.consumer.comb()

    def tick(self):
        if self.wen:
            for i in range(self.num_valids):
                self.buffer[(self.wptr + i) % self.capacity] = self.in_entries[i]
       
        # TODO: maybe instead of invalidating buffer entry, add mux in front of out valid
        if self.ren: self.buffer[self.rptr] = self.data_type.blank()

        self.in_available = self.capacity - self.level_next
        self.rptr = self.rptr_next
        self.wptr = self.wptr_next
        self.level = self.level_next

        self.consumer.tick()

class MultiOutFIFO():
    
    def __init__(self, data_type, consumers, buffer_depth):
        self.num_outs = num_outs = len(consumers)
        self.depth = buffer_depth
        self.data_type = data_type
        
        self.wptr = 0
        self.rptr = 0
        self.empty = True
        self.buffer = [data_type.blank() for _ in range(buffer_depth)]
        
        self.in_ready = True
        self.in_entry = data_type.blank()
        self.in_valid = False
        
        self.consumers = consumers # [SingleWriter() for _ in range(num_outs)]
    
    def comb(self):
        self.in_ready = not (self.wptr == self.rptr and not self.empty)
        
        empty_rw = any(map(lambda w: w.in_ready, self.consumers)) and self.empty and self.in_valid
        
        self.ren = (any(map(lambda w: w.in_ready, self.consumers)) and (not self.empty)) or empty_rw
        self.wen = (self.in_valid and self.in_ready) or empty_rw
        
        self.rptr_next = (self.rptr + 1) % self.depth if self.ren else self.rptr
        self.wptr_next = (self.wptr + 1) % self.depth if self.wen else self.wptr
        self.empty_next = self.empty
        
        if self.ren and not self.wen:
            self.empty_next = self.rptr_next == self.wptr
        elif self.wen and not self.ren:
            self.wptr_next = (self.wptr + 1) % self.depth
            self.empty_next = False
        
        # arbiter, or really pri enc -> one hot
        grant = max(range(self.num_outs), key=lambda i: self.consumers[i].in_ready)
        print(f"fifo debug: ren {self.ren}, wen {self.wen}, empty_rw {empty_rw}, empty {self.empty}, grant {grant}")

        # TODO: maybe factor this part into a separate module
        for i in range(self.num_outs):
            if self.ren and grant == i:
                self.consumers[i].in_entry = self.buffer[self.rptr] if not empty_rw else self.in_entry
            else:
                self.consumers[i].in_entry = self.data_type.blank()
            self.consumers[i].comb()
            
    def tick(self):
        if self.wen: self.buffer[self.wptr] = self.in_entry
        if self.ren: self.buffer[self.rptr] = self.data_type.blank() # invalidate in HW
        self.wptr = self.wptr_next
        self.rptr = self.rptr_next
        self.empty = self.empty_next
        self.in_ready = not (self.wptr == self.rptr and not self.empty)

        for c in self.consumers:
            c.tick()
