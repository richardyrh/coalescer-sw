all: vectoradd tracegen

CXXFLAGS += -std=c++17 -Wall -Wextra -g -O2

vectoradd: vectoradd.cu
	nvcc -O3 -arch=sm_70 vectoradd.cu -o vectoradd

tracegen: tracegen.o
	$(CXX) $(CXXFLAGS) -o $@ $^

%.o: %.cc
	$(CXX) $(CXXFLAGS) -o $@ -c $<

clean:
	rm -f vectoradd tracegen
