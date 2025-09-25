# HARDWARE PARAMETERS
COAL_POLICY = 0   # policy to pick between burst sizes
DEPTH = 1         # request window per lane
WAIT_TIMEOUT = 8  # max cycles to wait before forced fifo dequeue, per lane
ENABLE_TIMER = False
NUM_LANES = 4    # lanes to coalesce
ADDR_WIDTH = 48   # assume <= 32
MAX_SIZE = 4      # maximum coalescable chunk size
DATA_BUS_SIZE = 4 # 2^3=8 bytes, 64 bit bus
WATERMARK = 0     # minimum buffer occupancy to start coalescing, 0 to disable
WORD_SIZE = 4     # 32-bit system
WORD_WIDTH = 2    # log(WORD_SIZE)
NUM_OLD_IDS = 8   # num of outstanding requests per lane, from processor
NUM_NEW_IDS = 8   # num of outstanding coalesced requests

# IMPLICATIONS
# max latency = WAIT_TIMEOUT * DEPTH
# min latency = DEPTH
# reqs in window = DEPTH * NUM_LANES
# comparators bits ~= ADDR_WIDTH * NUM_LANES * DEPTH
# max beats = 2 ** MAX_SIZE / 2 ** DATA_BUS_SIZE = 4 beats

# POLICY PARAMETERS
COAL_SIZES = [4] # 16 bytes, 32 bytes, need asc order
# COAL_SIZES = [3] # 16 bytes, 32 bytes, 64 bytes. need asc order
THRESHOLDS = [2, 4, 6] # if coalesced, respective beats: 1, 2, 4

# utility functions
def bit_field(x, msb, lsb):
    return (x >> lsb) % (2 ** (msb - lsb + 1))

mem_req_id = 0
def get_new_id():
    global mem_req_id
    old_id = mem_req_id
    mem_req_id = (mem_req_id + 1) % NUM_NEW_IDS
    return old_id

GREEN = "\033[92m"
ENDC = "\033[0m"
CYAN = "\033[96m"
