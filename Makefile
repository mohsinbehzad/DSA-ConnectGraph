CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra
TESTS     = avl_test structures_test network_test

connectgraph: src/main.cpp $(wildcard src/*.h)
	$(CXX) $(CXXFLAGS) src/main.cpp -o connectgraph

run: connectgraph
	./connectgraph

bench: connectgraph
	./connectgraph --bench 5000

%_test: tests/%_test.cpp tests/check.h $(wildcard src/*.h)
	$(CXX) $(CXXFLAGS) $< -o $@

test: $(TESTS)
	@for t in $(TESTS); do ./$$t || exit 1; done

clean:
	rm -f connectgraph connectgraph_data.txt $(TESTS)

.PHONY: run bench test clean
