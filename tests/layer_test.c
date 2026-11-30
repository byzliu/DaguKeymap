#include "../src/main/c/layer.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>

int32_t extra_event_id(void) { static int id; return ++id; }
static int64_t clockTick;
static unsigned options = OPT_ALL;
static Output event(Layer *s, int action, int code, int scan, int meta) {
    KeyArgs k = {.id = extra_event_id(), .eventTime = ++clockTick, .deviceId = 5, .source = 0x101,
                 .action = action, .keyCode = code, .scanCode = scan, .metaState = meta};
    k.downTime = k.readTime = k.eventTime;
    Output out = {0};
    layer_key(s, &k, options, &out);
    assert(out.count <= 2);
    return out;
}

int main(void) {
    Layer s = {0};
    const int held = ALT | LEFT_ALT;
    Output win = event(&s, DOWN, 117, 125, 0x30000);
    assert(win.count == 1 && (win.keys[0].policyFlags & 0x08000000u));
    assert(event(&s, UP, 117, 125, 0).count == 1);
    assert(event(&s, DOWN, ALT_LEFT, 56, held).count == 0);
    for (int i = 0; i < 12; ++i) {
        int code = i == 9 ? 7 : i >= 10 ? 69 + i - 10 : 8 + i;
        for (int action = DOWN; action <= UP; ++action) {
            Output o = event(&s, action, code, 2 + i, held);
            assert(o.count == 1 && o.keys[0].keyCode == 131 + i && o.keys[0].metaState == 0);
            assert(o.keys[0].scanCode == (i < 10 ? 59 + i : 87 + i - 10));
            assert(o.keys[0].action == action && o.keys[0].deviceId == 5);
        }
    }
    assert(event(&s, UP, ALT_LEFT, 56, 0).count == 0);
    // Multiple held function keys, reverse release order, and independent right Alt/Shift.
    event(&s, DOWN, ALT_LEFT, 56, held);
    assert(event(&s, DOWN, 11, 5, held | 1).keys[0].metaState == 1);
    assert(event(&s, DOWN, 12, 6, held | RIGHT_ALT).keys[0].metaState == (ALT | RIGHT_ALT));
    assert(event(&s, UP, ALT_LEFT, 56, 0).count == 0);
    assert(event(&s, UP, 11, 5, 0).keys[0].keyCode == 134);
    assert(event(&s, UP, 12, 6, 0).keys[0].keyCode == 135);
    // A digit already held when Alt goes down must finish as the original digit.
    assert(event(&s, DOWN, 10, 4, 0).keys[0].keyCode == 10);
    event(&s, DOWN, ALT_LEFT, 56, held);
    assert(event(&s, UP, 10, 4, held).keys[0].keyCode == 10);
    Output tap = event(&s, UP, ALT_LEFT, 56, 0);
    assert(tap.count == 2 && tap.keys[0].action == DOWN && tap.keys[1].action == UP);
    assert(tap.keys[0].downTime == tap.keys[1].downTime);
    assert(event(&s, DOWN, 11, 5, ALT | RIGHT_ALT).keys[0].keyCode == 11);
    event(&s, UP, 11, 5, 0);
    // Alt+Tab before a layer key and subsequent normal Alt use in the same physical hold.
    event(&s, DOWN, ALT_LEFT, 56, held);
    Output tab = event(&s, DOWN, 61, 15, held);
    assert(tab.count == 2 && tab.keys[0].keyCode == ALT_LEFT && tab.keys[1].keyCode == 61);
    event(&s, UP, 61, 15, held);
    Output f4 = event(&s, DOWN, 11, 5, held);
    assert(f4.count == 2 && f4.keys[0].keyCode == ALT_LEFT && f4.keys[0].action == UP);
    assert(f4.keys[1].keyCode == 134 && f4.keys[1].metaState == 0);
    event(&s, UP, 11, 5, held);
    Output click = {0};
    layer_pointer(&s, ++clockTick, &click);
    assert(click.count == 1 && click.keys[0].keyCode == ALT_LEFT && click.keys[0].action == DOWN);
    assert(event(&s, UP, ALT_LEFT, 56, 0).count == 1);
    // Right then left, with right released first: preserve an overlapping physical chord.
    Output right = event(&s, DOWN, 58, 100, ALT | RIGHT_ALT);
    assert(right.count == 1 && right.keys[0].keyCode == 58 && right.keys[0].scanCode == 100);
    Output both = event(&s, DOWN, 57, 56, ALT | RIGHT_ALT | LEFT_ALT);
    assert(both.count == 1 && both.keys[0].keyCode == 57 && both.keys[0].metaState == (ALT | LEFT_ALT | RIGHT_ALT));
    assert(event(&s, UP, 58, 100, ALT | LEFT_ALT).keys[0].metaState == (ALT | LEFT_ALT));
    assert(event(&s, UP, 57, 56, 0).keys[0].metaState == 0);
    // Left down is revealed before right down, using the original left-only mask and timestamp.
    int64_t firstAt = clockTick + 1;
    assert(event(&s, DOWN, 57, 56, held).count == 0);
    both = event(&s, DOWN, 58, 100, ALT | RIGHT_ALT | LEFT_ALT);
    assert(both.count == 2 && both.keys[0].keyCode == 57 && both.keys[0].metaState == held);
    assert(both.keys[0].eventTime == firstAt && both.keys[1].keyCode == 58);
    assert(event(&s, UP, 57, 56, ALT | RIGHT_ALT).keys[0].metaState == (ALT | RIGHT_ALT));
    assert(event(&s, UP, 58, 100, 0).keys[0].metaState == 0);
    // Disabling the switches while a stroke is down finishes the same stroke.
    assert(event(&s, DOWN, 4, 1, 0).forceEscape);
    options = 0;
    Output escape = event(&s, UP, 4, 1, 0);
    assert(escape.forceEscape && escape.keys[0].keyCode == 111 && escape.keys[0].scanCode == 1);
    assert(!event(&s, DOWN, 4, 1, 0).forceEscape);
    assert(event(&s, UP, 4, 1, 0).keys[0].keyCode == 4);
    assert(event(&s, DOWN, ALT_LEFT, 56, held).count == 1);
    Output pointer = {0}; layer_pointer(&s, ++clockTick, &pointer); assert(pointer.count == 0);
    assert(event(&s, DOWN, 11, 5, held).keys[0].keyCode == 11);
    event(&s, UP, 11, 5, held);
    assert(event(&s, UP, ALT_LEFT, 56, 0).count == 1);
    options = OPT_ALL;
    event(&s, DOWN, ALT_LEFT, 56, held);
    assert(event(&s, DOWN, 11, 5, held).keys[0].keyCode == 134);
    options = 0;
    event(&s, UP, ALT_LEFT, 56, 0);
    assert(event(&s, UP, 11, 5, 0).keys[0].keyCode == 134);
    return 0;
}
