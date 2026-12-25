#ifndef STORYTELLER_APP_AUTOSLEEP__
#define STORYTELLER_APP_AUTOSLEEP__

#include "./app_screenhold.h"

#include <time.h>

#include "system/display.h"

#include "./app_parameters.h"

static bool app_autosleep_locked = false;
static long int app_autosleep_time = 0;
static int app_autosleep_timeScreenOn = 0;
static int app_autosleep_timeScreenOff = 0;
// The screen was switched off for inactivity (not by a story): the next button only wakes it up.
static bool app_autosleep_screenSlept = false;

long int autosleep_timestamp(void) {
    // monotonic: the wall clock jumps from 1970 to today when Telmi Sync sets the time over Wi-Fi,
    // which made the console believe it had been idle for decades and shut down
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long int) ts.tv_sec;
}

void autosleep_keepAwake(void)
{
    if(display_enabled) {
        app_autosleep_time = autosleep_timestamp() + app_autosleep_timeScreenOn;
    } else {
        app_autosleep_time = autosleep_timestamp() + app_autosleep_timeScreenOff;
    }
}

// Inactivity, in two steps: screen on -> after timeScreenOn the screen goes to sleep (off);
// screen off -> after timeScreenOff the console shuts down. True = time to shut down.
bool autosleep_isSleepingTime(void)
{
    long int cTime = autosleep_timestamp();
    if(app_autosleep_locked || cTime <= app_autosleep_time) {
        return false;
    }
    if(screenhold_active()) { // a button pressed just now, or the START + SELECT menu open
        autosleep_keepAwake();
        return false;
    }
    // same times (music playing, end of the night light): shut down directly, as before
    if(display_enabled && app_autosleep_timeScreenOn != app_autosleep_timeScreenOff) {
        display_setScreen(false);
        app_autosleep_screenSlept = true;
        app_autosleep_time = cTime + app_autosleep_timeScreenOff;
        return false;
    }
    return true;
}

bool autosleep_isScreenSlept(void) {
    return app_autosleep_screenSlept && !display_enabled;
}

// A button was pressed while the screen slept: screen back on, the press does nothing else.
void autosleep_wakeScreen(void) {
    app_autosleep_screenSlept = false;
    display_setScreen(true);
    autosleep_keepAwake();
}

void autosleep_lock(void) {
    app_autosleep_locked = true;
}

void autosleep_unlock(int timeScreenOn, int timeScreenOff) {
    app_autosleep_timeScreenOn = timeScreenOn;
    app_autosleep_timeScreenOff = timeScreenOff;
    autosleep_keepAwake();
    app_autosleep_locked = false;
}

// Updates the inactivity times (parameters changed remotely) without touching the lock.
void autosleep_setTimes(int timeScreenOn, int timeScreenOff) {
    app_autosleep_timeScreenOn = timeScreenOn;
    app_autosleep_timeScreenOff = timeScreenOff;
    autosleep_keepAwake();
}

void autosleep_init(int timeScreenOn, int timeScreenOff)
{
    autosleep_unlock(timeScreenOn, timeScreenOff);
}

#endif // STORYTELLER_APP_AUTOSLEEP__