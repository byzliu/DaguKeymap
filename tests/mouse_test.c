#include <assert.h>
#include "../src/main/c/mouse.h"

int32_t extra_event_id(void) { static int32_t next; return ++next; }

int main(void) {
    const unsigned options = OPT_REVERSE_WHEEL | OPT_SIDE_NAVIGATION;
    mouse_register(15, 15, true);
    KeyArgs key = {.deviceId=15, .source=0x2002, .keyCode=4, .eventTime=123, .action=DOWN};
    MousePlan back = mouse_key(&key, options);
    assert(back.consume && back.arrow == 21);
    KeyArgs keys[4];
    assert(mouse_navigation(&key, &back, keys) == 4);
    assert(keys[0].keyCode == ALT_LEFT && keys[0].action == DOWN);
    assert(keys[1].scanCode == 105 && keys[1].action == DOWN && keys[1].metaState == (ALT | LEFT_ALT));
    assert(keys[2].keyCode == 21 && keys[2].action == UP);
    assert(keys[3].keyCode == ALT_LEFT && keys[3].action == UP && keys[3].metaState == 0);
    for (unsigned i=0; i<4; ++i) {
        assert(keys[i].deviceId == 15 && keys[i].source == 0x101 && keys[i].downTime == 123);
        if (i) assert(keys[i-1].id != keys[i].id);
    }
    MotionPrefix motion = {.deviceId=15, .source=0x2002, .action=BUTTON_PRESS,
                           .actionButton=MOUSE_BACK, .buttonState=MOUSE_BACK|1};
    MousePlan paired = mouse_motion(&motion, options);
    assert(paired.consume && !paired.arrow && paired.hideButtons == MOUSE_BACK);
    motion.action = 2;
    paired = mouse_motion(&motion, 0);
    assert(!paired.consume && paired.hideButtons == MOUSE_BACK);
    motion.action = BUTTON_RELEASE;
    assert(mouse_motion(&motion, 0).consume);
    key.action = UP;
    assert(mouse_key(&key, 0).consume);

    key.action = DOWN; key.keyCode = 125;
    assert(!mouse_key(&key, 0).consume);
    motion.action = BUTTON_PRESS; motion.actionButton = MOUSE_FORWARD;
    assert(!mouse_motion(&motion, options).consume); // Enabled halfway through a native click
    motion.action = BUTTON_RELEASE;
    assert(!mouse_motion(&motion, options).consume);
    key.action = UP;
    assert(!mouse_key(&key, options).consume);

    motion.source=0x20004; motion.action=BUTTON_PRESS;
    MousePlan forward = mouse_motion(&motion, options); // Captured motion without a key edge
    assert(forward.arrow == 22 && forward.consume);
    key.metaState = ALT | RIGHT_ALT;
    assert(mouse_navigation(&key, &forward, keys) == 2 && keys[0].scanCode == 106);
    assert(keys[0].metaState == key.metaState && keys[1].action == UP);
    motion.action=BUTTON_RELEASE;
    assert(mouse_motion(&motion, 0).consume);
    motion.action=BUTTON_PRESS;
    assert(mouse_motion(&motion, options).arrow == 22);
    mouse_reset(15);
    assert(mouse_motion(&motion, options).arrow == 22);

    MouseMotion scroll = {0};
    scroll.header=(MotionPrefix){.source=0x20004, .deviceId=15, .action=SCROLL, .pointerCount=1, .buttonState=17};
    MouseCoords *coords=&scroll.coords[0];
    coords->bits=(UINT64_C(1)<<63)|(UINT64_C(1)<<54)|(UINT64_C(1)<<53);
    coords->values[0]=320; coords->values[1]=0.25f; coords->values[2]=-1.5f;
    MousePlan wheel=mouse_motion(&scroll.header, options);
    assert(wheel.reverseWheel);
    mouse_edit_motion(&scroll,&wheel);
    assert(scroll.header.buttonState==1 && coords->values[0]==320 && coords->values[1]==-0.25f && coords->values[2]==-1.5f);
    assert(!mouse_motion(&scroll.header, 0).reverseWheel);
    scroll.header.deviceId=7;
    assert(!mouse_motion(&scroll.header, options).reverseWheel);
    mouse_register(15,0,false);
    scroll.header.deviceId=15;
    assert(!mouse_motion(&scroll.header, options).reverseWheel);
    return 0;
}
