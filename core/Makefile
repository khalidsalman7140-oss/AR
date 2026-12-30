CXX ?= g++
CXXFLAGS ?= -std=c++17 -O3 -Wall -Wextra

arab: src/*.cpp src/*.hpp
	$(CXX) $(CXXFLAGS) src/main.cpp -o arab -ldl -pthread

test: arab
	python3 tests/run.py

clean:
	rm -f arab
