CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror
.PHONY: test clean
sensor-unit-contract: audit.cpp
	$(CXX) $(CXXFLAGS) $< -o $@
test: sensor-unit-contract
	python3 tests/test_cli.py
clean:
	rm -f sensor-unit-contract
