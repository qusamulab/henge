/* The game controllers connected to the device: one registry for the process, filled in by the platform
 * and read by whichever guest runs (vm/host/host_activity.c shows them as android.view.InputDevice). */
#include "../android.h"
#include "henge/henge.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static char names[HENGE_PADS][HENGE_PAD_NAME]; /* "" = not connected */
static atomic_int generation;

void henge_pad_connect(int pad, const char *name)
{
    if (pad < 0 || pad >= HENGE_PADS) return;
    pthread_mutex_lock(&lock);
    snprintf(names[pad], sizeof names[pad], "%s", !name ? "" : name[0] ? name : "Controller");
    atomic_fetch_add(&generation, 1);
    pthread_mutex_unlock(&lock);
}

int hr_pad_generation(void) { return atomic_load(&generation); }

int henge_pad_name(int pad, char name[HENGE_PAD_NAME])
{
    name[0] = 0;
    if (pad < 0 || pad >= HENGE_PADS) return 0;
    pthread_mutex_lock(&lock);
    memcpy(name, names[pad], HENGE_PAD_NAME);
    pthread_mutex_unlock(&lock);
    return name[0] != 0;
}

/* NDK AMOTION_EVENT_AXIS_* -> enum henge_pad_axis; triggers are reported under both of their names */
int hr_pad_axis(int android_axis)
{
    switch (android_axis) {
    case 0: return HENGE_PAD_LX;
    case 1: return HENGE_PAD_LY;
    case 11: return HENGE_PAD_RX;   /* Z */
    case 14: return HENGE_PAD_RY;   /* RZ */
    case 15: return HENGE_PAD_HAT_X;
    case 16: return HENGE_PAD_HAT_Y;
    case 17: case 23: return HENGE_PAD_LT; /* LTRIGGER, BRAKE */
    case 18: case 22: return HENGE_PAD_RT; /* RTRIGGER, GAS */
    default: return -1;
    }
}
