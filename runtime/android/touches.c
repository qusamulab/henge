/* The fingers on the screen, and the MotionEvent action each touch turns into. Both activity hosts
 * (activity.c and vm/host/host_activity.c) deliver their touches through this. */
#include "../android.h"
#include "henge/henge.h"

#include <string.h>

int hr_touches_update(struct hr_touches *t, int phase, int id, float x, float y, int *index)
{
    int i = t->count - 1, action;
    while (i >= 0 && t->fingers[i].id != id) i--;
    if (phase == HENGE_TOUCH_BEGAN) {
        if (i >= 0 || t->count == HR_MAX_POINTERS) return -1;
        i = t->count++;
        t->fingers[i].id = id;
        action = i == 0 ? HR_MOTION_DOWN : (HR_MOTION_POINTER_DOWN | i << 8);
    } else if (i < 0) {
        return -1;
    } else if (phase == HENGE_TOUCH_MOVED) {
        action = HR_MOTION_MOVE;
    } else if (phase == HENGE_TOUCH_ENDED) {
        action = t->count == 1 ? HR_MOTION_UP : (HR_MOTION_POINTER_UP | i << 8);
    } else {
        action = HR_MOTION_CANCEL;
    }
    t->fingers[i].x = x;
    t->fingers[i].y = y;
    *index = i;
    return action;
}

void hr_touches_finish(struct hr_touches *t, int phase, int index)
{
    if (phase == HENGE_TOUCH_ENDED) {
        memmove(&t->fingers[index], &t->fingers[index + 1], (size_t)(t->count - index - 1) * sizeof t->fingers[0]);
        t->count--;
    } else if (phase == HENGE_TOUCH_CANCELLED) {
        t->count = 0;
    }
}
