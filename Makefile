CXX ?= c++
CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -Wpedantic
TARGET := build/firepot
TEST_TARGET := build/test_firepot

LIB_SRCS := src/lexer.cpp src/parser.cpp src/value.cpp src/bytecode.cpp src/compiler.cpp src/vm.cpp src/explain.cpp src/repl.cpp
MAIN_SRC := src/main.cpp
TEST_SRC := tests/test_firepot.cpp

.PHONY: all test install clean

all: $(TARGET)

$(TARGET): $(LIB_SRCS) $(MAIN_SRC)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -Isrc $^ -o $@

$(TEST_TARGET): $(LIB_SRCS) $(TEST_SRC)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -Isrc $^ -o $@

test: $(TEST_TARGET) $(TARGET)
	./$(TEST_TARGET)

install: $(TARGET)
	@mkdir -p $(HOME)/.local/bin
	cp $(TARGET) $(HOME)/.local/bin/firepot
	chmod +x $(HOME)/.local/bin/firepot
	@echo "Installed firepot to $(HOME)/.local/bin/firepot"

clean:
	rm -rf build
