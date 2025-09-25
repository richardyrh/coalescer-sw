from . import *

class MemReq:
    def __init__(self, op, addr, size, source, mask, data, valid):
        self.op = op
        self.addr = addr
        self.size = size
        self.source = source
        self.mask = mask
        self.data = data
        self.valid = valid

    @classmethod
    def blank(cls):
        return BlankReq()

class BlankReq(MemReq):
    def __init__(self):
        super(BlankReq, self).__init__(0, 0, 0, 0, 0, 0, False)
    
    def __str__(self):
        return "BlankReq"
        
class ReadReq(MemReq):
    def __init__(self, addr, size, source=0):
        super(ReadReq, self).__init__(0, addr, size, source, 0, 0, True)
    
    def __str__(self):
        return f"ReadReq #{self.source}(addr=0x%0{ADDR_WIDTH / 4}x, size=%d)" % (self.addr, self.size)

class WriteReq(MemReq):
    def __init__(self, addr, size, mask, data, source=0):
        super(WriteReq, self).__init__(1, addr, size, source, mask, data, True)
    
    def data_string(self):
        data_array = [self.data % (2 ** (WORD_SIZE * 8))]
        data = self.data >> (WORD_SIZE * 8)
        while data > 0:
            data_array.append(data % (2 ** (WORD_SIZE * 8)))
            data >>= (WORD_SIZE * 8)
        return "_".join(map(lambda x: f"%0{WORD_SIZE * 2}x" % x, reversed(data_array)))
    
    def __str__(self):
        return f"WriteReq #{self.source}(addr=0x%0{ADDR_WIDTH / 4}x, size=%d, mask=0x%0{2 ** DATA_BUS_SIZE / 4}x) " % \
                (self.addr, self.size, self.mask) + self.data_string()

