#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// NotifyKeyArgs on the supported arm64 Android 14 build.
typedef struct {
    int32_t id;
    int64_t eventTime;
    int32_t deviceId;
    uint32_t source;
    int32_t displayId;
    uint32_t policyFlags;
    int32_t action, flags, keyCode, scanCode, metaState;
    int64_t downTime, readTime;
} KeyArgs;

enum { DOWN = 0, UP = 1, ALT_LEFT = 57, ALT = 0x02, LEFT_ALT = 0x10, RIGHT_ALT = 0x20 };
enum { OPT_ENABLED = 1, OPT_WIN = 2, OPT_FUNCTION = 4, OPT_ESCAPE = 8,
       OPT_REPEAT = 16, OPT_DUAL_ALT = 32, OPT_ALL = 63 };
typedef struct {
    bool held, visible, used, previouslyVisible;
    bool capturedLeft, layerForHold, dualLeft, rightHeld, dualRight;
    bool escDown, mapEscape, winDown, mapWin;
    unsigned rowDown, mapped;
    int64_t visibleSince;
    KeyArgs originalAlt;
} Layer;

// A single physical event produces at most an Alt transition and the resulting key.
typedef struct { unsigned count; bool forceEscape; KeyArgs keys[2]; } Output;
void layer_key(Layer *layer, const KeyArgs *key, unsigned options, Output *out);
void layer_pointer(Layer *layer, int64_t time, Output *out);
int32_t extra_event_id(void);
