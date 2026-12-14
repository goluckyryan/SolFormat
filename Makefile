#---- SolFormat tools (no ROOT needed)
CXX ?= g++
CXXFLAGS ?= -O2
CXXFLAGS += -std=c++17 -Wall

all: solDump

solDump: solDump.cpp SolReader.h Hit.h
	$(CXX) $(CXXFLAGS) solDump.cpp -o solDump

clean:
	-rm -f solDump

.PHONY: all clean
