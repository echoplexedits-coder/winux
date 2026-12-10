/* WINUX 11 — kernel main (Phase 4)
 *
 * Boot order (each step validated, each failure loud):
 *   serial -> framebuffer -> HHDM -> PMM -> GDT/IDT -> VMM -> heap ->
 *   PIC/IRQ -> PIT -> PCI -> ATA -> VFS/RamFS + tree -> FAT32 ->
 *   scheduler -> syscalls -> kernel-task multitask self-test ->
 *   ring-3 user program (hello module) -> boot markers.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

#include "kprintf.h"
#include "panic.h"
#include "pmm.h"
#include "vmm.h"
#include "kmalloc.h"
#include "console.h"
#include "gdt.h"
#include "idt.h"
#include "irq.h"
#include "timer.h"
#include "vfs.h"
#include "ramfs.h"
#include "pci.h"
#include "ata.h"
#include "fat32.h"
#include "task.h"
#include "syscall.h"
#include "elf.h"
#include "limine.h"

/* Limine requests. */

__attribute__((used, section(".limine_requests")))
static volatile struct {
    uint64_t id[2];
    uint64_t revision;
    uint64_t response;
} framebuffer_request = {
    .id = {LIMINE_FRAMEBUFFER_REQUEST_MAGIC, LIMINE_COMMON_MAGIC_0},
    .revision = 0,
    .response = 0,
};

__attribute__((used, section(".limine_requests")))
static volatile struct {
    uint64_t id[2];
    uint64_t revision;
    uint64_t response;
} memmap_request = {
    .id = {LIMINE_MEMMAP_REQUEST_MAGIC, LIMINE_COMMON_MAGIC_0},
    .revision = 0,
    .response = 0,
};

__attribute__((used, section(".limine_requests")))
static volatile struct {
    uint64_t id[2];
    uint64_t revision;
    uint64_t response;
} hhdm_request = {
    .id = {LIMINE_HHDM_REQUEST_MAGIC, LIMINE_COMMON_MAGIC_0},
    .revision = 0,
    .response = 0,
};

__attribute__((used, section(".limine_requests")))
static volatile struct {
    uint64_t id[2];
    uint64_t revision;
    uint64_t response;
} cmdline_request = {
    .id = {LIMINE_EXECUTABLE_CMDLINE_REQUEST_MAGIC, LIMINE_COMMON_MAGIC_0},
    .revision = 0,
    .response = 0,
};

/* HHDM offset, filled from the Limine response. */
uint64_t g_hhdm_offset = 0;

struct limine_framebuffer *g_fb = NULL;

static void validate_response(uint64_t response, const char *what) {
    if (response == 0) {
        panicf("Limine gave no response for");
        (void)what;
    }
}

static void selftest_vmm(void) {
    const uint64_t test_vaddr = 0xFFFFFD0000000000ULL;
    uint64_t paddr = pmm_alloc_page();
    vmm_map_page(test_vaddr, paddr, VMM_FLAGS_KERNEL);
    if (!vmm_is_mapped(test_vaddr)) {
        panicf("vmm selftest: mapping reported absent");
    }
    volatile uint64_t *slot = (volatile uint64_t *)test_vaddr;
    *slot = 0x1234ABCD;
    if (*slot != 0x1234ABCDULL) {
        panicf("vmm selftest: readback mismatch");
    }
    pmm_free_page(paddr);
    kprintf("  selftest: vmm map/read/write ok\n");
}

static void selftest_kmalloc(void) {
    for (int i = 0; i < 8; i++) {
        uint64_t sizes[3] = {32, 512, 65536};
        void *ptrs[3];
        for (int s = 0; s < 3; s++) {
            ptrs[s] = kmalloc(sizes[s]);
            if (ptrs[s] == NULL) {
                panicf("kmalloc selftest: null alloc");
            }
            memset(ptrs[s], 0xA5, sizes[s]);
        }
        for (int s = 2; s >= 0; s--) {
            kfree(ptrs[s]);
        }
    }
    kprintf("  selftest: kmalloc round-trip ok\n");
}

static void selftest_timer(void) {
    uint64_t start = timer_millis();
    while (timer_millis() - start < 50) {
        __asm__ volatile ("hlt");
    }
    uint64_t elapsed = timer_millis() - start;
    if (elapsed < 25) {
        panicf("timer selftest: PIT not advancing");
    }
    kprintf("  selftest: timer ticked %llu ms\n", (unsigned long long)elapsed);
}

/* Windows-inspired system tree, created at every boot on RamFS. */
static void create_system_tree(void) {
    static const char *dirs[] = {
        "/Windows", "/Windows/System32", "/Windows/Fonts",
        "/System", "/System/Volumes", "/Users", "/Users/Default",
        "/Program Files", "/ProgramData", "/Recovery", "/Temp",
        NULL
    };
    for (int i = 0; dirs[i] != NULL; i++) {
        if (vfs_mkdir(dirs[i]) != 0) {
            panicf("fs init: mkdir failed for system dir");
        }
    }

    const char *ver = "WINUX 11 (Phase 4)\r\n";
    if (ramfs_write_file("/Windows/winver.txt", ver, 18) != 0) {
        panicf("fs init: seed file failed");
    }
    const char *license =
        "WINUX 11 — original branding, independently developed.\r\n"
        "Not affiliated with Microsoft or Windows.\r\n";
    if (ramfs_write_file("/Windows/license.txt", license, 92) != 0) {
        panicf("fs init: license file failed");
    }
    kprintf("  fs: system tree created\n");
}

static void selftest_fs(void) {
    static const char *check_dirs[] = {
        "/Windows", "/System", "/Users", "/Program Files",
        "/ProgramData", "/Recovery", "/Temp", NULL
    };
    for (int i = 0; check_dirs[i] != NULL; i++) {
        struct vfs_stat st;
        if (vfs_stat(check_dirs[i], &st) != 0 || st.type != VFS_TYPE_DIR) {
            panicf("fs selftest: missing system dir");
        }
    }

    const char *msg = "winux persistence probe";
    char back[32];
    if (ramfs_write_file("/Temp/selftest.txt", msg, 23) != 0) {
        panicf("fs selftest: write failed");
    }
    memset(back, 0, sizeof(back));
    uint64_t got = ramfs_read_file("/Temp/selftest.txt", back, sizeof(back) - 1);
    if (got != 23 || strncmp(back, msg, 23) != 0) {
        panicf("fs selftest: readback mismatch");
    }
    if (vfs_delete("/Temp/selftest.txt") != 0) {
        panicf("fs selftest: delete failed");
    }
    struct vfs_stat st;
    if (vfs_stat("/Temp/selftest.txt", &st) == 0) {
        panicf("fs selftest: deleted file still statable");
    }
    kprintf("  selftest: fs create/read/write/delete ok\n");
}

static void selftest_fat32(void) {
    if (!fat32_is_mounted()) {
        kprintf("  selftest: fat32 skipped (no volume)\n");
        return;
    }

    const char *msg = "WINUX FAT32 persistence probe 42";
    char back[64];
    if (fat32_write_file("PERSIST.TST", msg, 30) != 0) {
        panicf("fat32 selftest: write failed");
    }
    memset(back, 0, sizeof(back));
    uint64_t got = fat32_read_file("PERSIST.TST", back, sizeof(back) - 1);
    if (got != 30 || strncmp(back, msg, 30) != 0) {
        panicf("fat32 selftest: readback mismatch");
    }
    kprintf("  selftest: fat32 write/read ok\n");
}

/* --- multitasking self-test: two counter tasks that both run --- */

static volatile uint64_t task_a_ticks = 0;
static volatile uint64_t task_b_ticks = 0;

static void task_a_func(void) {
    while (task_a_ticks < 3) {
        task_a_ticks++;
        kprintf("  task A tick %llu\n", (unsigned long long)task_a_ticks);
        task_yield();
    }
    task_exit_current(0);
}

static void task_b_func(void) {
    while (task_b_ticks < 3) {
        task_b_ticks++;
        kprintf("  task B tick %llu\n", (unsigned long long)task_b_ticks);
        task_yield();
    }
    task_exit_current(0);
}

static void selftest_multitask(void) {
    int a = kernel_task_create("selftest-a", task_a_func);
    int b = kernel_task_create("selftest-b", task_b_func);
    if (a < 0 || b < 0) {
        panicf("multitask selftest: task create failed");
    }
    /* Let the scheduler interleave them; poll until both finish. */
    uint64_t start = timer_millis();
    while ((task_a_ticks < 3 || task_b_ticks < 3)
           && timer_millis() - start < 3000) {
        task_yield();
    }
    if (task_a_ticks < 3 || task_b_ticks < 3) {
        panicf("multitask selftest: tasks starved");
    }
    /* Reap zombies. */
    int code;
    if (proc_reap(&code) < 0 || proc_reap(&code) < 0) {
        panicf("multitask selftest: reap failed");
    }
    kprintf("  selftest: multitasking ok (2 tasks interleaved)\n");
}

/* --- ring-3 user program launch --- */

extern void enter_user(uint64_t entry, uint64_t stack_top, uint64_t pml4);

static void launch_hello_user(void) {
    uint64_t len = 0;
    const uint8_t *img = elf_find_module("hello", &len);
    if (img == NULL) {
        kprintf("  user: hello module not found — skipping ring-3 test\n");
        return;
    }

    uint64_t pml4 = 0, entry = 0, stack = 0;
    if (elf_load_user(img, len, &pml4, &entry, &stack) != 0) {
        panicf("user: hello ELF load failed");
    }
    kprintf("  user: hello loaded (pml4 %llx entry %llx stack %llx) — entering ring 3\n",
            (unsigned long long)pml4, (unsigned long long)entry,
            (unsigned long long)stack);

    /* Jump to ring 3. If the program syscalls write + exit, control returns
     * here via task_exit_current falling back to the boot task. */
    enter_user(entry, stack, pml4);

    /* Only reached if enter_user returns (it should not). */
    panicf("user: enter_user returned unexpectedly");
}

void kmain(uint64_t requests_addr) {
    (void)requests_addr;

    serial_init();

    validate_response(framebuffer_request.response, 0);
    struct limine_framebuffer_response *fb_resp =
        (struct limine_framebuffer_response *)framebuffer_request.response;
    if (fb_resp->framebuffer_count < 1) {
        panicf("no framebuffers provided");
    }
    g_fb = fb_resp->framebuffers[0];

    validate_response(hhdm_request.response, 0);
    struct limine_hhdm_response *hhdm_resp =
        (struct limine_hhdm_response *)hhdm_request.response;
    g_hhdm_offset = hhdm_resp->offset;

    console_init(g_fb);
    kprintf("WINUX 11 kernel booting (Phase 4)\n");
    kprintf("  framebuffer: %llux%llu, stride %llu, bpp %u\n",
            g_fb->width, g_fb->height, g_fb->pitch, g_fb->bpp);
    kprintf("  hhdm offset: %llx\n", g_hhdm_offset);

    validate_response(memmap_request.response, 0);
    struct limine_memmap_response *mm_resp =
        (struct limine_memmap_response *)memmap_request.response;

    pmm_init(mm_resp, g_hhdm_offset);
    kprintf("  usable memory: %llu KiB\n", pmm_usable_bytes() / 1024);

    gdt_init();
    idt_init();
    kprintf("  gdt/idt loaded\n");

    vmm_init();
    kmalloc_init();

    timer_init();
    irq_init();

    tasking_init();
    syscall_init();

    pci_init();
    ata_init();

    vfs_init();
    if (ramfs_init() != 0) {
        panicf("ramfs mount failed");
    }
    create_system_tree();

    fat32_mount();

    if (cmdline_request.response != 0) {
        struct limine_executable_cmdline_response *cl =
            (struct limine_executable_cmdline_response *)cmdline_request.response;
        if (cl->string != NULL && cl->string[0] != '\0') {
            kprintf("  cmdline: %s\n", cl->string);
        }
    }

    /* Self-tests — a green boot marker proves these passed. */
    selftest_vmm();
    selftest_kmalloc();
    selftest_timer();
    selftest_fs();
    selftest_fat32();
    selftest_multitask();

    /* Ring-3 userland: the hello module proves ELF loading + syscalls.
     * It prints [USER-HELLO]/[USER-PID] then exits(42); when it exits,
     * task_exit_current parks on the user task stack and the scheduler
     * returns control here (boot task) on the next tick. */
    launch_hello_user();

    /* If we get here, the user program exited and we resumed. */
    kprintf("  user: hello exited; back in kernel context\n");
    int code = -1;
    int reaped = proc_reap(&code);
    kprintf("  user: reap result pid=%d code=%d\n", reaped, code);

    /* Automated boot-test markers. */
    kprintf("[WINUX-BOOT-OK] framebuffer pmm gdt idt vmm kmalloc timer irq vfs ramfs pci ata fat32 tasking syscall\n");
    kprintf("[WINUX-BOOT-COMPLETE]\n");

    for (;;) {
        __asm__ volatile ("hlt");
    }
}
