#pragma once
#include <string>
auto cbn_ios_shader_path() -> std::string;
class input_context;
struct input_event;
struct SDL_Window;
struct cbn_ios_exit { int status; };
[[noreturn]] inline auto cbn_ios_terminate(int status) -> void { throw cbn_ios_exit{status}; }
auto cbn_ios_window(SDL_Window *window) -> void;
auto cbn_ios_pixel_density() -> float;
auto cbn_ios_take_input(input_event &event) -> void;
class cbn_ios_input_scope {
    input_context *previous;
public:
    explicit cbn_ios_input_scope(input_context &context);
    ~cbn_ios_input_scope();
};
