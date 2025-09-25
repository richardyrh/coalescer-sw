CXXFLAGS=-g -Wall -std=c++17 -DNO_VPI

all: memtrace

memtrace: SimMemTrace.o main.o
	$(CXX) $(CXXFLAGS) -o $@ $^

%.o: %.cc
	$(CXX) $(CXXFLAGS) -o $@ -c $<

main.o: SimMemTrace.h
SimMemTrace.o: SimMemTrace.h

.PHONY: install clean
install: all
	@[ -d ../../rocket-chip ] || \
		(echo "error: cannot find rocket-chip." \
		"Make sure you are in the right directory under chipyard." >&2 \
		&& exit 1)
	cp -av SimMemTrace.cc SimMemTrace.h ../../rocket-chip/src/main/resources/csrc/

clean:
	rm -f *.o memtrace
