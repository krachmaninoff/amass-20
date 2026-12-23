#include "controls.h"
#include <assert.h>
#include <math.h>

int main(void)
{
    Sound s=initial_sound();
    assert(control_travel(&s,WIDTH,.5f) && s.width==.25f);
    assert(control_travel(&s,HP_FREQ,.25f) && fabsf(s.filters.hp_hz-158.11388f)<.001f);
    assert(control_travel(&s,MIX1,.5f) && fabsf(s.mix1-.15f)<.00001f);
    assert(!control_travel(&s,WIDTH,NAN) && s.width==.25f);
    for (int id=0;id<PARAMS;++id) {
        if (id==WAVE1 || id==WAVE2 || id==RANGE1 || id==RANGE2 || id==MODEL) continue;
        for (int i=0;i<=1000;++i) {
            float pos=i*.001f;
            assert(control_travel(&s,id,pos));
            assert(fabsf(control_position(0,id,control_get(&s,id))-pos)<.00001f);
        }
    }
    s.filters.model=PANEL_BUFFERED;
    assert(control_travel(&s,WIDTH,.5f) && s.width==.5f);
    return 0;
}
