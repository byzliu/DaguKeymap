#include "repeat.h"
#include <limits.h>

// The Zig build does not have an Android sysroot. These are the arm64 bionic ABIs.
typedef struct { int32_t storage[10]; } RepeatMutex;
typedef struct { long seconds, nanoseconds; } RepeatTime;
typedef struct { int fd; short events, returned; } RepeatPoll;
_Static_assert(sizeof(long) == 8 && sizeof(RepeatMutex) == 40 && sizeof(RepeatPoll) == 8,
               "arm64 bionic ABI");
extern int pthread_mutex_lock(RepeatMutex *);
extern int pthread_mutex_unlock(RepeatMutex *);
extern int clock_gettime(int, RepeatTime *);
extern int eventfd(unsigned, int);
extern int poll(RepeatPoll *, unsigned, int);
extern intptr_t read(int, void *, size_t);
extern intptr_t write(int, const void *, size_t);
extern int close(int);
extern int *__errno(void);

enum {
    MONOTONIC = 1, INTERRUPTED = 4, POLL_READABLE = 0x001,
    EVENT_NONBLOCK = 0x800, EVENT_CLOSE_ON_EXEC = 0x80000,
    MILLION = 1000000, DEFAULT_DELAY = 500, DEFAULT_INTERVAL = 50,
    MAX_SCAN_CODE = 0x2ff, DISABLE_NATIVE_REPEAT = 0x08000000,
    SHORTCUT_META = ALT | LEFT_ALT | RIGHT_ALT | 0x0000f00c | 0x00070000
};

typedef struct {
    uint64_t epoch;
    int64_t sentDownTime;
    int32_t keyCode, scanCode;
    bool logicalDown;
} HeldKey;

typedef struct {
    int scan;
    int64_t due;
    RepeatNotify notify;
    void *dispatcher;
    KeyArgs key;
} RepeatCandidate;

static RepeatMutex stateMutex, emitMutex;
static int32_t selectedKeyboard = -1;
static bool repeatEnabled;
static int delay = DEFAULT_DELAY, interval = DEFAULT_INTERVAL;
static int wakeFd = -1;
static bool workerRunning;
static uint64_t deviceEpoch = 1, cancellation;
static HeldKey heldKeys[MAX_SCAN_CODE + 1];
static RepeatCandidate candidate;

static int64_t now_ns(void) {
    RepeatTime time = {0};
    clock_gettime(MONOTONIC, &time);
    return time.seconds * 1000000000 + time.nanoseconds;
}

// Only called while stateMutex is held. The non-blocking FD cannot be closed concurrently.
static void wake_worker(void) {
    if (wakeFd < 0) return;
    const uint64_t one = 1;
    while (write(wakeFd, &one, sizeof(one)) < 0 && *__errno() == INTERRUPTED) {}
}

// Only called while stateMutex is held.
static bool cancel_candidate(void) {
    if (candidate.scan == 0) return false;
    candidate.scan = 0;
    __atomic_add_fetch(&cancellation, 1, __ATOMIC_RELEASE);
    return true;
}

void repeat_cancel(void) {
    pthread_mutex_lock(&stateMutex);
    if (cancel_candidate()) wake_worker();
    pthread_mutex_unlock(&stateMutex);
}

void repeat_configure(int32_t keyboardId, bool enabled, int delayMs, int intervalMs) {
    if (delayMs <= 0) delayMs = DEFAULT_DELAY;
    if (intervalMs <= 0) intervalMs = DEFAULT_INTERVAL;
    pthread_mutex_lock(&stateMutex);
    bool changed = selectedKeyboard != keyboardId || repeatEnabled != enabled ||
                   delay != delayMs || interval != intervalMs;
    if (changed && cancel_candidate()) wake_worker();
    if (selectedKeyboard != keyboardId) ++deviceEpoch;
    selectedKeyboard = keyboardId;
    repeatEnabled = enabled;
    delay = delayMs;
    interval = intervalMs;
    pthread_mutex_unlock(&stateMutex);
}

void repeat_reset(int32_t keyboardId) {
    pthread_mutex_lock(&stateMutex);
    bool selected = keyboardId >= 0 && keyboardId == selectedKeyboard;
    if (selected) {
        if (cancel_candidate()) wake_worker();
        ++deviceEpoch;
    }
    pthread_mutex_unlock(&stateMutex);
    if (selected) {
        // Finish an in-flight notification before the caller submits the device reset.
        pthread_mutex_lock(&emitMutex);
        pthread_mutex_unlock(&emitMutex);
    }
}

static bool is_shortcut_modifier(int code) {
    return code == ALT_LEFT || code == 58 || code == 63 || code == 113 || code == 114 ||
           code == 117 || code == 118 || code == 119;
}

static bool keeps_repeat(int code) {
    return code == 59 || code == 60 || code == 115 || code == 116 || code == 143; // Shift and lock keys
}

static bool is_repeatable(int code) {
    return (code >= 7 && code <= 22) ||   // Digits, star, pound and arrows
           (code >= 29 && code <= 56) ||  // Letters, comma and period
           code == 61 || code == 62 ||    // Tab and space
           (code >= 66 && code <= 77) ||  // Enter, backspace and punctuation
           code == 81 || code == 92 || code == 93 || code == 112 || code == 122 || code == 123 ||
           (code >= 144 && code <= 163);  // Numpad
}

static bool same_key(const HeldKey *held, const KeyArgs *key) {
    return held->epoch == deviceEpoch && held->keyCode == key->keyCode && held->scanCode == key->scanCode;
}

static void send_output(RepeatNotify notify, void *dispatcher, const Output *out) {
    for (unsigned i = 0; i < out->count; ++i) notify(dispatcher, &out->keys[i]);
}

void repeat_dispatch(RepeatNotify notify, void *dispatcher, const KeyArgs *physical, const Output *mapped) {
    int scan = physical->scanCode;
    if (scan <= 0 || scan > MAX_SCAN_CODE || (physical->action != DOWN && physical->action != UP)) {
        send_output(notify, dispatcher, mapped);
        return;
    }

    Output out = *mapped;
    bool changed = false, armed = false;
    pthread_mutex_lock(&emitMutex);
    pthread_mutex_lock(&stateMutex);
    if (physical->deviceId >= 0 && physical->deviceId == selectedKeyboard) {
        KeyArgs *key = out.count ? &out.keys[out.count - 1] : NULL;
        HeldKey *held = &heldKeys[scan];
        bool tracked = key && key->action == physical->action && same_key(held, key);
        bool shortcut = (physical->metaState & SHORTCUT_META) || is_shortcut_modifier(physical->keyCode);
        if (shortcut) changed = cancel_candidate();
        else if (candidate.scan != 0) candidate.key.metaState = physical->metaState;

        if (physical->action == UP) {
            if (candidate.scan == scan) changed = cancel_candidate() || changed;
            if (tracked) {
                if (held->logicalDown) {
                    key->downTime = held->sentDownTime;
                    if (key->eventTime < key->downTime) key->eventTime = key->downTime;
                    if (key->readTime < key->eventTime) key->readTime = key->eventTime;
                } else {
                    --out.count; // A canceled pulse already sent this key's logical up.
                }
            }
            held->epoch = 0;
        } else if (tracked) {
            // The physical scan stays held until its actual up, including hardware repeat makes.
            --out.count;
        } else if (repeatEnabled && workerRunning && key && key->action == DOWN && !shortcut &&
                   is_repeatable(key->keyCode) && !(key->metaState & SHORTCUT_META)) {
            key->policyFlags |= DISABLE_NATIVE_REPEAT;
            *held = (HeldKey){deviceEpoch, key->downTime, key->keyCode, key->scanCode, true};
            candidate = (RepeatCandidate){scan, 0, notify, dispatcher, *key};
            armed = true;
        } else if (!keeps_repeat(physical->keyCode)) {
            changed = cancel_candidate() || changed;
        }
    }
    if (changed) wake_worker();
    pthread_mutex_unlock(&stateMutex);
    send_output(notify, dispatcher, &out);
    if (armed) {
        int64_t now = now_ns();
        pthread_mutex_lock(&stateMutex);
        if (candidate.scan == scan) {
            // Arm after the initial down is sent. An intervening cancellation clears the scan.
            candidate.due = now + (int64_t)delay * MILLION;
            wake_worker();
        }
        pthread_mutex_unlock(&stateMutex);
    }
    pthread_mutex_unlock(&emitMutex);
}

static int deadline_timeout(void) {
    pthread_mutex_lock(&stateMutex);
    int64_t due = candidate.scan == 0 ? 0 : candidate.due;
    pthread_mutex_unlock(&stateMutex);
    if (!due) return -1;
    int64_t wait = due - now_ns();
    if (wait <= 0) return 0;
    int64_t ms = (wait + MILLION - 1) / MILLION;
    return ms < INT_MAX ? (int)ms : INT_MAX;
}

static bool is_current(uint64_t generation) {
    return __atomic_load_n(&cancellation, __ATOMIC_ACQUIRE) == generation;
}

static void emit_pulse(void) {
    pthread_mutex_lock(&emitMutex);
    int64_t now = now_ns();
    pthread_mutex_lock(&stateMutex);
    if (candidate.scan == 0 || candidate.due == 0 || now < candidate.due) {
        pthread_mutex_unlock(&stateMutex);
        pthread_mutex_unlock(&emitMutex);
        return;
    }

    const RepeatCandidate pulse = candidate;
    const uint64_t epoch = deviceEpoch;
    const uint64_t generation = __atomic_load_n(&cancellation, __ATOMIC_RELAXED);
    KeyArgs transition = pulse.key;
    transition.downTime = heldKeys[pulse.scan].sentDownTime;
    candidate.due += (int64_t)interval * MILLION;
    if (candidate.due <= now) candidate.due = now + (int64_t)interval * MILLION;
    pthread_mutex_unlock(&stateMutex);

    transition.action = UP;
    transition.id = extra_event_id();
    transition.eventTime = transition.readTime = now;
    if (is_current(generation)) {
        pulse.notify(pulse.dispatcher, &transition);
        transition.action = DOWN;
        transition.id = extra_event_id();
        transition.downTime = now;
        bool down = is_current(generation);
        if (down) pulse.notify(pulse.dispatcher, &transition);

        pthread_mutex_lock(&stateMutex);
        HeldKey *held = &heldKeys[pulse.scan];
        if (held->epoch == epoch && epoch == deviceEpoch) {
            held->logicalDown = down;
            if (down) held->sentDownTime = now;
        }
        pthread_mutex_unlock(&stateMutex);
    }
    pthread_mutex_unlock(&emitMutex);
}

void repeat_run(void) {
    pthread_mutex_lock(&stateMutex);
    int fd = wakeFd;
    if (fd < 0 || workerRunning) {
        pthread_mutex_unlock(&stateMutex);
        return;
    }
    workerRunning = true;
    pthread_mutex_unlock(&stateMutex);

    RepeatPoll wait = {fd, POLL_READABLE, 0};
    for (;;) {
        int result = poll(&wait, 1, deadline_timeout());
        if (result == 0) {
            emit_pulse();
        } else if (result > 0 && (wait.returned & POLL_READABLE)) {
            uint64_t counter;
            read(wait.fd, &counter, sizeof(counter));
        } else if (result > 0 || *__errno() != INTERRUPTED) {
            break;
        }
    }

    pthread_mutex_lock(&stateMutex);
    cancel_candidate();
    wakeFd = -1;
    workerRunning = false;
    close(fd);
    pthread_mutex_unlock(&stateMutex);
}

bool repeat_initialize(void) {
    pthread_mutex_lock(&stateMutex);
    if (wakeFd < 0) wakeFd = eventfd(0, EVENT_NONBLOCK | EVENT_CLOSE_ON_EXEC);
    bool ready = wakeFd >= 0;
    pthread_mutex_unlock(&stateMutex);
    return ready;
}
