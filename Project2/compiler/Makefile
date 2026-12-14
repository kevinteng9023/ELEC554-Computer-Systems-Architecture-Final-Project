CXX ?= g++
CXXFLAGS ?= -O2 -Wall -Wextra -Wpedantic
CPPFLAGS += -Iinclude
COMMON = build/compiler.o build/model.o build/data.o build/reference.o
.PHONY: all demo test sweep verify check view

all: build/gimc

build results:
	mkdir -p $@

build/%.o: src/%.cpp include/gim.hpp Makefile | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -std=c++17 -c $< -o $@

build/tests.o: tests/test_gim.cpp include/gim.hpp Makefile | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -std=c++17 -c $< -o $@

build/gimc: $(COMMON) build/main.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

build/tests: $(COMMON) build/tests.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

demo: build/gimc | results
	@./build/gimc compare examples/demo.txt < examples/demo.gim > results/demo.txt
	@cat results/demo.txt

test: build/gimc build/tests | results
	@./build/tests > results/tests.txt
	@sh tests/cli.sh >> results/tests.txt
	@cat results/tests.txt

sweep: build/gimc | results
	@./build/gimc sweep examples/batch8.txt results

verify: test demo sweep
	@echo "PASS: GIM compiler verification complete"

# Compare all required outputs by name, even when WSL adds :Zone.Identifier files.
BASELINE_FILES := demo.txt tests.txt outputs.csv traffic.csv
BASELINE_FILES += $(foreach k,1 2 4 8,k$(k)_retention.asm k$(k)_reload.asm)

check: verify
	@for file in $(BASELINE_FILES); do \
		cmp "expected/$$file" "results/$$file" || exit 1; \
	done
	@echo "PASS: regenerated files match the supplied baseline"

view: sweep
	@python3 tools/view.py
