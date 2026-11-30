#pragma once
#include "layer.h"

enum { OPT_REVERSE_WHEEL = 64, OPT_SIDE_NAVIGATION = 128 };
enum { MOUSE_BACK = 8, MOUSE_FORWARD = 16, SCROLL = 8, BUTTON_PRESS = 11, BUTTON_RELEASE = 12 };

// Android 14 NotifyMotionArgs on the two build-ID checked arm64 libraries.
typedef struct {
    int32_t id;
    int64_t eventTime;
    int32_t deviceId;
    uint32_t source;
    int32_t displayId, policyFlags, action, actionButton, flags, metaState, buttonState;
    uint8_t classification;
    int32_t edgeFlags;
    uint32_t pointerCount;
} MotionPrefix;

typedef struct {
    uint64_t bits;
    float values[30];
    uint8_t resampled;
} MouseCoords;

typedef struct {
    MotionPrefix header;
    int32_t properties[16][2];
    MouseCoords coords[16];
    float xPrecision, yPrecision, cursorX, cursorY;
    int64_t downTime, readTime;
    void *frames[3];
} MouseMotion;

typedef struct {
    bool consume, reverseWheel;
    unsigned hideButtons;
    int arrow, keyboardId;
} MousePlan;

// Registry and button state are serialized by the bridge input lock.
void mouse_register(int id, int keyboardId, bool present);
void mouse_reset(int id);
MousePlan mouse_key(const KeyArgs *key, unsigned flags);
MousePlan mouse_motion(const MotionPrefix *motion, unsigned flags);
bool mouse_source(uint32_t source);
void mouse_edit_motion(MouseMotion *motion, const MousePlan *plan);
unsigned mouse_navigation(const KeyArgs *origin, const MousePlan *plan, KeyArgs keys[4]);
