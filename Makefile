CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra
TESTS     = avl_test structures_test network_test

connectgraph: src/main.cpp $(wildcard src/*.h)
	$(CXX) $(CXXFLAGS) src/main.cpp -o connectgraph

connectgraph_web: src/server.cpp third_party/httplib.h $(wildcard src/*.h)
	$(CXX) $(CXXFLAGS) -pthread src/server.cpp -o connectgraph_web

web: connectgraph_web
	./connectgraph_web

run: connectgraph
	./connectgraph

bench: connectgraph
	./connectgraph --bench 5000

%_test: tests/%_test.cpp tests/check.h $(wildcard src/*.h)
	$(CXX) $(CXXFLAGS) $< -o $@

test: $(TESTS)
	@for t in $(TESTS); do ./$$t || exit 1; done

clean:
	rm -f connectgraph connectgraph_web connectgraph_data.txt $(TESTS)

.PHONY: web run bench test clean
