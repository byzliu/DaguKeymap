#include "mouse.h"

extern void *calloc(size_t, size_t);
extern void free(void *);

_Static_assert(offsetof(MotionPrefix, buttonState) == 0x30 && offsetof(MotionPrefix, pointerCount) == 0x3c, "motion header");
_Static_assert(sizeof(MouseCoords) == 0x88 && offsetof(MouseMotion, coords) == 0xc0, "PointerCoords layout");
_Static_assert(offsetof(MouseMotion, frames) == 0x960 && sizeof(MouseMotion) == 0x978, "NotifyMotionArgs layout");

typedef struct Mouse {
    int id, keyboardId;
    unsigned held, mapped, keyDown;
    struct Mouse *next;
} Mouse;
static Mouse *mice;

static Mouse **find_mouse(int id) {
    Mouse **link = &mice;
    while (*link && (*link)->id != id) link = &(*link)->next;
    return link;
}

void mouse_register(int id, int keyboardId, bool present) {
    Mouse **link = find_mouse(id);
    Mouse *mouse = *link;
    if (!present) {
        if (mouse) { *link = mouse->next; free(mouse); }
        return;
    }
    if (!mouse) {
        mouse = calloc(1, sizeof(*mouse));
        if (!mouse) return;
        mouse->id = id;
        *link = mouse;
    }
    mouse->keyboardId = keyboardId;
}

void mouse_reset(int id) {
    Mouse *mouse = *find_mouse(id);
    if (mouse) mouse->held = mouse->mapped = mouse->keyDown = 0;
}

bool mouse_source(uint32_t source) {
    return (source & 0x2002) == 0x2002 || (source & 0x20004) == 0x20004;
}

static void press(Mouse *mouse, unsigned side, unsigned flags, MousePlan *plan) {
    if (mouse->held & side) return;
    mouse->held |= side;
    if (flags & OPT_SIDE_NAVIGATION) {
        mouse->mapped |= side;
        plan->arrow = side == MOUSE_BACK ? 21 : 22;
        plan->keyboardId = mouse->keyboardId;
    }
}

static void release(Mouse *mouse, unsigned side) {
    mouse->held &= ~side;
    mouse->mapped &= ~side;
    mouse->keyDown &= ~side;
}

MousePlan mouse_key(const KeyArgs *key, unsigned flags) {
    MousePlan plan = {0};
    if (!mouse_source(key->source) || key->scanCode != 0 || (key->keyCode != 4 && key->keyCode != 125)
            || (key->action != DOWN && key->action != UP)) return plan;
    Mouse *mouse = *find_mouse(key->deviceId);
    if (!mouse) return plan;
    unsigned side = key->keyCode == 4 ? MOUSE_BACK : MOUSE_FORWARD;
    if (key->action == DOWN) {
        press(mouse, side, flags, &plan);
        mouse->keyDown |= side;
    }
    plan.consume = (mouse->mapped & side) != 0;
    if (key->action == UP) release(mouse, side);
    return plan;
}

MousePlan mouse_motion(const MotionPrefix *motion, unsigned flags) {
    MousePlan plan = {0};
    if (!mouse_source(motion->source)) return plan;
    Mouse *mouse = *find_mouse(motion->deviceId);
    if (!mouse) return plan;
    int action = motion->action & 255;
    unsigned side = (unsigned)motion->actionButton;
    bool edge = (side == MOUSE_BACK || side == MOUSE_FORWARD)
            && (action == BUTTON_PRESS || action == BUTTON_RELEASE);
    if (edge && action == BUTTON_PRESS) press(mouse, side, flags, &plan);
    plan.hideButtons = (unsigned)motion->buttonState & mouse->mapped;
    plan.reverseWheel = action == SCROLL && (flags & OPT_REVERSE_WHEEL) != 0;
    plan.consume = edge && (mouse->mapped & side) != 0;
    // CursorInputMapper emits key down before motion and key up after motion.
    // Relative/captured streams can also report motion without a companion key.
    if (edge && action == BUTTON_RELEASE && !(mouse->keyDown & side)) release(mouse, side);
    return plan;
}

void mouse_edit_motion(MouseMotion *motion, const MousePlan *plan) {
    motion->header.buttonState &= ~(int)plan->hideButtons;
    if (!plan->reverseWheel) return;
    // BitSet64 numbers axes from the MSB. AXIS_VSCROLL is axis 9.
    const uint64_t vertical = UINT64_C(1) << 54;
    for (unsigned i = 0; i < motion->header.pointerCount && i < 16; ++i) {
        MouseCoords *coords = &motion->coords[i];
        if (!(coords->bits & vertical)) continue;
        unsigned index = (unsigned)__builtin_popcountll(coords->bits & ~(vertical | (vertical - 1)));
        coords->values[index] = -coords->values[index];
    }
}

unsigned mouse_navigation(const KeyArgs *origin, const MousePlan *plan, KeyArgs keys[4]) {
    if (!plan->arrow) return 0;
    KeyArgs key = *origin;
    key.deviceId = plan->keyboardId;
    key.source = 0x101; // SOURCE_KEYBOARD
    key.flags = 8; // FLAG_FROM_SYSTEM, like InputReader's mouse navigation keys
    key.downTime = key.eventTime;
    key.action = DOWN;
    const int physicalMeta = key.metaState;
    bool ownAlt = !(physicalMeta & (ALT | LEFT_ALT | RIGHT_ALT));
    if (ownAlt) key.metaState |= ALT | LEFT_ALT;
    unsigned n = 0;
    if (ownAlt) {
        key.id = extra_event_id(); key.keyCode = ALT_LEFT; key.scanCode = 56;
        keys[n++] = key;
    }
    key.id = extra_event_id(); key.keyCode = plan->arrow; key.scanCode = plan->arrow == 21 ? 105 : 106;
    keys[n++] = key;
    key.id = extra_event_id(); key.action = UP;
    keys[n++] = key;
    if (ownAlt) {
        key.id = extra_event_id(); key.keyCode = ALT_LEFT; key.scanCode = 56;
        key.metaState = physicalMeta;
        keys[n++] = key;
    }
    return n;
}
