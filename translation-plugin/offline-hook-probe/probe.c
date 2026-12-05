/* GPL-3.0. Read-only game compatibility probe, not a text hook. Never writes
 * executable memory, never starts a worker, never uses network/OCR. */
#include <psp2/io/fcntl.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <taihen.h>
#include <stdint.h>
#include "probe_plan.h"
#include "sfo.h"
#include "vjo_import.h"

static uint8_t sfo[8192];

static void log_line(const char *msg) {
    SceUID fd = sceIoOpen("ux0:data/vitatranslate-offline-probe.log",
                          SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd >= 0) {
        sceIoWrite(fd, msg, sceClibStrnlen(msg, 512));
        sceIoClose(fd);
    }
}

int module_start(SceSize argc, const void *args) {
    (void)argc; (void)args;
    char title[16] = {0}, version[16] = {0}, msg[384];
    log_line("probe v2: entered module_start; no hook installed\n");
    SceUID fd = sceIoOpen("app0:sce_sys/param.sfo", SCE_O_RDONLY, 0);
    if (fd < 0) {
        sceClibSnprintf(msg, sizeof(msg), "probe v2: SFO open failed %08X; no hook installed\n", (unsigned)fd);
        log_line(msg);
        return SCE_KERNEL_START_NO_RESIDENT;
    }
    int n = sceIoRead(fd, sfo, sizeof(sfo));
    sceIoClose(fd);
    if (n <= 0 || (unsigned)n >= sizeof(sfo) ||
        vjo_sfo_string(sfo, n, "TITLE_ID", title, sizeof(title)) != 0 ||
        strcmp(title, "PCSG01157")) {
        log_line("probe v2: SFO read/title check refused; no hook installed\n");
        return SCE_KERNEL_START_NO_RESIDENT;
    }
    if (vjo_sfo_string(sfo, n, "APP_VER", version, sizeof(version)) != 0) {
        log_line("preflight: APP_VER unreadable; no hook installed\n");
        return SCE_KERNEL_START_NO_RESIDENT;
    }
    const VjoLunaSite *site = vtc_probe_site(title, version);
    if (!site) {
        log_line("preflight: unsupported or ambiguous version; no hook installed\n");
        return SCE_KERNEL_START_NO_RESIDENT;
    }
    if (!VJO_IMPORT_READY(taiGetModuleInfo) || !VJO_IMPORT_READY(sceKernelGetModuleInfo)) {
        log_line("preflight: module info import unavailable; no hook installed\n");
        return SCE_KERNEL_START_NO_RESIDENT;
    }
    tai_module_info_t tai;
    SceKernelModuleInfo mi;
    sceClibMemset(&tai, 0, sizeof(tai)); tai.size = sizeof(tai);
    sceClibMemset(&mi, 0, sizeof(mi)); mi.size = sizeof(mi);
    if (taiGetModuleInfo(TAI_MAIN_MODULE, &tai) < 0 ||
        sceKernelGetModuleInfo(tai.modid, &mi) < 0 || !mi.segments[0].vaddr || !mi.segments[0].memsz) {
        log_line("preflight: main module unavailable; no hook installed\n");
        return SCE_KERNEL_START_NO_RESIDENT;
    }
    unsigned len = sceClibStrnlen(mi.path, sizeof(mi.path));
    if (len < 10 || len == sizeof(mi.path) || strcmp(mi.path + len - 9, "eboot.bin") ||
        (mi.path[len - 10] != '/' && mi.path[len - 10] != ':')) {
        log_line("preflight: unexpected main module path; no hook installed\n");
        return SCE_KERNEL_START_NO_RESIDENT;
    }
    const uint8_t *code = (const uint8_t *)mi.segments[0].vaddr;
    uint32_t base = (uint32_t)(uintptr_t)code, size = mi.segments[0].memsz;
    uint32_t off = VJO_LUNA_NO_OFFSET; int thumb = -1;
    int r = vtc_probe_check(site, code, base, size, &off, &thumb);
    sceClibSnprintf(msg, sizeof(msg),
        "preflight: %.9s APP_VER %s NID %08X seg0 %08X+%X candidate +%X ISA %d result %s (%d)\nno hook installed; no OCR; no network\n",
        title, version, (unsigned)tai.module_nid, (unsigned)base, (unsigned)size,
        (unsigned)off, thumb, vjo_place_reason(r), r);
    log_line(msg);
    return SCE_KERNEL_START_NO_RESIDENT;
}

int module_stop(SceSize argc, const void *args) {
    (void)argc; (void)args;
    return SCE_KERNEL_STOP_SUCCESS;
}
