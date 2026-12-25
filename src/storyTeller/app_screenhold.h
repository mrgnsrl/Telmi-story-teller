#ifndef STORYTELLER_APP_SCREENHOLD__
#define STORYTELLER_APP_SCREENHOLD__

#include <stdbool.h>
#include <time.h>

//
// Keeps the screen on for a while: after any button (someone is using the console) and while the START + SELECT
// menu is open. Checked by every place that switches the screen off by itself (inactivity, music player after
// 10 seconds, story without picture): none of them may cut the screen during that time.
//

#define SCREENHOLD_AFTER_BUTTON 15

static long int screenholdUntil = 0;

static long int screenhold_now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long int) ts.tv_sec;
}

// The screen stays on for at least the given number of seconds.
void screenhold_for(int seconds) {
    long int until = screenhold_now() + seconds;
    if (until > screenholdUntil) {
        screenholdUntil = until;
    }
}

bool screenhold_active(void) {
    return screenhold_now() < screenholdUntil;
}

#endif // STORYTELLER_APP_SCREENHOLD__
