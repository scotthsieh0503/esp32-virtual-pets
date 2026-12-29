CXX      ?= clang++
CXXFLAGS ?= -std=gnu++17 -O2 -g -Wall -Wextra -MMD -MP
CORE     := $(wildcard lib/petcore/src/*.cpp)
CORE_O   := $(CORE:lib/petcore/src/%.cpp=build/core/%.o)
PIO      ?= uvx --python 3.13 --from platformio pio

.PHONY: run test firmware flash monitor clean
run: build/emulator         ## play on this computer
	./build/emulator
test: build/tests           ## check the game rules
	./build/tests
firmware:                   ## compile for the board
	$(PIO) run
flash:                      ## compile and upload to the board
	$(PIO) run -t upload
monitor:                    ## show the board's log
	$(PIO) device monitor
clean:
	rm -rf build .pio

build/emulator: build/emu.o $(CORE_O)
	$(CXX) $^ -o $@ $$(sdl2-config --libs)
build/tests: build/tests.o $(CORE_O)
	$(CXX) $^ -o $@
build/emu.o: emulator/main.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -Ilib/petcore/src $$(sdl2-config --cflags) -c $< -o $@
build/tests.o: tests/test_main.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -Ilib/petcore/src -c $< -o $@
build/core/%.o: lib/petcore/src/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c $< -o $@
-include $(wildcard build/*.d build/core/*.d)
