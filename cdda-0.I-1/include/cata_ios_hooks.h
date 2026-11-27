#pragma once
#include <memory>
#include <string>
#include <unistd.h>
class input_context;
struct input_event;
struct SDL_Window;
struct cata_ios_exit { int status; };
[[noreturn]] inline void cata_ios_terminate(int status) { throw cata_ios_exit{status}; }
void cata_ios_clear_json_caches();
void cata_ios_reset_options();
void cata_ios_reset_ui();
void cata_ios_reset_translations();
void cata_ios_window(SDL_Window *window);
bool cata_ios_take_input(input_event &event);
void cata_ios_forward_input(const input_event &event, SDL_Window *window);
void cata_ios_learn_action(int action);
void cata_ios_learn_inventory(int key, const std::string &label);
void cata_ios_observe_input(const input_event &event);
void cata_ios_checkpoint();
class cata_ios_input_scope {
    input_context *previous;
public:
    explicit cata_ios_input_scope(input_context &context);
    ~cata_ios_input_scope();
};
