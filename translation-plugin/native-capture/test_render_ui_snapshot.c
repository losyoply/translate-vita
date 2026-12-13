#include "render_ui_snapshot.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    VtcUiSnapshot s={.layout={16,16,0,0,0,0},.prefs=PREF_DEFAULT,.epoch=7,.stamp=1000,.valid=1};
    assert(vt_ui_snapshot_reusable(&s,7,101000));
    assert(!vt_ui_snapshot_reusable(&s,7,101001));
    assert(!vt_ui_snapshot_reusable(&s,8,1001));
    assert(!vt_ui_snapshot_reusable(&s,7,999));
    s.menu=1;assert(!vt_ui_snapshot_reusable(&s,7,1001));s.menu=0;
    s.gesture_active=1;assert(!vt_ui_snapshot_reusable(&s,7,1001));s.gesture_active=0;
    s.selecting=1;assert(!vt_ui_snapshot_reusable(&s,7,1001));s.selecting=0;
    s.adjusting=1;assert(!vt_ui_snapshot_reusable(&s,7,1001));s.adjusting=0;
    s.dragging=1;assert(!vt_ui_snapshot_reusable(&s,7,1001));s.dragging=0;
    s.prefs.pw=0;assert(!vt_ui_snapshot_reusable(&s,7,1001));s.prefs=(VtcPrefs)PREF_DEFAULT;
    vt_ui_snapshot_clear(&s);assert(!vt_ui_snapshot_reusable(&s,7,1001));
    puts("UI snapshot: bounded age, geometry, interaction, epoch, invalidation PASS");return 0;
}
