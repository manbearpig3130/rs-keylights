# make            build build/$(NAME).so (Linux) or build/$(NAME).dylib (the Mac)
# make test       its test, with a stand-in for the game
# make install    copy it into RS Re-ARMed's mods folder, in place of riffloop, its name before it moved here
# make movie      the MIXER's movie, made from the player's own game (movies/build.py: it needs FFDec and Java)
#
# The mod's name (its file's, and its log lines') is here alone: another one, and the earlier in WAS, is all it takes
NAME := rs-keylights-link
WAS := riffloop

DEFINES = -DMOD_NAME='"$(NAME)"' -DMOD_WAS='"$(WAS)"'
SOURCES = link.c rearmed_loader.h Makefile

ifeq ($(shell uname -s),Linux)
# (the mods folder as the edition's program works it out, linux/src/main.c: XDG_DATA_HOME only if it's absolute)
HOME_RS := $(or $(RS_NATIVE_HOME),$(if $(filter /%,$(XDG_DATA_HOME)),$(XDG_DATA_HOME)/rs-rearmed,$(HOME)/.local/share/rs-rearmed))
MODS ?= $(HOME_RS)/mods
MOD = build/$(NAME).so
INTO = $(MODS)
# (-Wno-format-truncation: GCC's guesses at snprintf cut short, where it's cut on purpose)
CFLAGS = -std=gnu11 -O2 -Wall -Wextra -Wno-format-truncation
TEST_AT = RS_RIFFLOOP_SOCKET=$(CURDIR)/build/test/riffloop.sock

$(MOD): $(SOURCES) linux/mach_compat.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(DEFINES) -fPIC -shared -pthread -fvisibility=hidden -o $@ link.c -lm

# (-rdynamic: the host's rc_slide and hook functions found by the mod, as the game's are)
HOST = $(CC) $(CFLAGS) -rdynamic
HOST_LIBS = -ldl
else
MODS ?= $(HOME)/Library/Application Support/RS Re-ARMed/mods
MOD = build/$(NAME).dylib
# (with rearmed-sidekicks' loader there, its live/ folder: loaded again as it changes, the game running)
INTO = $(if $(wildcard $(subst $() ,\ ,$(MODS))/loader.dylib),$(MODS)/live,$(MODS))
RIFFLOOP_TEST_PORT ?= 39939
TEST_AT = RS_RIFFLOOP_PORT=$(RIFFLOOP_TEST_PORT)

$(MOD): $(SOURCES)
	@mkdir -p build
	clang -arch arm64 -O2 -Wall -Wextra $(DEFINES) -dynamiclib -o $@ link.c
	codesign -f -s - $@

HOST = clang -O2 -Wall
HOST_LIBS =
endif

.DEFAULT_GOAL := all
all: $(MOD)

build/host: tests/host.c
	@mkdir -p build
	$(HOST) -o $@ $< $(HOST_LIBS)

build/host_by_address: tests/host.c
	@mkdir -p build
	$(HOST) -DBY_ADDRESS -o $@ $< $(HOST_LIBS)

test: $(MOD) build/host build/host_by_address
	rm -rf build/test
	@mkdir -p build/test/live
	$(TEST_AT) build/host $(MOD)
	$(TEST_AT) build/host_by_address $(MOD)
	sh tests/install.sh $(MOD) $(WAS)

# (copied, then moved there: a library the game has loaded is never written over. Its earlier name's file goes
# first, so the two are never there together)
install: $(MOD)
	mkdir -p "$(INTO)"
	cp $(MOD) "$(INTO)/.$(notdir $(MOD)).new"
	rm -f "$(MODS)/$(WAS)$(suffix $(MOD))" "$(MODS)/live/$(WAS)$(suffix $(MOD))"
	mv "$(INTO)/.$(notdir $(MOD)).new" "$(INTO)/$(notdir $(MOD))"

uninstall:
	rm -f "$(MODS)/$(notdir $(MOD))" "$(MODS)/live/$(notdir $(MOD))"

movie:
	python3 movies/build.py

clean:
	rm -rf build

.PHONY: all test install uninstall movie clean
