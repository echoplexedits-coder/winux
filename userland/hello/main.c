/* WINUX 11 userland — hello: first ring-3 program.
 * Proves the full user/kernel stack: ELF loading, own address space,
 * syscall write, getpid, exit. If this program's message appears on the
 * serial log, ring-3 execution genuinely worked.
 */

#include <stdint.h>
#include "winux/user.h"

void _start(void) {
    wwrite(1, "[USER-HELLO] ring 3 alive\n", 26);
    wwrite(1, "[USER-PID] ", 11);
    char pidbuf[8] = "......\n";
    long pid = wgetpid();
    /* tiny itoa */
    for (int i = 5; i >= 0; i--) {
        pidbuf[i] = '0' + (pid % 10);
        pid /= 10;
        if (pid == 0) {
            break;
        }
    }
    wwrite(1, pidbuf, 8);
    wexit(42);
}
