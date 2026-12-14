# Desktop build (Linux).
CXX      ?= g++
CXXFLAGS ?= -O2 -std=c++17 -Wall -Wextra
RL_CFLAGS := $(shell pkg-config --cflags raylib)
RL_LIBS   := $(shell pkg-config --libs raylib) -lm

SRC := $(wildcard src/*.cpp)
OBJ := $(SRC:src/%.cpp=build/%.o)

street_rats: $(OBJ)
	$(CXX) $(OBJ) -o $@ $(RL_LIBS)

build/%.o: src/%.cpp $(wildcard src/*.hpp) | build
	$(CXX) $(CXXFLAGS) $(RL_CFLAGS) -c $< -o $@

build:
	mkdir -p build

run: street_rats
	./street_rats

# a bot races (and gets chased) for 5 simulated minutes, saving screenshots to shots/
test: street_rats
	./street_rats --autotest 300 --shots shots

clean:
	rm -rf build street_rats shots

.PHONY: run test clean
