CXX := g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -Iinclude

SRCS := src/bigint.cpp src/sha256.cpp src/ec.cpp src/ct.cpp src/gost3410.cpp src/main.cpp
HDRS := include/bigint.hpp include/sha256.hpp include/ec.hpp include/ct.hpp include/gost3410.hpp

.PHONY: all clean run

all: lab3

lab3: $(SRCS) $(HDRS)
	$(CXX) $(CXXFLAGS) -o $@ $(SRCS) -ladvapi32

run: lab3
	./lab3

clean:
	rm -f lab3 lab3.exe
