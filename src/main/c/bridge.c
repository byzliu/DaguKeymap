#include "layer.h"
#include "repeat.h"
#include "mouse.h"

#define PUBLIC __attribute__((visibility("default")))
_Static_assert(sizeof(void *) == 8 && sizeof(KeyArgs) == 72, "arm64 API 34 only");
_Static_assert(offsetof(KeyArgs, metaState) == 48 && offsetof(KeyArgs, downTime) == 56, "KeyArgs layout");

// Stable arm64 prefixes of dl_phdr_info / Elf64_Phdr, and Android 14 NotifyMotionArgs.
typedef struct {
    uint32_t type, flags;
    uint64_t offset, vaddr, paddr, filesz, memsz, align;
} ProgramHeader;
typedef struct {
    uintptr_t base;
    const char *name;
    const ProgramHeader *headers;
    uint16_t count;
} Library;
typedef struct { uint32_t nameSize, descriptorSize, type; } Note;
typedef struct { int32_t id; int64_t eventTime; int32_t deviceId; } ResetArgs;
_Static_assert(offsetof(MotionPrefix, buttonState) == 48, "NotifyMotionArgs layout");

extern int dl_iterate_phdr(int (*callback)(const Library *, size_t, void *), void *data);
extern int strcmp(const char *, const char *);
extern int memcmp(const void *, const void *, size_t);
extern char *strrchr(const char *, int);
extern uint32_t arc4random(void);
extern int pthread_key_create(int *, void (*)(void *));
extern void *pthread_getspecific(int);
extern int pthread_setspecific(int, const void *);
typedef struct {
    uint32_t version;
    int (*hook)(void *, void *, void **);
    int (*unhook)(void *);
} NativeApi;
static const NativeApi *api;
static void (*send_key)(void *, const KeyArgs *);
static void (*send_motion)(void *, const MotionPrefix *);
static void (*device_reset)(void *, const ResetArgs *);
static void (*accelerate)(void *, int, int, int *, int *);
static void (*copy_motion)(MouseMotion *, const MotionPrefix *);
static void (*destroy_motion)(void *, MouseMotion *);
static int target = -1;
static unsigned activeFlags;
static int escapeContext;
static bool ready;
static unsigned char stateLock;
static Layer state;
static const uint8_t buildId[16] = {
    0xca,0xb4,0x90,0x27,0x59,0xb3,0xa5,0x22,0x62,0x9f,0x43,0x54,0x78,0xe3,0x48,0xb7
};
static const uint8_t motionBuildId[16] = {
    0x5b,0xd0,0x72,0x75,0x4e,0x91,0xc0,0x2c,0x1a,0x94,0xec,0xf7,0x3f,0x25,0xbb,0xb9
};

int32_t extra_event_id(void) { return (int32_t)(arc4random() & 0x3fffffff); }

static void lock_state(void) {
    while (__atomic_test_and_set(&stateLock, __ATOMIC_ACQUIRE)) __asm__ volatile("yield");
}
static void unlock_state(void) { __atomic_clear(&stateLock, __ATOMIC_RELEASE); }
static int current_target(void) { return __atomic_load_n(&target, __ATOMIC_ACQUIRE); }
static void emit(void *dispatcher, const Output *out) {
    for (unsigned i = 0; i < out->count; ++i) send_key(dispatcher, &out->keys[i]);
}

static void navigate(void *dispatcher, KeyArgs origin, const MousePlan *plan) {
    if (!plan->arrow) return;
    Output pending = {0};
    lock_state();
    layer_pointer(&state, origin.eventTime, &pending);
    if (state.visible) origin.metaState |= ALT | LEFT_ALT;
    unlock_state();
    emit(dispatcher, &pending);
    KeyArgs keys[4];
    unsigned count = mouse_navigation(&origin, plan, keys);
    for (unsigned i = 0; i < count; ++i) send_key(dispatcher, &keys[i]);
}

static void handle_key(void *dispatcher, const KeyArgs *key) {
    if (mouse_source(key->source) && (key->keyCode == 4 || key->keyCode == 125)) {
        lock_state();
        MousePlan plan = mouse_key(key, __atomic_load_n(&activeFlags, __ATOMIC_RELAXED));
        unlock_state();
        navigate(dispatcher, *key, &plan);
        if (plan.consume) return;
    }
    if (current_target() != key->deviceId || key->deviceId < 0 ||
        (key->source & 0x101) != 0x101 || (key->action != DOWN && key->action != UP)) {
        send_key(dispatcher, key);
        return;
    }
    Output out = {0};
    lock_state();
    if (current_target() == key->deviceId) layer_key(&state, key, __atomic_load_n(&activeFlags, __ATOMIC_RELAXED), &out);
    else out.keys[out.count++] = *key;
    unlock_state();
    // Only this physical scan 1, for the synchronous call into the OEM accelerator.
    void *previous = 0;
    if (out.forceEscape) {
        previous = pthread_getspecific(escapeContext);
        pthread_setspecific(escapeContext, (void *)1);
    }
    repeat_dispatch(send_key, dispatcher, key, &out);
    if (out.forceEscape) pthread_setspecific(escapeContext, previous);
}

static void handle_motion(void *dispatcher, const MotionPrefix *motion) {
    int action = motion->action & 255;
    // Mouse clicks, scrolls and drags commit a real Alt. Passive hover never commits it.
    if (current_target() >= 0 && (motion->source & 0x2002) == 0x2002 &&
        (action == 0 || action == 8 || action == 11 || (action == 2 && motion->buttonState))) {
        Output out = {0};
        lock_state();
        layer_pointer(&state, motion->eventTime, &out);
        unlock_state();
        emit(dispatcher, &out);
    }
    if (!mouse_source(motion->source) || !copy_motion) {
        send_motion(dispatcher, motion);
        return;
    }
    lock_state();
    MousePlan plan = mouse_motion(motion, __atomic_load_n(&activeFlags, __ATOMIC_RELAXED));
    unlock_state();
    if (plan.arrow) {
        KeyArgs origin = {.eventTime=motion->eventTime, .readTime=motion->eventTime, .displayId=motion->displayId,
                          .policyFlags=(uint32_t)motion->policyFlags, .metaState=motion->metaState};
        navigate(dispatcher, origin, &plan);
    }
    if (plan.consume) return;
    if (!plan.hideButtons && !plan.reverseWheel) {
        send_motion(dispatcher, motion);
        return;
    }
    MouseMotion edited;
    copy_motion(&edited, motion);
    mouse_edit_motion(&edited, &plan);
    send_motion(dispatcher, &edited.header);
    destroy_motion(0, &edited);
}

static void handle_reset(void *dispatcher, const ResetArgs *args) {
    repeat_reset(args->deviceId);
    lock_state();
    mouse_reset(args->deviceId);
    if (args->deviceId == current_target()) state = (Layer){0};
    unlock_state();
    device_reset(dispatcher, args);
}

static void handle_accelerate(void *dispatcher, int id, int action, int *code, int *meta) {
    if (id >= 0 && id == current_target() && *code == 111 && pthread_getspecific(escapeContext)) return;
    // Preserve the real Win+Backspace, Win+grave and Win+Left events for foreground clients.
    unsigned flags = __atomic_load_n(&activeFlags, __ATOMIC_ACQUIRE);
    if ((flags & (OPT_ENABLED | OPT_WIN)) == (OPT_ENABLED | OPT_WIN) &&
        id >= 0 && id == current_target() && action == DOWN && (*meta & 0x20000) &&
        (*code == 67 || *code == 68 || *code == 21)) return;
    accelerate(dispatcher, id, action, code, meta);
}

typedef struct { const char *name; const uint8_t *id; uintptr_t base; } Lookup;
static int find_input_library(const Library *lib, size_t size, void *result) {
    (void)size;
    if (!lib->name) return 0;
    Lookup *lookup = result;
    const char *leaf = strrchr(lib->name, '/');
    if (strcmp(leaf ? leaf + 1 : lib->name, lookup->name) != 0) return 0;
    for (unsigned i = 0; i < lib->count; ++i) {
        const ProgramHeader *p = &lib->headers[i];
        if (p->type != 4) continue; // PT_NOTE
        const uint8_t *pos = (const uint8_t *)(lib->base + p->vaddr);
        const uint8_t *end = pos + p->memsz;
        while ((size_t)(end - pos) >= sizeof(Note)) {
            const Note *n = (const Note *)pos;
            size_t nameLength = ((size_t)n->nameSize + 3) & ~(size_t)3;
            size_t descLength = ((size_t)n->descriptorSize + 3) & ~(size_t)3;
            pos += sizeof(Note);
            if (nameLength + descLength > (size_t)(end - pos)) break;
            if (n->type == 3 && n->nameSize == 4 && n->descriptorSize == sizeof(buildId) &&
                memcmp(pos, "GNU", 4) == 0 && memcmp(pos + nameLength, lookup->id, sizeof(buildId)) == 0) {
                lookup->base = lib->base;
                return 1;
            }
            pos += nameLength + descLength;
        }
    }
    return 1;
}

typedef void (*LibraryCallback)(const char *, void *);
PUBLIC LibraryCallback native_init(const NativeApi *entries) { api = entries; return 0; }

// JNI uses pointers for JNIEnv* and jclass and 32-bit integers for jint on arm64.
PUBLIC int Java_dev_dagu_keymap_Module_startNative(void *env, void *cls) {
    (void)env; (void)cls;
    if (ready) return 0;
    if (!api || api->version < 1 || !api->hook || !api->unhook) return 1;
    Lookup input = {"libinputflinger.so", buildId, 0};
    dl_iterate_phdr(find_input_library, &input);
    uintptr_t base = input.base;
    if (!base) return 2;
    Lookup motion = {"libinputflinger_base.so", motionBuildId, 0};
    dl_iterate_phdr(find_input_library, &motion);
    if (motion.base) {
        // The copy constructor owns its video frames. Use the matching motion destructor
        // visitor from QueuedInputListener's variant table for this exact system build.
        copy_motion = (void *)(motion.base + 0xb2a8);
        destroy_motion = (void *)(motion.base + 0x80c0);
    }
    if (pthread_key_create(&escapeContext, 0) != 0) return 7;
    if (!repeat_initialize()) return 8;
    // Verified exported function offsets for this exact GNU build ID.
    struct { uintptr_t offset; void *replacement; void **backup; } hooks[] = {
        {0xb4afc, (void *)handle_motion, (void **)&send_motion},
        {0xb67ac, (void *)handle_reset, (void **)&device_reset},
        {0xb413c, (void *)handle_accelerate, (void **)&accelerate},
        {0xb4360, (void *)handle_key, (void **)&send_key}
    };
    for (unsigned i = 0; i < sizeof(hooks) / sizeof(hooks[0]); ++i) {
        if (api->hook((void *)(base + hooks[i].offset), hooks[i].replacement, hooks[i].backup) != 0) {
            int error = 3 + (int)i;
            while (i > 0) api->unhook((void *)(base + hooks[--i].offset));
            return error;
        }
    }
    ready = true;
    return 0;
}

PUBLIC void Java_dev_dagu_keymap_Module_configureNative(void *env, void *cls, int id, int flags,
                                                        int delayMs, int intervalMs, unsigned char unlocked) {
    (void)env; (void)cls;
    lock_state();
    if (id != current_target()) {
        state = (Layer){0};
        __atomic_store_n(&target, id, __ATOMIC_RELEASE);
    }
    unsigned enabled = unlocked ? (unsigned)flags : (unsigned)flags & ~OPT_SIDE_NAVIGATION;
    unsigned previousFlags = __atomic_exchange_n(&activeFlags, enabled, __ATOMIC_ACQ_REL);
    unlock_state();
    if ((previousFlags ^ enabled) & OPT_ALL) repeat_cancel();
    bool repeat = unlocked && (flags & (OPT_ENABLED | OPT_REPEAT)) == (OPT_ENABLED | OPT_REPEAT);
    repeat_configure(id, repeat, delayMs, intervalMs);
}

PUBLIC unsigned char Java_dev_dagu_keymap_Module_mouseCompatible(void *env, void *cls) {
    (void)env; (void)cls;
    return copy_motion != 0;
}

PUBLIC void Java_dev_dagu_keymap_Module_setMouseDevice(void *env, void *cls, int id, int keys, unsigned char present) {
    (void)env; (void)cls;
    lock_state();
    if (copy_motion) mouse_register(id, keys, present != 0);
    unlock_state();
}

PUBLIC void Java_dev_dagu_keymap_Module_cancelRepeats(void *env, void *cls) {
    (void)env; (void)cls;
    repeat_cancel();
}

PUBLIC void Java_dev_dagu_keymap_Module_runRepeats(void *env, void *cls) {
    (void)env; (void)cls;
    // NativeInputManager invokes Java window policy on this already attached Java thread.
    repeat_run();
}
