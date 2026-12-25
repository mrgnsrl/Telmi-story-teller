#include <poll.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "system/system.h"
#include "system/keymap_hw.h"
#include "system/settings.h"
#include "system/settings_sync.h"
#include "system/display.h"
#include "system/device_model.h"

#include "./logs_helper.h"
#include "./time_helper.h"
#include "./app_lock.h"
#include "./app_brightness.h"
#include "./app_volume.h"
#include "./app_autosleep.h"
#include "./sdl_helper.h"
#include "./app_selector.h"
#include "./app_parameters.h"
#include "./app_sleeptimer.h"
#include "./headphone.h"
#include "./app_battery.h"
#include "./app_stats.h"
#include "./app_care.h"
#include "./app_quickmenu.h"

// Written by telmiRemote: "shutdown" or "reboot" requested from Telmi Sync
#define POWER_ORDER_FLAG "/tmp/.telmiPowerOrder"
// Read by runtime.sh: reboot instead of shutting down
#define REBOOT_ORDER_FLAG "/tmp/.rebootOrder"
// Battery level for telmiRemote (Wi-Fi console list)
#define BATTERY_INFO_PATH "/tmp/.telmiBattery"

// for ev.value
#define RELEASED 0
#define PRESSED 1
#define REPEAT 2

// Global Variables
static int input_fd;
static struct input_event ev;
static struct pollfd fds[1];

static long long monotonic_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long) ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}

bool keyinput_isValid(void) {
    read(input_fd, &ev, sizeof(ev));

    if (ev.type != EV_KEY || ev.value > REPEAT) {
        return false;
    }

    return true;
}

int main(int argc, char *argv[]) {
    srand(time(NULL));
    display_init();
    video_audio_init();
    settings_init();
    getDeviceModel();
    {
        char msg[64];
        snprintf(msg, sizeof(msg), "DEVICE_ID=%d", DEVICE_ID);
        writeLog("storyTeller", msg);
    }
    parameters_init();
    stats_init();
    care_init();
    headphone_init();
    video_statusSleepSeconds = sleeptimer_secondsLeft;
    video_statusLimitSeconds = stats_dailyLimitRemaining;
    video_statusHeadphones = headphone_isPlugged;
    settings_setVolume(parameters_getAudioVolumeStartup(), true);
    settings_setBrightness(parameters_getScreenBrightnessStartup(), true, false);

    autosleep_init(parameters_getScreenOnInactivityTime(), parameters_getScreenOffInactivityTime());
    audio_setSpeakerProfile(parameters_getSpeakerProfile());
    app_init();

    input_fd = open("/dev/input/event0", O_RDONLY);
    memset(&fds, 0, sizeof(fds));
    fds[0].fd = input_fd;
    fds[0].events = POLLIN;

    bool rebootRequested = false;
    bool batteryEmpty = false;
    // START + SELECT held together for 3 seconds: quick menu (Wi-Fi)
    bool startHeld = false, selectHeld = false, comboStarted = false, comboUsed = false;
    int wakeKey = -1; // button that woke the screen up: its release is ignored
    long long comboSince = 0;
    bool isMenuPressed = false;
    bool menuPreventDefault = false;
    bool startPowerPressed = false;
    long startPowerPressedTime = 0;

    while (1) {
        if (sleeptimer_update() || autosleep_isSleepingTime() || (startPowerPressed && (get_time() - startPowerPressedTime) > 1)) {
            goto exit_loop;
        }

        bool forceRefreshScreen = applock_checkLock();
        if (startHeld && selectHeld && !comboUsed && monotonic_ms() - comboSince >= 3000) {
            comboUsed = true;
            if (quickmenu_isOpen()) {
                quickmenu_close();
            } else {
                quickmenu_open();
            }
            forceRefreshScreen = true;
        }
        forceRefreshScreen = app_volume_checkDisplay() || forceRefreshScreen;
        forceRefreshScreen = app_volume_enforceMax() || forceRefreshScreen;
        forceRefreshScreen = app_brightness_checkDisplay() || forceRefreshScreen;
        if (parameters_reloadIfChanged()) {
            autosleep_setTimes(parameters_getScreenOnInactivityTime(), parameters_getScreenOffInactivityTime());
            audio_setSpeakerProfile(parameters_getSpeakerProfile());
        }
        // Parents' lock: playback paused, lock screen, only the power button works.
        // Locked remotely, by the lock hours (bedtime) or by the daily listening limit;
        // the night light stays available at bedtime and once the daily limit is reached.
        static time_t lockCheckedAt = 0;
        static bool remoteLocked = false;
        if (time(NULL) != lockCheckedAt) { // once per second is enough
            lockCheckedAt = time(NULL);
            bool playing = audio_isPlaying() && !audio_isPaused();
            char listening[STR_MAX];
            app_getListeningStory(listening, sizeof(listening));
            stats_tick(playing && !app_isNightLight(), listening);
            if (care_tick(playing && !app_isNightLight())) {
                batteryEmpty = true;
                goto exit_loop;
            }

            int lockReason = 0;
            if (parameters_isRemoteLocked()) {
                lockReason = LOCK_REASON_REMOTE;
            } else if (!app_isNightLight() && parameters_isLocked()) {
                lockReason = LOCK_REASON_HOURS;
                parameters_lockUntil(video_lockUntil, sizeof(video_lockUntil));
            } else if (!app_isNightLight() && care_isLimitLocked()) {
                lockReason = LOCK_REASON_LIMIT;
            }
            if (lockReason != video_lockReason) {
                video_lockReason = lockReason;
                forceRefreshScreen = true;
            }
            remoteLocked = lockReason != 0;
            if (remoteLocked && quickmenu_isOpen()) {
                quickmenu_close();
            }
            forceRefreshScreen = quickmenu_tick() || forceRefreshScreen;
            app_reloadContentIfIdle();

            static time_t batteryWrittenAt = 0;
            if (lockCheckedAt - batteryWrittenAt >= 30) {
                batteryWrittenAt = lockCheckedAt;
                FILE *bf = fopen(BATTERY_INFO_PATH, "w");
                if (bf != NULL) {
                    fprintf(bf, "%d\n", app_battery_getPercentage());
                    fclose(bf);
                }
            }

            FILE *pf = fopen(POWER_ORDER_FLAG, "r");
            if (pf != NULL) {
                char order[16] = {0};
                if (fgets(order, sizeof(order), pf) == NULL) {
                    order[0] = '\0';
                }
                fclose(pf);
                unlink(POWER_ORDER_FLAG);
                if (strncmp(order, "reboot", 6) == 0) {
                    rebootRequested = true;
                    goto exit_loop;
                }
                if (strncmp(order, "shutdown", 8) == 0) {
                    goto exit_loop;
                }
            }
        }
        if (remoteLocked != video_remoteLocked) {
            video_remoteLocked = remoteLocked;
            if (remoteLocked && audio_isPlaying() && !audio_isPaused()) {
                audio_pause();
            }
            forceRefreshScreen = true;
        }
        // status bar out of date (a minute passed, Wi-Fi connected, files arriving...): redraw it
        static time_t statusCheckedAt = 0;
        if (time(NULL) != statusCheckedAt) {
            statusCheckedAt = time(NULL);
            if (display_enabled && !video_remoteLocked && video_statusChanged()) {
                video_applyToVideo();
            }
        }
        if (!remoteLocked) {
            app_update();
        } else {
            usleep(50000); // nothing to animate: don't spin
        }
        headphone_check();

        if (poll(fds, 1, 0) > 0) {
            if (!keyinput_isValid()) {
                continue;
            }
            if (ev.code != HW_BTN_POWER) {
                screenhold_for(SCREENHOLD_AFTER_BUTTON); // someone is using the console: the screen stays on
            }
            // screen asleep for inactivity: the first press only wakes it up
            if (ev.value == PRESSED && autosleep_isScreenSlept() && ev.code != HW_BTN_POWER) {
                autosleep_wakeScreen();
                wakeKey = ev.code;
                app_forceRefreshScreen();
                continue;
            }
            if (wakeKey >= 0 && ev.code == wakeKey) {
                if (ev.value == RELEASED) {
                    wakeKey = -1;
                }
                continue;
            }
            if (remoteLocked && ev.code != HW_BTN_POWER) {
                // bedtime or daily limit: A opens the night light, nothing else
                if (video_lockReason != LOCK_REASON_REMOTE && ev.value == RELEASED && (ev.code == HW_BTN_A || ev.code == HW_BTN_B)) {
                    autosleep_keepAwake();
                    app_openNightLight();
                }
                continue;
            }
            switch (ev.value) {
                case PRESSED:
                    switch (ev.code) {
                        case HW_BTN_MENU:
                            isMenuPressed = true;
                            forceRefreshScreen = applock_startTimer() || forceRefreshScreen;
                            if (applock_isLocked()) {
                                menuPreventDefault = true;
                            }
                            break;
                        case HW_BTN_POWER:
                            if (!applock_isLocked()) {
                                startPowerPressedTime = get_time();
                                startPowerPressed = true;
                            }
                            break;
                        case HW_BTN_START:
                        case HW_BTN_SELECT:
                            if (ev.code == HW_BTN_START) {
                                startHeld = true;
                            } else {
                                selectHeld = true;
                            }
                            if (startHeld && selectHeld && !comboStarted) {
                                comboStarted = true;
                                comboSince = monotonic_ms();
                            }
                            break;
                    }
                    break;

                case RELEASED:
                    if (ev.code == HW_BTN_START) {
                        startHeld = false;
                    } else if (ev.code == HW_BTN_SELECT) {
                        selectHeld = false;
                    }
                    if (applock_isLocked()) {
                        if (!startHeld && !selectHeld) {
                            comboStarted = comboUsed = false;
                        }
                        if (ev.code == HW_BTN_MENU) {
                            forceRefreshScreen = applock_stopTimer() || forceRefreshScreen;
                        }
                        break;
                    }
                    autosleep_keepAwake();
                    if (ev.code == HW_BTN_START || ev.code == HW_BTN_SELECT) {
                        if (ev.code == HW_BTN_START) {
                            startHeld = false;
                        } else {
                            selectHeld = false;
                        }
                        if (comboStarted) {
                            // part of START + SELECT: no play / pause, no favorite
                            if (!startHeld && !selectHeld) {
                                comboStarted = false;
                                comboUsed = false;
                            }
                            break;
                        }
                    }
                    if (quickmenu_isOpen() && ev.code != HW_BTN_POWER && ev.code != HW_BTN_VOLUME_UP && ev.code != HW_BTN_VOLUME_DOWN && ev.code != HW_BTN_MENU) {
                        switch (ev.code) {
                            case HW_BTN_UP:
                                quickmenu_up();
                                break;
                            case HW_BTN_DOWN:
                                quickmenu_down();
                                break;
                            case HW_BTN_LEFT:
                                quickmenu_left();
                                break;
                            case HW_BTN_RIGHT:
                                quickmenu_right();
                                break;
                            case HW_BTN_A:
                                quickmenu_ok();
                                break;
                            case HW_BTN_B:
                            case HW_BTN_X:
                            case HW_BTN_Y:
                                quickmenu_back();
                                break;
                            default:
                                break;
                        }
                        forceRefreshScreen = true;
                        break;
                    }
                    switch (ev.code) {
                        case HW_BTN_POWER:
                            startPowerPressed = false;
                            break;
                        case HW_BTN_MENU:
                            if (!menuPreventDefault) {
                                app_menu();
                            }
                            isMenuPressed = false;
                            menuPreventDefault = false;
                            forceRefreshScreen = applock_stopTimer() || forceRefreshScreen;
                            break;
                        case HW_BTN_LEFT:
                            if (time_wait()) {
                                app_previous();
                            }
                            break;
                        case HW_BTN_RIGHT:
                            if (time_wait()) {
                                app_next();
                            }
                            break;
                        case HW_BTN_UP:
                            if (time_wait()) {
                                app_up();
                            }
                            break;
                        case HW_BTN_DOWN:
                            if (time_wait()) {
                                app_down();
                            }
                            break;
                        case HW_BTN_START:
                            if (time_wait()) {
                                app_pause();
                            }
                            break;
                        case HW_BTN_SELECT:
                            if (time_wait()) {
                                app_select(); // favorites in the stories lists, play / pause elsewhere
                            }
                            break;
                        case HW_BTN_A:
                        case HW_BTN_B:
                            if (time_wait()) {
                                app_ok();
                            }
                            break;
                        case HW_BTN_Y:
                        case HW_BTN_X:
                            if (time_wait()) {
                                app_home();
                            }
                            break;
                    }

                    if (isMenuPressed) {
                        switch (ev.code) {
                            case HW_BTN_L2:
                            case HW_BTN_VOLUME_DOWN:
                                forceRefreshScreen = app_brightness_down();
                                applock_stopTimer();
                                menuPreventDefault = true;
                                break;
                            case HW_BTN_R2:
                            case HW_BTN_VOLUME_UP:
                                forceRefreshScreen = app_brightness_up();
                                applock_stopTimer();
                                menuPreventDefault = true;
                                break;
                            default:
                                break;
                        }
                    } else {
                        switch (ev.code) {
                            case HW_BTN_VOLUME_DOWN:
                                forceRefreshScreen = app_volume_down();
                                break;
                            case HW_BTN_VOLUME_UP:
                                forceRefreshScreen = app_volume_up();
                                break;
                            default:
                                break;
                        }
                    }
                    break;

                default:
                    break;
            }
        }

        if (video_messageChanged()) {
            forceRefreshScreen = true;
        }
        if (forceRefreshScreen) {
            app_forceRefreshScreen();
        }
    }

exit_loop:
    app_save();
    stats_save();
    if (batteryEmpty) {
        writeLog("storyTeller", "battery empty: shutdown");
    }
    display_setScreen(true);
    video_audio_quit();
    if (rebootRequested) {
        FILE *rf = fopen(REBOOT_ORDER_FLAG, "w");
        if (rf != NULL) {
            fclose(rf);
        }
        sync();
        return EXIT_SUCCESS;
    }
    system_shutdown();
    return EXIT_SUCCESS;
}
