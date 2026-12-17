CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra

connectgraph: src/main.cpp src/*.h
	$(CXX) $(CXXFLAGS) src/main.cpp -o connectgraph

run: connectgraph
	./connectgraph

bench: connectgraph
	./connectgraph --bench 5000

test: tests/avl_test.cpp src/AVL.h
	$(CXX) $(CXXFLAGS) tests/avl_test.cpp -o avl_test && ./avl_test

clean:
	rm -f connectgraph connectgraph_data.txt avl_test
