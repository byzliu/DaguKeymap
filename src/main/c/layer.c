#include "layer.h"

static int without_left_alt(int meta) {
    meta &= ~LEFT_ALT;
    return (meta & RIGHT_ALT) ? meta : meta & ~ALT;
}

static void expose_alt(Layer *s, int64_t time, int meta, Output *out) {
    if (!s->held || s->visible) return;
    KeyArgs alt = s->originalAlt;
    if (s->previouslyVisible) {
        alt.id = extra_event_id();
        alt.downTime = alt.eventTime = alt.readTime = time;
        alt.metaState = meta | ALT | LEFT_ALT;
    } else if (time - alt.eventTime > 5000000000LL) {
        // A genuinely held modifier can outlive InputDispatcher's stale-event limit.
        // Keep its physical downTime and only refresh the queued event timestamp.
        alt.eventTime = alt.readTime = time;
    }
    s->visibleSince = alt.downTime;
    s->previouslyVisible = s->visible = true;
    out->keys[out->count++] = alt;
}

static void hide_alt(Layer *s, const KeyArgs *trigger, Output *out) {
    if (!s->visible) return;
    KeyArgs alt = s->originalAlt;
    alt.id = extra_event_id();
    alt.action = UP;
    alt.eventTime = trigger->eventTime;
    alt.readTime = trigger->readTime;
    alt.downTime = s->visibleSince;
    alt.metaState = without_left_alt(trigger->metaState);
    s->visible = false;
    out->keys[out->count++] = alt;
}

void layer_pointer(Layer *s, int64_t time, Output *out) {
    if (s->capturedLeft) expose_alt(s, time, s->originalAlt.metaState, out);
}

void layer_key(Layer *s, const KeyArgs *input, unsigned options, Output *out) {
    KeyArgs key = *input;
    const bool down = key.action == DOWN;
    if (!(options & OPT_ENABLED)) options = 0;
    if (key.scanCode == 1) {
        if (down && !s->escDown) s->mapEscape = (options & OPT_ESCAPE) != 0;
        s->escDown = down;
        if (s->mapEscape) {
            key.keyCode = 111;
            out->forceEscape = true;
        }
        if (!down) s->mapEscape = false;
    }
    // A held Windows modifier has exactly one make and one break. HyperOS cancels
    // Meta on its first synthesized repeat (about 300 ms) unless repeat is disabled.
    if (key.scanCode == 125 && key.keyCode == 117) {
        if (down && !s->winDown) s->mapWin = (options & OPT_WIN) != 0;
        s->winDown = down;
        if (s->mapWin) key.policyFlags |= 0x08000000u;
        if (!down) s->mapWin = false;
    }
    if (key.scanCode == 56) {
        bool firstLeft = down && !s->held;
        if (firstLeft) {
            s->held = true;
            s->layerForHold = (options & OPT_FUNCTION) != 0;
            s->dualLeft = (options & OPT_DUAL_ALT) != 0;
            s->capturedLeft = s->layerForHold || s->dualLeft;
            s->used = s->visible = s->previouslyVisible = false;
        }
        if (s->held && s->capturedLeft) {
            if (s->dualLeft) {
                key.keyCode = ALT_LEFT;
                key.policyFlags |= 0x08000000u;
                if (down) key.metaState |= ALT | LEFT_ALT;
                else key.metaState = without_left_alt(key.metaState);
                if (s->rightHeld) key.metaState |= ALT | RIGHT_ALT;
            }
            if (down) {
                if (firstLeft) s->originalAlt = key;
                if (!s->layerForHold || (s->dualLeft && s->rightHeld)) {
                    expose_alt(s, key.eventTime, key.metaState, out);
                }
                return;
            }
            if (!s->used) expose_alt(s, key.eventTime, key.metaState, out);
            key.downTime = s->visibleSince;
            if (s->visible) out->keys[out->count++] = key;
        } else {
            out->keys[out->count++] = key;
        }
        if (!down) {
            s->held = s->visible = s->capturedLeft = s->layerForHold = s->dualLeft = false;
        }
        return;
    }
    if (key.scanCode == 100) {
        if (down && !s->rightHeld) s->dualRight = (options & OPT_DUAL_ALT) != 0;
        if (s->capturedLeft && down) expose_alt(s, key.eventTime, key.metaState, out);
        s->rightHeld = down;
        if (s->dualRight) {
            key.keyCode = 58;
            key.policyFlags |= 0x08000000u;
            if (down) key.metaState |= ALT | RIGHT_ALT;
            else {
                key.metaState &= ~RIGHT_ALT;
                if (!(key.metaState & LEFT_ALT)) key.metaState &= ~ALT;
            }
            if (s->held && (!s->capturedLeft || s->visible)) key.metaState |= ALT | LEFT_ALT;
        }
        if (!down) s->dualRight = false;
        if (s->capturedLeft && !s->visible) key.metaState = without_left_alt(key.metaState);
        out->keys[out->count++] = key;
        return;
    }

    if (key.scanCode >= 2 && key.scanCode <= 13) {
        unsigned index = (unsigned)(key.scanCode - 2);
        unsigned bit = 1u << index;
        bool firstDown = key.action == DOWN && !(s->rowDown & bit);
        if (firstDown && s->held && s->layerForHold) s->mapped |= bit;
        bool isFunction = (s->mapped & bit) != 0;
        if (key.action == DOWN) {
            s->rowDown |= bit;
        } else {
            s->rowDown &= ~bit;
            s->mapped &= ~bit;
        }
        if (isFunction) {
            if (s->held) s->used = true;
            hide_alt(s, &key, out);
            key.metaState = without_left_alt(key.metaState);
            key.keyCode = 131 + (int)index;
            key.scanCode = index < 10 ? 59 + (int)index : 87 + (int)index - 10;
            out->keys[out->count++] = key;
            return;
        }
    }
    if (s->capturedLeft && down) expose_alt(s, key.eventTime, key.metaState, out);
    if (s->capturedLeft && !s->visible) key.metaState = without_left_alt(key.metaState);
    out->keys[out->count++] = key;
}
