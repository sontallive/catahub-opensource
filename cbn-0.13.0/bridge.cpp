#pragma GCC visibility push(default)
#include "CataZooEngine.h"
#include "cbn_ios_hooks.h"
#include "cbn_ios_session.h"
#if __has_include("map/submap_load_manager.h")
#include "map/submap_load_manager.h"
#include "map/mapbuffer.h"
#include "map/mapbuffer_registry.h"
#else
#include "submap_load_manager.h"
#include "mapbuffer.h"
#include "mapbuffer_registry.h"
#endif
#include "overmapbuffer.h"
#include "overmapbuffer_registry.h"
#include "cbn_build.h"
#include "input.h"
#include "json.h"
#include "catacharset.h"
#include "cursesdef.h"
#include "sdlsound.h"
#include "game.h"
#include "options.h"
#include "worldfactory.h"
#include "init.h"
#include "debug.h"
#if __has_include("compute/gpu_platform.h")
#include "compute/gpu_platform.h"
#define CZ_HAS_GPU 1
#endif
#include <SDL3_ttf/SDL_ttf.h>
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <array>
#include <cstring>
#include <deque>
#include <dlfcn.h>
#include <stdexcept>
#include <sstream>
#include <string>
#include <unistd.h>

auto cbn_ios_main(int argc, char **argv) -> int;
auto cbn_ios_audio_active(bool enabled) -> void;
namespace {
auto callback = CZEventCallback{nullptr};
auto active = static_cast<input_context *>(nullptr);
auto generation = uint64_t{0};
auto pending = std::deque<input_event>{};
auto running = false;
auto poisoned = false;
auto pending_window = static_cast<SDL_Window *>(nullptr);

auto publish() -> void {
    ++generation;
    if (!callback) return;
    // SDL creates its rendering view after SDL_CreateWindow. Publish the native
    // window only once input begins, so host overlays stay above that view.
    if (pending_window) {
        const auto properties = SDL_GetWindowProperties(pending_window);
        const auto native = SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr);
        if (native) { pending_window = nullptr; callback(1, "", native); }
    }
    auto stream = std::ostringstream{};
    auto json = JsonOut{stream};
    json.start_object();
    json.member("generation", generation);
    const auto category = active ? active->get_category() : std::string{};
    json.member("category", category);
    json.member("diagonal", active && active->is_action_registered("LEFTUP"));
    json.member("textInput", category == "STRING_INPUT" || category == "STRING_EDITOR");
    json.member("textEntry", active && active->allow_text_entry);
    json.member("actions"); json.start_array();
    if (active) for (const auto &action : active->get_registered_actions()) {
        for (const auto &event : inp_mngr.get_input_for_action(action, category)) {
            if (event.type != input_event_t::keyboard || event.sequence.size() != 1) continue;
            json.start_object();
            json.member("id", action); json.member("action", action);
            json.member("label", active->get_action_name(action));
            json.member("key", inp_mngr.get_keyname(event.get_first_input(), event.type));
            json.member("event"); json.start_object();
            json.member("type", "char"); json.member("key", event.get_first_input());
            json.member("modifiers"); json.start_array(); json.end_array();
            json.end_object(); json.end_object();
            break;
        }
    }
    json.end_array();
    json.member("manualKeys"); json.start_array();
    if (active) for (const auto &key : active->get_registered_manual_keys()) {
        json.start_object();
        json.member("id", "manual:" + std::to_string(key.key)); json.member("action", "");
        json.member("label", key.text); json.member("key", inp_mngr.get_keyname(key.key, input_event_t::keyboard));
        json.member("event"); json.start_object(); json.member("type", "char"); json.member("key", key.key);
        json.member("modifiers"); json.start_array(); json.end_array(); json.end_object(); json.end_object();
    }
    json.end_array();
    const auto special = std::array<std::pair<const char *, int>, 13>{{
        {"UP", KEY_UP}, {"DOWN", KEY_DOWN}, {"LEFT", KEY_LEFT}, {"RIGHT", KEY_RIGHT},
        {"CONFIRM", '\n'}, {"QUIT", KEY_ESCAPE}, {"TAB", '\t'}, {"BACKTAB", KEY_BTAB},
        {"BACKSPACE", KEY_BACKSPACE}, {"DELETE", KEY_DC}, {"PAGE_UP", KEY_PPAGE},
        {"PAGE_DOWN", KEY_NPAGE}, {"HOME", KEY_HOME}
    }};
    const auto write_key = [&](const char *name, int key) {
        json.start_object(); json.member("id", std::string("navigation:") + name);
        json.member("action", name); json.member("label", inp_mngr.get_keyname(key, input_event_t::keyboard));
        json.member("key", inp_mngr.get_keyname(key, input_event_t::keyboard));
        json.member("event"); json.start_object(); json.member("type", "char"); json.member("key", key);
        json.member("modifiers"); json.start_array(); json.end_array(); json.end_object(); json.end_object();
    };
    json.member("navigation"); json.start_array();
    if (active && category != "DEFAULTMODE") for (const auto &[name, key] : special) {
        if (!active->is_action_registered(name)) continue;
        for (const auto &event : inp_mngr.get_input_for_action(name, category)) {
            if (event.type == input_event_t::keyboard && event.sequence.size() == 1) {
                write_key(name, event.get_first_input()); break;
            }
        }
    }
    json.end_array();
    json.member("specialKeys"); json.start_array();
    for (const auto &[name, key] : special) write_key(name, key);
    write_key("END", KEY_END);
    for (int index = 1; index <= 12; ++index) {
        const auto name = "F" + std::to_string(index);
        write_key(name.c_str(), KEY_F(index));
    }
    json.end_array();
    json.member("game"); json.write_null();
    json.end_object();
    callback(2, stream.str().c_str(), nullptr);
}
}

extern "C" auto cz_engine_build_id() -> const char * { return CZ_BUILD_ID; }
extern "C" auto cz_engine_abi() -> uint32_t { return 1; }
auto cbn_ios_shader_path() -> std::string {
    Dl_info location{};
    if (!dladdr(reinterpret_cast<const void *>(&cbn_ios_shader_path), &location) || !location.dli_fname) {
        throw std::runtime_error("Cannot locate the CBN framework shader directory");
    }
    const auto binary = std::string(location.dli_fname);
    const auto slash = binary.rfind('/');
    if (slash == std::string::npos) throw std::runtime_error("Invalid CBN framework path");
    return binary.substr(0, slash + 1) + "Shaders/";
}
extern "C" auto cz_engine_run(const char *resources, const char *userdata, CZEventCallback handler) -> int32_t {
    if (running || poisoned) return -5;
    if (!resources || !userdata || !handler) return -2;
    auto previous = std::string(4096, '\0');
    if (!getcwd(previous.data(), previous.size()) || chdir(resources) != 0) return -3;
    running = true; callback = handler;
    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    SDL_SetHint(SDL_HINT_AUDIO_CATEGORY, "AVAudioSessionCategoryAmbient");
    auto base = std::string(resources) + "/";
    auto user = std::string(userdata);
    auto program = std::string("CataZoo-CBN");
    auto base_flag = std::string("--basepath");
    auto user_flag = std::string("--userdir");
    auto argv = std::array<char *, 5>{program.data(), base_flag.data(), base.data(), user_flag.data(), user.data()};
    auto status = int32_t{0};
    try { status = cbn_ios_main(static_cast<int>(argv.size()), argv.data()); }
    catch (const cbn_ios_exit &exit) { status = exit.status; }
    catch (const std::exception &error) { handler(3, error.what(), nullptr); status = -1; }
    catch (...) { handler(3, "Unknown CBN engine exception", nullptr); status = -1; }
    // main/menu/input scopes have unwound before releasing globals and SDL.
    // Drop renderer-owned objects before destroying the renderer or SDL itself.
    active = nullptr; pending_window = nullptr; pending.clear(); ++generation;
    try {
        submap_loader.drain_lazy_loads();
        MAPBUFFER_REGISTRY.for_each([](const auto &, auto &buffer) { buffer.clear(); });
        for_each_overmapbuffer([](const auto &, auto &buffer) { buffer.clear(); });
        DynamicDataLoader::get_instance().unload_data();
        g.reset();
        cbn_ios_reset_loader(submap_loader);
        g_active_dimension_id = decltype(g_active_dimension_id){};
        get_options().set_world_options(nullptr);
        world_generator.reset();
        catacurses::stdscr = catacurses::window{};
        catacurses::endwin();
        #if defined(CZ_HAS_GPU)
        cata_gpu::shutdown();
        #endif
        TTF_Quit();
        SDL_Quit();
        inp_mngr = input_manager{};
        deinitDebug();
    } catch (...) {
        poisoned = true; status = -5;
        handler(3, "CBN engine cleanup failed; reopen the app before retrying.", nullptr);
    }
    callback = nullptr; running = false;
    chdir(previous.c_str());
    return status;
}

auto cbn_ios_window(SDL_Window *window) -> void {
    pending_window = window;
}
cbn_ios_input_scope::cbn_ios_input_scope(input_context &context) : previous(active) { active = &context; publish(); }
cbn_ios_input_scope::~cbn_ios_input_scope() { active = previous; publish(); }
auto cbn_ios_take_input(input_event &event) -> void {
    if (!pending.empty()) { event = pending.front(); pending.pop_front(); }
}
extern "C" auto cz_engine_action(uint64_t expected, const char *action) -> int32_t {
    if (!active || expected != generation || !action || pending.size() >= 8) return 0;
    if (!active->is_action_registered(action)) return 0;
    for (const auto &event : inp_mngr.get_input_for_action(action, active->get_category())) {
        if (event.type == input_event_t::keyboard && event.sequence.size() == 1) { pending.push_back(event); return 1; }
    }
    return 0;
}
extern "C" auto cz_engine_key(uint64_t expected, int32_t key) -> int32_t {
    if (!active || expected != generation || pending.size() >= 8 || key < 0 || key > 0x10ffff) return 0;
    pending.emplace_back(key, input_event_t::keyboard); return 1;
}
extern "C" auto cz_engine_input(uint64_t expected, int32_t type, int32_t key, uint32_t modifiers) -> int32_t {
    // CBN's current binding model does not support CDDA keycode/modifier sets.
    // Reject unsupported requests explicitly instead of changing their meaning.
    return type == 0 && modifiers == 0 ? cz_engine_key(expected, key) : 0;
}
extern "C" auto cz_engine_text(uint64_t expected, const char *text) -> int32_t {
    if (!text || strlen(text) > 4096 || !cz_engine_key(expected, UTF8_getch(std::string(text)))) return 0;
    pending.back().text = text; return 1;
}
extern "C" auto cz_engine_cancel_input() -> void { pending.clear(); }
extern "C" auto cz_engine_set_audio_active(int32_t enabled) -> void {
    cbn_ios_audio_active(enabled != 0);
}

#pragma GCC visibility pop
