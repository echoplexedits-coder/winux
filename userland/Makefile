# WINUX 11 — userland build (Phase 4)
# Freestanding static ELF64 user programs. -mno-sse/-mno-sse2 because the
# kernel does not context-switch FPU state yet (documented limitation).
CC      ?= $(CROSS)gcc
CROSS   ?= x86_64-elf-
UCFLAGS := -ffreestanding -fno-stack-protector -fno-pic -fno-pie \
           -nostdlib -mno-sse -mno-sse2 -mno-red-zone -O2 -Wall \
           -Iuserland/include

PROGRAMS := $(patsubst userland/%/main.c,%,$(wildcard userland/*/main.c))
BINS := $(addprefix dist/user/,$(PROGRAMS))

all: $(BINS)

dist/user/%: userland/%/main.c userland/include/winux/user.h
	@mkdir -p dist/user
	$(CC) $(UCFLAGS) -Wl,-e,_start -static -o $@ $<

clean:
	rm -rf dist/user

.PHONY: all clean
