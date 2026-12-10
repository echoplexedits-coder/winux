# WINUX 11 — top-level Makefile (Phase 4)
#
# Targets:
#   make kernel        cross-compile the kernel to dist/winux
#   make user          build userland programs to dist/user/
#   make iso           build dist/winux11.iso (kernel + user programs) + checksums
#   make testdisk      build dist/testdisk.img (FAT32 persistence test disk)
#   make run-bios / run-uefi / test-bios / test-uefi / test / clean

CROSS      ?= x86_64-elf-
CC         := $(CROSS)gcc
AS         := $(CROSS)as
NASM       ?= nasm
LD         := $(CROSS)ld

QEMU       ?= qemu-system-x86_64
QEMU_MEM   ?= -m 512M

OVMF_CODE  ?= /usr/share/ovmf/OVMF_CODE.fd

KERNEL_SRCS := kernel/kmain.c kernel/pmm.c kernel/vmm.c kernel/kmalloc.c \
               kernel/console.c kernel/serial.c kernel/kprintf.c \
               kernel/panic.c kernel/gdt.c kernel/idt.c kernel/irq.c \
               kernel/timer.c kernel/font.c kernel/vfs.c kernel/ramfs.c \
               kernel/string.c kernel/pci.c kernel/ata.c kernel/fat32.c \
               kernel/task.c kernel/syscall.c kernel/elf.c
KERNEL_ASMS := kernel/arch/x86_64/entry.s kernel/arch/x86_64/tables.s \
               kernel/arch/x86_64/exceptions.s kernel/arch/x86_64/irq_stubs.s \
               kernel/arch/x86_64/switch.s kernel/arch/x86_64/syscall_entry.s \
               kernel/arch/x86_64/enter_user.s

OBJ := $(KERNEL_SRCS:.c=.o) $(KERNEL_ASMS:.s=.o)

KCFLAGS := -ffreestanding -fno-stack-protector -fno-pic -fno-pie \
           -mno-red-zone -mcmodel=kernel -mno-sse -mno-mmx -mno-80387 \
           -Wall -Wextra -O2 -g -Ikernel -I.
KLDFLAGS := -nostdlib -static -z max-page-size=0x1000 -T kernel/linker.ld

all: iso

user:
	$(MAKE) -C userland CROSS=$(CROSS)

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

iso: kernel user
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
	rm -rf build/iso_root dist/user
	$(MAKE) -C userland clean

.PHONY: all user kernel iso testdisk run-bios run-uefi test-bios test-uefi test clean
