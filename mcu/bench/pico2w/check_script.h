/* The frames whose values are compared between the PC and the board: 10 IC, 2,000 OP, 50 HOLD, 200 of a
   repetitive run; a checksum over every slot's value after every frame. */
#ifndef CHECK_SCRIPT_H
#define CHECK_SCRIPT_H
#include "engine.h"

static void start_table(ac_engine_t *e, const ac_table_t *t)
{
    ac_init(e, t);
    int32_t v = 397284474;                      /* 0.37 MU */
    for (int i = 0; i < t->ninputs; i++) {
        ac_set_input(e, t->inputs[i], v);
        v = -(v / 10) * 7;
    }
}

static uint32_t check_frames(ac_engine_t *e, int nslots, int frames, uint32_t h)
{
    for (int f = 0; f < frames; f++) {
        ac_frame(e);
        for (int s = 0; s < nslots; s++)
            h = (h ^ (uint32_t)e->values[s]) * 16777619u;
    }
    return h;
}

static uint32_t check_run(ac_engine_t *e, int nslots)
{
    uint32_t h = 2166136261u;
    ac_set_mode(e, AC_IC);
    h = check_frames(e, nslots, 10, h);
    ac_set_mode(e, AC_OP);
    h = check_frames(e, nslots, 2000, h);
    ac_set_mode(e, AC_HOLD);
    h = check_frames(e, nslots, 50, h);
    ac_start_repetitive(e, 5, 60);
    h = check_frames(e, nslots, 200, h);
    return (h ^ e->any_overload) * 16777619u;
}
#endif
