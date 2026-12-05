/* Local, user-confirmed setup for the read-only probe. Reuses the existing
 * manager's config transaction pattern, ASCII assets and framebuffer path.
 * No writes until START/SELECT; never edits KERNEL/main or other titles. */
#include <psp2/display.h>
#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#ifdef VTC_TRIAL_SETUP
#include "trial_setup_plan.h"
#define SETUP_KIND "Trial"
#define SETUP_PREFIX "vttrial"
#define PAYLOAD "app0:trial.suprx"
#define PAYLOAD_MAX (256u*1024u)
#else
#include "setup_plan.h"
#define SETUP_KIND "Probe"
#define SETUP_PREFIX "vtprobe"
#define PAYLOAD "app0:probe.suprx"
#define PAYLOAD_MAX VTC_CONFIG_MAX
#endif
#include "manager_labels.h"

extern int taiReloadConfig(void);
#define CFG "ur0:tai/config.txt"
#define ALT "ux0:tai/config.txt"
#define TMP CFG "." SETUP_PREFIX "-new"
#define OLD CFG "." SETUP_PREFIX "-old"
#define MISSING ((int)0x80010002)
static char original[VTC_CONFIG_MAX], output[VTC_CONFIG_MAX], verify[PAYLOAD_MAX];
static unsigned char probe[PAYLOAD_MAX];
static uint32_t *fb;
static char result[96] = SETUP_KIND " setup ready. No changes made.";
static char io_detail[64];

static int kind(const char *p) {
    SceIoStat st; int r = sceIoGetstat(p, &st);
    if (r == MISSING) return 0;
    if (r < 0) return -1;
    return SCE_S_ISREG(st.st_mode) ? 1 : SCE_S_ISDIR(st.st_mode) ? 2 : -1;
}
static int read_file(const char *p, void *buf, size_t cap, size_t *n) {
    SceIoStat st; *n = 0;
    if (sceIoGetstat(p, &st) < 0 || !SCE_S_ISREG(st.st_mode) || st.st_size <= 0 || (uint64_t)st.st_size > cap) return -1;
    int f = sceIoOpen(p, SCE_O_RDONLY, 0); if (f < 0) return -1;
    while (*n < (size_t)st.st_size) {
        int k = sceIoRead(f, (char *)buf + *n, (size_t)st.st_size - *n);
        if (k <= 0 || (size_t)k > (size_t)st.st_size - *n) break;
        *n += k;
    }
    unsigned char extra; int e = sceIoRead(f, &extra, 1), c = sceIoClose(f);
    return *n == (size_t)st.st_size && e == 0 && c == 0 ? 0 : -1;
}
static int match(const char *p, const void *b, size_t n) {
    size_t m; return read_file(p, verify, sizeof(verify), &m) == 0 && m == n && !memcmp(verify, b, n);
}
static int io_error(const char *stage, int rc) {
    snprintf(io_detail, sizeof(io_detail), "%s: %08X", stage, (unsigned)rc);
    return -1;
}
static int create(const char *p, const void *b, size_t n) {
    SceIoStat st;
    int rc = sceIoGetstat(p, &st);
    if (rc != MISSING) return io_error("create stat", rc);
    /* Match the existing hardware-tested manager's creation flags/mode. */
    int f = sceIoOpen(p, SCE_O_WRONLY|SCE_O_CREAT, 0666); if (f < 0) return io_error("create open", f);
    size_t pos = 0;
    while (pos < n) {
        int k = sceIoWrite(f, (const char *)b + pos, n - pos);
        if (k <= 0 || (size_t)k > n - pos) { io_error("create write", k); break; }
        pos += k;
    }
    int s = sceIoSyncByFd(f, 0), c = sceIoClose(f);
    if (pos != n) return -1;
    if (s < 0) return io_error("create sync", s);
    if (c < 0) return io_error("create close", c);
    if (!match(p, b, n)) return io_error("create verify", -1);
    return 0;
}
static int move_absent(const char *a, const char *b) {
    return kind(b) == 0 ? sceIoRename(a, b) : -1;
}
static int alt_ok(void) { int k = kind(ALT); return k == 0 || k == 2; }
static void report(const char *s) {
    snprintf(result, sizeof(result), "%s", s);
    int f = sceIoOpen("ux0:data/vitatranslate-offline-setup.log", SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND, 0666);
    if (f >= 0) { sceIoWrite(f, s, strlen(s)); sceIoWrite(f, "\n", 1); sceIoClose(f); }
}
static void apply(int enable) {
    io_detail[0] = 0;
    size_t n, m, p;
    if (!alt_ok() || kind(CFG) != 1 || kind(TMP) != 0 || kind(OLD) != 0 ||
        read_file(CFG, original, sizeof(original), &n)) { report("Config preflight refused; no config change."); return; }
    int change = vtp_config_plan(original, n, enable, output, sizeof(output), &m);
    if (change < 0) { report("Ambiguous config; no change."); return; }
    if (enable) {
        if (read_file(PAYLOAD, probe, sizeof(probe), &p) || p == 0) { report("Missing packaged plugin; no config change."); return; }
        int k = kind(VTP_PATH);
        if (k == 0 && create(VTP_PATH, probe, p)) { report("Plugin copy failed; no config change."); return; }
        if (!match(VTP_PATH, probe, p)) { report("Existing plugin differs; no overwrite."); return; }
    }
    if (!change) { report(taiReloadConfig() < 0 ? "Already configured; reload failed." : "Already configured; reload OK."); return; }
    char bak[128]; snprintf(bak, sizeof(bak), CFG "." SETUP_PREFIX "-%016llx.bak", (unsigned long long)sceKernelGetSystemTimeWide());
    if (create(bak, original, n)) { report("Backup failed; original config unchanged."); return; }
    if (create(TMP, output, m)) { report("Staging failed; original config unchanged."); return; }
    if (!alt_ok() || !match(CFG, original, n)) { report("Config changed during staging; no replacement."); return; }
    if (move_absent(CFG, OLD) < 0) { report("Rename old failed; original config preserved."); return; }
    if (move_absent(TMP, CFG) < 0) {
        int ok = move_absent(OLD, CFG) >= 0 && match(CFG, original, n);
        report(ok ? "Install failed; original config restored." : "Recovery required; DO NOT REBOOT."); return;
    }
    if (!match(CFG, output, m)) {
        int ok = move_absent(CFG, TMP) >= 0 && move_absent(OLD, CFG) >= 0 && match(CFG, original, n);
        report(ok ? "Verification failed; original restored." : "Recovery required; DO NOT REBOOT."); return;
    }
    /* A separately verified original backup exists before old is removed. */
    if (!match(bak, original, n) || sceIoRemove(OLD) < 0) { report("Config saved; keep backup, inspect before reboot."); return; }
    if (taiReloadConfig() < 0) { report("Config saved, reload failed; do not launch game yet."); return; }
    report(enable ? SETUP_KIND " enabled. Exit, reopen the game." : SETUP_KIND " disabled. Original plugin entries preserved.");
}
static void line(int x, int y, const char *s, uint32_t color) {
    for (; *s && x + 16 < 960; s++, x += 13) {
        unsigned c = (unsigned char)*s; if (c < 32 || c > 126) c = '?';
        Label a = ml_ascii[c-32];
        for (unsigned j=0; j<a.h; j++) for (unsigned i=0; i<a.w; i++)
            if ((a.bits[j*(a.w/8)+i/8]>>(7-i%8))&1u) fb[(y+j)*960+x+i]=color;
    }
}
static void draw(void) {
    for (unsigned i=0; i<960u*544u; i++) fb[i]=0xff201810;
    line(30,32,"Vita Translate - Offline Hook " SETUP_KIND " Setup",0xffffffff);
#ifdef VTC_TRIAL_SETUP
    line(30,90,"Close the game first. Only PCSG01157 is affected.",0xffb8e6f0);
    line(30,145,"START : Temporarily switch to offline hook trial",0xffffffff);
    line(30,185,"SELECT: Restore original desktop translation plugin",0xffffffff);
#else
    line(30,90,"Only PCSG01157. No game memory patch. No OCR or network.",0xffb8e6f0);
    line(30,145,"START : Enable temporary read-only probe",0xffffffff);
    line(30,185,"SELECT: Disable temporary probe (keep original plugins)",0xffffffff);
#endif
    line(30,225,"CIRCLE: Exit without further changes",0xffffffff);
    line(30,285,"Backup and verify taiHEN config before any change.",0xffb8e6f0);
    line(30,355,result,0xff9defff);
    line(30,395,io_detail,0xffb8e6f0);
    SceDisplayFrameBuf f={sizeof(f),fb,960,0,960,544};
    sceDisplaySetFrameBuf(&f,SCE_DISPLAY_SETBUF_NEXTFRAME);
    sceDisplayWaitVblankStart();
}
int main(void) {
    SceUID mem=sceKernelAllocMemBlock("vtProbeSetup",SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,4*1024*1024,0);
    if(mem<0||sceKernelGetMemBlockBase(mem,(void**)&fb)<0)return 1;
    draw();
    unsigned old = 0; int armed = 0;
    for (;;) {
        SceCtrlData pad={0}; sceCtrlPeekBufferPositive(0,&pad,1);
        unsigned press=pad.buttons&~old; old=pad.buttons;
        if (!old) armed=1;
        if (armed && (press&SCE_CTRL_CIRCLE)) break;
        if (armed && (press&SCE_CTRL_START) && !(press&SCE_CTRL_SELECT)) { apply(1); draw(); }
        else if (armed && (press&SCE_CTRL_SELECT) && !(press&SCE_CTRL_START)) { apply(0); draw(); }
        sceKernelDelayThread(25000);
    }
    sceKernelExitProcess(0); return 0;
}
