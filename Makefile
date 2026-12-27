# Copyright (C) 2026 Robert Amstadt
# SPDX-License-Identifier: GPL-3.0-only

# Native (host) build of the Stereo A/B, for testing on the development machine.
# The build that ships to the MOD device is ./build-mod.sh - it cross-compiles
# with the LoopPad rootfs toolchain and packages a tarball.
#
#   make            native bundle in ab_switch.lv2/
#   make test       build native and run the offline DSP checks
#   make verify     load the native bundle with lilv and check it
#   make install    copy the bundle to ~/.lv2
#   make images     regenerate the modgui screenshot and thumbnail
#   make clean

CC = gcc
CFLAGS = -Wall -Wextra -std=c99 -fPIC -DPIC -O3 -fvisibility=hidden -I/usr/include
LDFLAGS = -shared -Wl,-z,nodelete -Wl,--no-undefined

BUNDLE = ab_switch.lv2
PLUGIN = ab_switch.so
TTL = manifest.ttl ab_switch.ttl modgui.ttl
TEST_BIN = build-test/test-dsp

all: $(BUNDLE)

$(BUNDLE): $(PLUGIN) $(TTL) $(wildcard modgui/*)
	mkdir -p $(BUNDLE)
	cp $(PLUGIN) $(TTL) $(BUNDLE)
	cp -r modgui $(BUNDLE)/
	touch $(BUNDLE)

$(PLUGIN): ab_switch.c
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $<

test: $(TEST_BIN) $(PLUGIN)
	@./$(TEST_BIN) ./$(PLUGIN)

$(TEST_BIN): tools/test-dsp.c
	@mkdir -p build-test
	$(CC) -Wall -Wextra -O2 -I/usr/include -o $@ $< -ldl -lm

images:
	python3 tools/make-modgui-images.py

# build-mod.sh runs the same check against the cross-built bundle.
verify: $(BUNDLE)
	python3 tools/verify-bundle.py $(BUNDLE)

install: $(BUNDLE)
	mkdir -p $(HOME)/.lv2
	cp -r $(BUNDLE) $(HOME)/.lv2/

clean:
	rm -f $(PLUGIN)
	rm -rf $(BUNDLE) build-test

.PHONY: all test images verify install clean
