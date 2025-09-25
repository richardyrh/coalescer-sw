import random
from coalescer import *

def write_test(dut):
    rand_wr = lambda addr, size=WORD_SIZE: WriteReq(addr, size, random.getrandbits(WORD_SIZE), 
                                                    random.getrandbits(WORD_SIZE * 8))
    no_resp = BlankResp()

    dut.tick([rand_wr(0x100050), rand_wr(0x100054), rand_wr(0x100058), rand_wr(0x10005c)], no_resp)
    dut.tick([rand_wr(0x100060), rand_wr(0x100064), rand_wr(0x100068), rand_wr(0x10006c)], no_resp)
    dut.tick_spin()
    dut.tick_spin()
    dut.tick_spin()
    dut.tick_spin()

    # TODO here: 16 doesn't work because the coalescer does not support non-word accesses yet
    dut.tick([rand_wr(0x300040, 2), rand_wr(0x300048, 16), rand_wr(0x300050, 2), rand_wr(0x300058, 2)], no_resp)
    dut.tick([rand_wr(0x300060, 2), rand_wr(0x300068, 2), rand_wr(0x300070, 2), rand_wr(0x300078, 2)], no_resp)
    dut.tick_spin()
    dut.tick([rand_wr(0x400040, 2), rand_wr(0x400048, 2), rand_wr(0x400050, 2), rand_wr(0x410058, 2)], no_resp)
    dut.tick([rand_wr(0x400060, 2), rand_wr(0x400068, 2), rand_wr(0x400070, 2), rand_wr(0x400078, 2)], no_resp)
    dut.tick_spin()
    dut.tick_spin()
    dut.tick_spin()
    dut.tick_spin()
    dut.tick_spin()
    dut.tick_spin()
    dut.tick_spin()

def read_test(dut):
    no_resp = BlankResp()

    # reading shared memory
    dut.tick([ReadReq(0xfeffffdc, 2), ReadReq(0xfeffffdc, 2), ReadReq(0xfeffffdc, 2), ReadReq(0xfeffffdc, 2)], no_resp)
    dut.tick_spin()
    dut.tick_spin()
    dut.tick([ReadReq(0xfeffffdc, 2), ReadReq(0xfeffffdc, 2), ReadReq(0xfeffffdc, 2), ReadReq(0xfeffffdc, 2)], no_resp)
    dut.tick_spin()
    dut.tick_spin()
    dut.tick_spin()
    dut.tick_spin()

    dut.tick([ReadReq(0x100050, 2), ReadReq(0x100054, 2), ReadReq(0x100058, 2), ReadReq(0x10005c, 2)])
    dut.tick([ReadReq(0x100060, 2), ReadReq(0x100064, 2), ReadReq(0x100068, 2), ReadReq(0x10006c, 2)])
    dut.tick_spin()
    dut.tick_spin()
    dut.tick_spin()
    dut.tick_spin()

    dut.tick([ReadReq(0x300040, 2), ReadReq(0x300048, 2), ReadReq(0x300050, 2), ReadReq(0x300058, 2)])
    dut.tick([ReadReq(0x300060, 2), ReadReq(0x300068, 2), ReadReq(0x300070, 2), ReadReq(0x300078, 2)])
    dut.tick_spin()
    dut.tick_spin()
    dut.tick_spin()
    dut.tick_spin()


    # dut.tick([ReadReq(0x100050, 2), ReadReq(0x100060, 2), ReadReq(0x100070, 2), ReadReq(0x100080, 2)])
    # dut.tick([ReadReq(0x100090, 2), ReadReq(0x1000a0, 2), ReadReq(0x1000b0, 2), ReadReq(0x1000c0, 2)])
    # dut.tick_spin()
    # dut.tick_spin()
    # dut.tick_spin()
    # dut.tick_spin()

    dut.tick([ReadReq(0x200060, 2), ReadReq(0x20c068, 2), ReadReq(0x200070, 2), ReadReq(0x200078, 2)])
    dut.tick_spin()
    dut.tick_spin()
    dut.tick([ReadReq(0x200080, 2), ReadReq(0x200088, 2), ReadReq(0x200090, 2), ReadReq(0x220098, 2)])
    dut.tick_spin()
    dut.tick_spin()
    dut.tick_spin()
    dut.tick_spin()
    dut.tick_spin()
    dut.tick_spin()

def round_trip_test(dut):
    print("NOTE: this test assumes WAIT_TIMEOUT=4 and DATA_BUS_WIDTH=4")
    dut.tick_spin(2)
    dut.tick([ReadReq(0x100050, 2, 0), ReadReq(0x100054, 2, 1), ReadReq(0x10005c, 2, 2), ReadReq(0x100058, 2, 5)], BlankResp())
    dut.tick([ReadReq(0x100068, 2, 4), ReadReq(0x100064, 2, 6), ReadReq(0x100060, 2, 3), ReadReq(0x10006c, 2, 7)], BlankResp())
    dut.tick_spin(6)
    dut.tick([BlankReq()] * NUM_LANES, ReadResp(4, 1, 0xcccccccc888888884444444400000000, False)) # out of order
    dut.tick([BlankReq()] * NUM_LANES, ReadResp(4, 0, random.getrandbits(128), False))
    dut.tick_spin(2)
    # multi beat coalesced request
    dut.tick([ReadReq(0x300010, 2, 4), ReadReq(0x300014, 2, 5), ReadReq(0x300018, 2, 6), ReadReq(0x30001c, 2, 7)], BlankResp())
    dut.tick([ReadReq(0x300000, 2, 0), ReadReq(0x300004, 2, 1), ReadReq(0x300008, 2, 2), ReadReq(0x30000c, 2, 3)], BlankResp())
    dut.tick_spin()
    dut.tick([BlankReq()] * NUM_LANES, ReadResp(5, 2, random.getrandbits(128), False))
    dut.tick([BlankReq()] * NUM_LANES, ReadResp(5, 2, random.getrandbits(128), False))
    dut.tick_spin(2)

    # strided
    dut.tick([ReadReq(0x300010, 2, 0), ReadReq(0x300018, 2, 0), ReadReq(0x300020, 2, 0), ReadReq(0x300028, 2, 0)], BlankResp())
    dut.tick([ReadReq(0x300000, 2, 1), ReadReq(0x300008, 2, 1), ReadReq(0x300030, 2, 1), ReadReq(0x300038, 2, 1)], BlankResp())
    dut.tick_spin()
    dut.tick([BlankReq()] * NUM_LANES, ReadResp(6, 3, 0xffffffff11111111ffffffff00000000, False))
    dut.tick([BlankReq()] * NUM_LANES, ReadResp(6, 3, 0xffffffff33333333ffffffff22222222, False))
    dut.tick([BlankReq()] * NUM_LANES, ReadResp(6, 3, 0xffffffff55555555ffffffff44444444, False))
    dut.tick([BlankReq()] * NUM_LANES, ReadResp(6, 3, 0xffffffff77777777ffffffff66666666, False))
    dut.tick_spin()

    # coalesce single beat within lane
    dut.tick([ReadReq(0x400000, 2, 0)] + [BlankReq() for _ in range(NUM_LANES - 1)], BlankResp())
    dut.tick([ReadReq(0x400004, 2, 1)] + [BlankReq() for _ in range(NUM_LANES - 1)], BlankResp())
    dut.tick([ReadReq(0x400008, 2, 2)] + [BlankReq() for _ in range(NUM_LANES - 1)], BlankResp())
    dut.tick([ReadReq(0x40000c, 2, 3)] + [BlankReq() for _ in range(NUM_LANES - 1)], BlankResp())
    dut.tick_spin()
    dut.tick([BlankReq()] * NUM_LANES, ReadResp(4, 4, random.getrandbits(128), False))
    dut.tick([BlankReq()] * NUM_LANES, ReadResp(4, 5, random.getrandbits(128), False))
    dut.tick_spin(4)

if __name__ == "__main__":
    random.seed(222)
    # dut = ReqOnlyDut()
    dut = Dut()
    write_test(dut)
    # round_trip_test(dut)
    # read_test(dut)
