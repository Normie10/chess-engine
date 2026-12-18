.RECIPEPREFIX = >

CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O3 -Wall -Wextra -pthread

# Version of the chess library we use (fixed, so the build never changes by surprise)
LIB_COMMIT = e6ef6b7a54a38534864f4cdafe8354162cd3e23e
LIB_SHA256 = de387ae9e154a46d05416fbb147a05028ac33473d35514dca38a121e25bec6aa
LIB_URL    = https://raw.githubusercontent.com/Disservin/chess-library/$(LIB_COMMIT)/include/chess.hpp

engine: src/main.cpp src/search.hpp src/evaluate.hpp src/chess.hpp
> $(CXX) $(CXXFLAGS) src/main.cpp -o engine

# Downloads the chess library and checks that the file is exactly the expected one
src/chess.hpp:
> curl -fsSL -o src/chess.hpp "$(LIB_URL)"
> echo "$(LIB_SHA256)  src/chess.hpp" | sha256sum -c -

clean:
> rm -f engine
