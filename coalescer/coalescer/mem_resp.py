from . import *

class MemResp:
    def __init__(self, op, size, source, data, error, valid):
        self.op = op
        self.size = size
        self.source = source
        self.data = data
        self.error = error
        self.valid = valid

    @classmethod
    def blank(cls):
        return BlankResp()

class BlankResp(MemResp):
    def __init__(self):
        super(BlankResp, self).__init__(0, 0, 0, 0, 0, False)
    
    def __str__(self):
        return "BlankResp"
        
class ReadResp(MemResp):
    def __init__(self, size, source, data, error):
        super(ReadResp, self).__init__(0, size, source, data, error, True)
    
    def data_string(self):
        data_array = [self.data % (2 ** (WORD_SIZE * 8))]
        data = self.data >> (WORD_SIZE * 8)
        while data > 0:
            data_array.append(data % (2 ** (WORD_SIZE * 8)))
            data >>= (WORD_SIZE * 8)
        return "_".join(map(lambda x: f"%0{WORD_SIZE * 2}x" % x, reversed(data_array)))

    def __str__(self):
        return "ReadResp(ERROR)" if self.error else f"ReadResp #{self.source}(size={self.size}) " + \
                self.data_string()

class WriteResp(MemResp):
    def __init__(self, size, source, error):
        super(WriteResp, self).__init__(1, size, source, 0, error, True)
    
    def __str__(self):
        return "WriteResp(ERROR)" if self.error else f"WriteResp #{self.source}(size={self.size})"

