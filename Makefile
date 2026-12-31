CFLAGS ?= -O2 -g
# For installing; see Packaging in the README.
PREFIX ?= /usr/local
LIBDIR ?= $(PREFIX)/lib
SUBLIME_DIR ?= /opt/sublime_text
# Set this to use a libghostty-vt you built yourself: lib/libghostty-vt.a, include/ and LICENSE.
GHOSTTY_DIR ?= build/ghostty
# core: data and text. ui, search, widget, term, run, problems, code: the interface. host: Sublime's binary. os: the system.
DIRS := core ui search settings widget term run problems code host os
OS := src/os/posix.c src/os/linux.c
PORTABLE := src/main.c $(wildcard $(foreach d,core ui search settings widget term run problems code,src/$(d)/*.c))
SRC := $(PORTABLE) $(wildcard src/host/*.c) $(OS)
OBJ := $(SRC:src/%.c=build/%.o)
GHOSTTY := $(GHOSTTY_DIR)/lib/libghostty-vt.a
FLAGS := $(DIRS:%=-Isrc/%) -I$(GHOSTTY_DIR)/include -DGHOSTTY_STATIC -Wall -Wextra -Wno-sign-compare

all: build/stmod.so build/stmod.sublime-package
build/stmod.so: $(OBJ) $(GHOSTTY)
	$(CC) $(LDFLAGS) -shared -Wl,--gc-sections -Wl,--exclude-libs,ALL -Wl,-z,defs -o $@ $^ -lm
ifeq ($(GHOSTTY_DIR),build/ghostty)
$(GHOSTTY): tools/ghostty.sh
	tools/ghostty.sh
endif
build/stmod.sublime-package: tools/package.py $(wildcard plugin/* plugin/lib/*.py plugin/icons/*) plugin/.python-version
	@mkdir -p $(@D)
	python3 tools/package.py plugin $@
build/%.o: src/%.c Makefile | $(GHOSTTY)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(FLAGS) -fPIC -fvisibility=hidden -MMD -MP -c -o $@ $<
build/testwin: test/window.c
	@mkdir -p $(@D)
	$(CC) -O2 -Wall -Wextra -o $@ $< -lX11
# All of it with the sanitizer, so that it also watches the arenas.
build/search_test: test/search_test.c $(filter-out src/main.c,$(SRC)) $(wildcard src/*/*.h) $(GHOSTTY)
	$(CC) $(CFLAGS) $(FLAGS) -Wno-maybe-uninitialized -Wno-format-truncation -fsanitize=address,undefined -o $@ $(filter %.c %.a,$^) -lm
install: all
	install -Dm755 build/stmod.so $(DESTDIR)$(LIBDIR)/sublime-ex/stmod.so
	install -d $(DESTDIR)$(PREFIX)/bin
	sed 's|@LIBDIR@|$(LIBDIR)|; s|@SUBLIME_DIR@|$(SUBLIME_DIR)|' tools/sublime-ex.in > $(DESTDIR)$(PREFIX)/bin/sublime-ex
	chmod 755 $(DESTDIR)$(PREFIX)/bin/sublime-ex
	install -Dm644 build/stmod.sublime-package $(DESTDIR)$(SUBLIME_DIR)/Packages/stmod.sublime-package
	install -Dm644 tools/sublime-ex.desktop $(DESTDIR)$(PREFIX)/share/applications/sublime-ex.desktop
	install -Dm644 $(GHOSTTY_DIR)/LICENSE $(DESTDIR)$(PREFIX)/share/licenses/sublime-ex/LICENSE.ghostty
uninstall:
	rm -rf $(DESTDIR)$(LIBDIR)/sublime-ex $(DESTDIR)$(PREFIX)/share/licenses/sublime-ex
	rm -f $(DESTDIR)$(PREFIX)/bin/sublime-ex $(DESTDIR)$(SUBLIME_DIR)/Packages/stmod.sublime-package $(DESTDIR)$(PREFIX)/share/applications/sublime-ex.desktop
check: all build/search_test
	build/search_test
	python3 test/split_test.py

# Compiles what should build anywhere for Windows and macOS (needs mingw-w64 and zig).
STRICT := $(FLAGS) -Werror=implicit-function-declaration -Werror=int-conversion -c
port-check: $(GHOSTTY)
	@mkdir -p build/port
	@printf '%s\n' $(PORTABLE) | xargs -P8 -I{} sh -c 'x86_64-w64-mingw32-gcc $(STRICT) -o build/port/win-$$(basename {}).o {}' && echo "windows: portable sources ok"
	@for t in aarch64 x86_64; do printf '%s\n' $(PORTABLE) src/os/posix.c | xargs -P8 -I{} sh -c "zig cc -target $$t-macos $(STRICT) -o build/port/$$t-\$$(basename {}).o {}" || exit 1; done; echo "macos: portable sources and posix.c ok"
.PHONY: all install uninstall check port-check
-include $(OBJ:.o=.d)
