#ifndef CATAZOO_ENGINE_H
#define CATAZOO_ENGINE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* ABI 1: UTF-8, borrowed callback payload valid only during callback.
 * All functions and callbacks run on the iOS main thread. No C++ types cross ABI.
 * Sequential sessions supported; nested runs rejected. -5 means teardown failed. */
typedef void (*CZEventCallback)(int32_t event, const char *payload, void *native_window);
const char *cz_engine_build_id(void);
uint32_t cz_engine_abi(void);
int32_t cz_engine_run(const char *resources, const char *userdata, CZEventCallback callback);
int32_t cz_engine_action(uint64_t generation, const char *action);
int32_t cz_engine_key(uint64_t generation, int32_t key);
int32_t cz_engine_text(uint64_t generation, const char *utf8);
/* Additive ABI 1 entry point: type 0=character, 1=SDL keycode, 2=gamepad;
 * modifier mask: Shift=1, Ctrl=2, Alt=4. Event 4 learns a shortcut; 5 checkpoints. */
int32_t cz_engine_input(uint64_t generation, int32_t type, int32_t key, uint32_t modifiers);
void cz_engine_cancel_input(void);
void cz_engine_set_audio_active(int32_t active);
#ifdef __cplusplus
}
#endif
#endif
