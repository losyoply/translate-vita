#include <assert.h>
#include <stdio.h>
#include "setup_plan.h"
int main(void) {
    const char in[] = "# preserve\r\n*KERNEL\r\nur0:tai/a.skprx\r\n*PCSG01157\r\n" VTC_PLUGIN "\r\n*PCSG00992\nux0:data/b.suprx\n";
    char out[512], back[512]; size_t n, m;
    assert(vtp_config_plan(in, sizeof(in)-1, 1, out, sizeof(out), &n) == 1);
    assert(vtp_config_plan(out, n, 1, back, sizeof(back), &m) == 0 && n == m && !memcmp(out, back, n));
    assert(vtp_config_plan(out, n, 0, back, sizeof(back), &m) == 1 && m == sizeof(in)-1 && !memcmp(in, back, m));
    assert(vtp_config_plan(in, sizeof(in)-1, 0, back, sizeof(back), &m) == 0);
    assert(vtp_config_plan(in, sizeof(in)-1, 1, out, 10, &n) < 0);
    const char dup[] = "*PCSG01157\n*PCSG01157\n";
    const char global[] = "*main\n" VTP_PATH "\n*PCSG01157\n";
    const char other[] = "*PCSG00992\n";
    const char same[] = "*PCSG01157\n" VTP_PATH "\n" VTP_PATH "\n";
    const char no_nl[] = "*PCSG01157";
    assert(vtp_config_plan(dup, sizeof(dup)-1, 1, out, sizeof(out), &n) < 0);
    assert(vtp_config_plan(global, sizeof(global)-1, 1, out, sizeof(out), &n) < 0);
    assert(vtp_config_plan(other, sizeof(other)-1, 1, out, sizeof(out), &n) < 0);
    assert(vtp_config_plan(same, sizeof(same)-1, 0, out, sizeof(out), &n) < 0);
    assert(vtp_config_plan(no_nl, sizeof(no_nl)-1, 1, out, sizeof(out), &n) < 0);
    puts("setup-plan: preservation, reversible insert, and refusal PASS (10 assertions)");
    return 0;
}
