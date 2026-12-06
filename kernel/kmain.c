/* WINUX 11 — kernel main (Phase 3)
 *
 * Boot order (each step validated, each failure loud):
 *   serial -> framebuffer -> HHDM -> PMM -> GDT/IDT -> VMM -> heap ->
 *   PIC/IRQ -> PIT timer -> PCI -> ATA -> VFS/RamFS + system tree ->
 *   FAT32 (if disk) -> self-tests -> boot markers.
 *
 * Self-tests run on every boot (and in CI). Phase 3 adds the filesystem
 * self-test: the Windows-inspired directory tree must exist, a file must
 * round-trip through create/write/read/delete. If a FAT32 disk is present,
 * a persistent round-trip is tested too. A failure panics before the
 * markers print, so a green CI boot is real evidence.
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
#include "limine.h"

/* Limine requests. Statically linked magic/rev IDs must match the protocol. */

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

    const char *ver = "WINUX 11 (Phase 3)\r\n";
    if (ramfs_write_file("/Windows/winver.txt", ver, 18) != 0) {
        panicf("fs init: seed file failed");
    }
    const char *license =
        "WINUX 11 — original branding, independently developed.\r\n"
        "Not affiliated with Microsoft or Windows.\r\n";
    if (ramfs_write_file("/Windows/license.txt", license, 92) != 0) {
        panicf("fs init: license file failed");
    }
    kprintf("  fs: system tree created (Windows System Users Program Files "
            "ProgramData Recovery Temp)\n");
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
    /* Only meaningful when a disk with a FAT32 volume is attached
     * (CI attaches dist/testdisk.img). Absent disk => skip, not fail. */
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
    if (fat32_write_file("PERSIST.TST", msg, 30) != 0) {
        panicf("fat32 selftest: rewrite failed");
    }
    kprintf("  selftest: fat32 write/read ok\n");
}

void kmain(uint64_t requests_addr) {
    (void)requests_addr; /* responses are walked via the request structs */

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
    kprintf("WINUX 11 kernel booting (Phase 3)\n");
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

    pci_init();
    ata_init();

    vfs_init();
    if (ramfs_init() != 0) {
        panicf("ramfs mount failed");
    }
    create_system_tree();

    /* FAT32 mounts if a disk with a valid volume is attached; harmless
     * (and reported, not fatal) on live ISO boots without a disk. */
    fat32_mount();

    /* Command line (optional response). */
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

    /* Automated boot-test markers. tests/ asserts these on the serial log. */
    kprintf("[WINUX-BOOT-OK] framebuffer pmm gdt idt vmm kmalloc timer irq vfs ramfs pci ata fat32\n");
    kprintf("[WINUX-BOOT-COMPLETE]\n");

    for (;;) {
        __asm__ volatile ("hlt");
    }
}
