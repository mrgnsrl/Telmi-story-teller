#ifndef STORYTELLER_TIME_HELPER__
#define STORYTELLER_TIME_HELPER__

#include <time.h>


// Seconds of a monotonic clock: only used for durations. The wall clock can jump by years when
// Telmi Sync sets the time over Wi-Fi (the console starts in 1970), which would wrongly end every timer.
long int get_time(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long int) ts.tv_sec;
}


static unsigned long time_lastTime = 0;

bool time_wait(void) {
    unsigned long currentTime = clock() * 1000 / CLOCKS_PER_SEC;
    if ((currentTime - time_lastTime) > 50) {
        time_lastTime = currentTime;
        return true;
    }
    return false;
}


#endif // STORYTELLER_TIME_HELPER__
