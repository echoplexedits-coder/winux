# WINUX 11 — top-level Makefile (Phase 3)
#
# Targets:
#   make kernel        cross-compile the kernel to dist/winux
#   make iso           build dist/winux11.iso + debug ISO + checksums
#   make testdisk      build dist/testdisk.img (FAT32 persistence test disk)
#   make run-bios      boot the ISO in QEMU (SeaBIOS)
#   make run-uefi      boot the ISO in QEMU (OVMF)
#   make test-bios     headless boot test, BIOS (with test disk attached)
#   make test-uefi     headless boot test, UEFI (with test disk attached)
#   make test          both boot tests
#   make clean
#
# Configure CROSS= if your cross-compiler isn't on PATH as x86_64-elf-gcc.

CROSS      ?= x86_64-elf-
CC         := $(CROSS)gcc
AS         := $(CROSS)as
NASM       ?= nasm
LD         := $(CROSS)ld

QEMU       ?= qemu-system-x86_64
QEMU_MEM   ?= -m 512M

# OVMF firmware location varies by distro; override if needed.
OVMF_CODE  ?= /usr/share/ovmf/OVMF_CODE.fd

KERNEL_SRCS := kernel/kmain.c kernel/pmm.c kernel/vmm.c kernel/kmalloc.c \
               kernel/console.c kernel/serial.c kernel/kprintf.c \
               kernel/panic.c kernel/gdt.c kernel/idt.c kernel/irq.c \
               kernel/timer.c kernel/font.c kernel/vfs.c kernel/ramfs.c \
               kernel/string.c kernel/pci.c kernel/ata.c kernel/fat32.c
KERNEL_ASMS := kernel/arch/x86_64/entry.s kernel/arch/x86_64/tables.s \
               kernel/arch/x86_64/exceptions.s kernel/arch/x86_64/irq_stubs.s

OBJ := $(KERNEL_SRCS:.c=.o) $(KERNEL_ASMS:.s=.o)

KCFLAGS := -ffreestanding -fno-stack-protector -fno-pic -fno-pie \
           -mno-red-zone -mcmodel=kernel -mno-sse -mno-mmx -mno-80387 \
           -Wall -Wextra -O2 -g -Ikernel -I.
KLDFLAGS := -nostdlib -static -z max-page-size=0x1000 -T kernel/linker.ld

all: iso

kernel: dist/winux

dist/winux: $(OBJ)
	$(CC) $(KLDFLAGS) -o $@ $(OBJ)
	echo "kernel built: $@"

kernel/%.o: kernel/%.c
	$(CC) $(KCFLAGS) -c $< -o $@

kernel/%.o: kernel/%.s
	$(AS) $< -o $@

testdisk:
	./build/make-testdisk.sh

iso: kernel
	./build/make-iso.sh

run-bios: iso testdisk
	$(QEMU) $(QEMU_MEM) -cdrom dist/winux11.iso \
		-drive file=dist/testdisk.img,format=raw,if=ide -serial stdio

run-uefi: iso testdisk
	$(QEMU) $(QEMU_MEM) -cdrom dist/winux11.iso \
		-drive file=dist/testdisk.img,format=raw,if=ide \
		-bios $(OVMF_CODE) -serial stdio

test-bios: iso testdisk
	./tests/qemu-boot-test.sh bios

test-uefi: iso testdisk
	./tests/qemu-boot-test.sh uefi

test: test-bios test-uefi

clean:
	rm -f $(OBJ) dist/winux
	rm -rf build/iso_root

.PHONY: all kernel iso testdisk run-bios run-uefi test-bios test-uefi test clean
