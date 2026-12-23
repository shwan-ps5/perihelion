# Desktop build (SDL2 + OpenGL 4.6). Console: bash ps5/build.sh
CXX      ?= g++
CXXFLAGS ?= -O2 -g
FLAGS     = $(CXXFLAGS) -std=c++17 -Wall -Wextra
SRCS = game/main.cpp game/play.cpp game/synth.cpp core/orbit.cpp render/render.cpp render/post.cpp platform/platform_sdl.cpp platform/vr_desktop.cpp platform/vr_eyes.cpp
OBJS = $(SRCS:%.cpp=build/obj/%.o)

build/perihelion: $(OBJS)
	$(CXX) -o $@ $(OBJS) $(shell pkg-config --libs sdl2 gl) -lm -lpthread
build/obj/%.o: %.cpp $(wildcard */*.h) core/levels.inc
	@mkdir -p $(dir $@)
	$(CXX) $(FLAGS) -Iplatform $(shell pkg-config --cflags sdl2) -c $< -o $@
play: build/perihelion
	./build/perihelion $(ARGS)
build/test: tests/test.cpp game/play.cpp core/orbit.cpp core/levels.inc core/orbit.h game/play.h game/intro.h
	@mkdir -p build
	$(CXX) $(FLAGS) -o $@ tests/test.cpp game/play.cpp core/orbit.cpp
test: build/test
	./build/test
# new levels: make forge && ./build/forge 8 [seed] > core/levels.inc && make test
forge: tools/forge.cpp core/orbit.cpp core/orbit.h
	$(CXX) -O3 -march=native -std=c++17 -o build/forge tools/forge.cpp core/orbit.cpp -lpthread
