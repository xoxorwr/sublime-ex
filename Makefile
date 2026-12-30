CFLAGS ?= -O2 -g
# core: data and text. ui, search, widget, term: the interface. host: Sublime's binary. os: the system.
DIRS := core ui search widget term host os
OS := src/os/posix.c src/os/linux.c
PORTABLE := src/main.c $(wildcard $(foreach d,core ui search widget term,src/$(d)/*.c))
SRC := $(PORTABLE) $(wildcard src/host/*.c) $(OS)
OBJ := $(SRC:src/%.c=build/%.o)
GHOSTTY := build/ghostty/lib/libghostty-vt.a
FLAGS := $(DIRS:%=-Isrc/%) -Ibuild/ghostty/include -DGHOSTTY_STATIC -Wall -Wextra -Wno-sign-compare
PARTS := $(filter-out build/main.o,$(OBJ))

all: build/stmod.so build/testwin
build/stmod.so: $(OBJ) $(GHOSTTY)
	$(CC) -shared -Wl,--gc-sections -Wl,--exclude-libs,ALL -Wl,-z,defs -o $@ $^ -lm
$(GHOSTTY): tools/ghostty.sh
	tools/ghostty.sh
build/%.o: src/%.c Makefile | $(GHOSTTY)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(FLAGS) -fPIC -fvisibility=hidden -MMD -MP -c -o $@ $<
build/testwin: test/window.c
	@mkdir -p $(@D)
	$(CC) -O2 -Wall -Wextra -o $@ $< -lX11
build/search_test: test/search_test.c $(PARTS) $(GHOSTTY)
	$(CC) $(CFLAGS) $(FLAGS) -fsanitize=address,undefined -o $@ $^ -lm
check: all build/search_test
	ASAN_OPTIONS=detect_leaks=0 build/search_test
	python3 test/split_test.py

# Compiles what should build anywhere for Windows and macOS (needs mingw-w64 and zig).
STRICT := $(FLAGS) -Werror=implicit-function-declaration -Werror=int-conversion -c
port-check: $(GHOSTTY)
	@mkdir -p build/port
	@printf '%s\n' $(PORTABLE) | xargs -P8 -I{} sh -c 'x86_64-w64-mingw32-gcc $(STRICT) -o build/port/win-$$(basename {}).o {}' && echo "windows: portable sources ok"
	@for t in aarch64 x86_64; do printf '%s\n' $(PORTABLE) src/os/posix.c | xargs -P8 -I{} sh -c "zig cc -target $$t-macos $(STRICT) -o build/port/$$t-\$$(basename {}).o {}" || exit 1; done; echo "macos: portable sources and posix.c ok"
.PHONY: all check port-check
-include $(OBJ:.o=.d)
