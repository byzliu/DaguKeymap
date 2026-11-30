#pragma once
#include "layer.h"

typedef void (*RepeatNotify)(void *dispatcher, const KeyArgs *key);

// A dedicated Java thread runs the loop so native dispatch can call Java policy.
bool repeat_initialize(void);
void repeat_run(void);
void repeat_configure(int32_t keyboardId, bool enabled, int delayMs, int intervalMs);
void repeat_cancel(void);
// Called by the InputReader reset path, outside focus and mapping locks.
void repeat_reset(int32_t keyboardId);

// Called for the selected keyboard after mapping, including an empty output.
// The caller must not hold the mapping state lock or invoke this from a focus callback.
void repeat_dispatch(RepeatNotify notify, void *dispatcher, const KeyArgs *physical, const Output *mapped);
