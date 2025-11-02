CXX := clang++
SRC := jsonize.cpp
OUT := cpp-jsonize
INCLUDES := -I/usr/lib/llvm-14/include -I./lib/argparse/include
LIBS := -L/usr/lib/llvm-14/lib -lclang

OUT_DEBUG := $(OUT)-debug
OUT_RELEASE := $(OUT)-release

CXXFLAGS_RELEASE := -std=c++17 -O
CXXFLAGS_DEBUG := -std=c++17 -g -O0 -fstandalone-debug

all: $(OUT_RELEASE)

$(OUT_RELEASE): $(SRC)
	$(CXX) $(CXXFLAGS_RELEASE) $(SRC) -o $(OUT_RELEASE) $(INCLUDES) $(LIBS)

# Debug build target
$(OUT_DEBUG): $(SRC)
	$(CXX) $(CXXFLAGS_DEBUG) $(SRC) -o $(OUT_DEBUG) $(INCLUDES) $(LIBS)

# Convenience wrapper: 'make debug' or 'make release'
debug: $(OUT_DEBUG)
release: $(OUT_RELEASE)

clean:
	rm -f $(OUT_DEBUG) $(OUT_RELEASE)
