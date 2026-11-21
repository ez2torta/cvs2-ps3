/* Sonda minima para PS3: solo comprueba que el .pkg arranca y que se puede
 * escribir en /dev_hdd0. No usa memoria grande ni codigo del guest.
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <lv2/process.h>
#include <lv2/sysfs.h>
#include <sys/file.h>

static void put(const char *path, const char *msg)
{
    s32 fd = -1;
    if (sysLv2FsOpen(path, SYS_O_WRONLY | SYS_O_CREAT | SYS_O_TRUNC,
                     &fd, 0666, NULL, 0) == 0 && fd >= 0) {
        u64 w = 0;
        sysLv2FsWrite(fd, msg, (u64)strlen(msg), &w);
        sysLv2FsClose(fd);
    }
}

int main(void)
{
    sysLv2FsMkdir("/dev_hdd0/tmp", 0777);
    put("/dev_hdd0/game/CVS2PRO01/USRDIR/probe.txt", "probe-ok\n");
    put("/dev_hdd0/tmp/probe.txt", "probe-ok\n");
    put("/dev_hdd0/probe.txt", "probe-ok\n");
    put("/dev_usb000/probe.txt", "probe-ok\n");
    printf("[probe] ok\n");
    fflush(stdout);
    sysProcessExit(0);
    return 0;
}
