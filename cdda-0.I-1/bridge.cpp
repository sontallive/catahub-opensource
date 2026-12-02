#include "CataZooEngine.h"
#include "cz_build.h"
#include "cata_ios_hooks.h"
#include "input.h"
#if !defined(CZ_LEGACY)
#include "cata_imgui.h"
#include "ui_manager.h"
#include "imgui/imgui.h"
#endif
#include "output.h"
#include "cata_ios_shortcuts.h"
#include "cata_ios_game_input.h"
#include <map>
#if !defined(CZ_LEGACY)
#include "input_context.h"
#endif
#include "json.h"
#include "catacharset.h"
#include "SDL.h"
#include "SDL_syswm.h"
#include "SDL_image.h"
#include "SDL_ttf.h"
#include "SDL_mixer.h"
#include <atomic>
#include "game.h"
#include "mapbuffer.h"
#include "overmapbuffer.h"
#include "worldfactory.h"
#include "init.h"
#include "debug.h"
#include "auto_pickup.h"
#include "auto_note.h"
#include "safemode_ui.h"
#include "uistate.h"
#include "options.h"
#include <deque>
#include <sstream>
#include <unistd.h>

int cata_ios_main(int argc, const char **argv);
namespace {
CZEventCallback callback = nullptr;
input_context *active = nullptr;
uint64_t generation = 0;
std::deque<input_event> pending;
std::map<std::string, input_event> shortcut_events;
bool keyboard(const input_event &event) {
    return event.type == input_event_t::keyboard_char || event.type == input_event_t::keyboard_code;
}
bool usable_binding(const input_event &event) {
    // Upstream disables SDL keycode mode on both Android and iOS.
    return event.type == input_event_t::keyboard_char && event.sequence.size() == 1;
}
std::string identity(const input_event &event) {
    std::string value = std::to_string(static_cast<int>(event.type));
    for (auto modifier : event.modifiers) value += "m" + std::to_string(static_cast<int>(modifier));
    for (int key : event.sequence) value += ":" + std::to_string(key);
    return value;
}
void write_event(JsonOut &json, const input_event &event) {
    json.start_object();
    json.member("type", event.type == input_event_t::keyboard_code ? "code" :
                event.type == input_event_t::gamepad ? "gamepad" : "char");
    json.member("key", event.get_first_input());
    json.member("modifiers"); json.start_array();
    for (auto modifier : event.modifiers) {
        if (modifier == keymod_t::shift) json.write("shift");
        if (modifier == keymod_t::ctrl) json.write("ctrl");
        if (modifier == keymod_t::alt) json.write("alt");
    }
    json.end_array(); json.end_object();
}
void write_shortcut(JsonOut &json, const input_event &event, const std::string &id,
                    const std::string &action, const std::string &label,
                    const std::string &display = "") {
    json.start_object(); json.member("id", id); json.member("action", action);
    json.member("label", label.empty() ? event.short_description() : label);
    json.member("key", display.empty() ? inp_mngr.get_keyname(event.get_first_input(), event.type) : display);
    json.member("event"); write_event(json, event); json.end_object();
}
const input_event *best_binding(const std::string &action, const std::string &category) {
    const input_event *best = nullptr;
    for (const auto &event : inp_mngr.get_input_for_action(action, category)) {
        if (!usable_binding(event)) continue;
        const int key = event.get_first_input();
        const bool printable = key >= 32 && key < 0xff;
        const int previous = best ? best->get_first_input() : -1;
        if (!best || (printable && !(previous >= 32 && previous < 0xff))) best = &event;
    }
    return best;
}
std::string current_save_id() {
    if (!g || !world_generator || !world_generator->active_world || g->uquit != QUIT_NO) return "";
    const auto &avatar = get_avatar();
    if (avatar.get_save_id().empty()) return "";
    std::ostringstream stream; JsonOut json(stream);
    json.start_array(); json.write(world_generator->active_world->world_name);
    json.write(avatar.get_save_id()); json.end_array();
    return stream.str();
}
void write_game(JsonOut &json) {
    const std::string save = current_save_id();
    if (save.empty()) { json.write_null(); return; }
    auto &player = get_player_character();
    json.start_object(); json.member("saveID", save);
    json.member("actionCounter", g->get_user_action_counter());
#if defined(CZ_LEGACY)
    json.member("zone", g->check_zone(zone_type_id("NO_AUTO_PICKUP"), player.pos()));
#else
    json.member("zone", g->check_zone(zone_type_id("NO_AUTO_PICKUP"), player.pos_bub()));
#endif
    cata_ios_game_queries queries;
    if (active && active->get_category() == "DEFAULTMODE") queries = cata_ios_query_actions();
    json.member("recommended"); json.start_array();
    for (auto action : queries.recommended) {
        const std::string name = action_ident(action);
        if (const auto *event = best_binding(name, "DEFAULTMODE")) {
            write_shortcut(json, *event, "shortcut:" + identity(*event), name, active->get_action_name(name));
        }
    }
    json.end_array(); json.member("obsolete"); json.start_array();
    for (auto action : queries.obsolete) {
        for (const auto &event : inp_mngr.get_input_for_action(action_ident(action), "DEFAULTMODE")) {
            if (keyboard(event) && event.sequence.size() == 1) write_event(json, event);
        }
    }
    json.end_array();
    std::vector<int> letters, inventory;
    for (int key = 1; key < 128; ++key) {
        if (!inv_chars.valid(key)) continue;
        letters.push_back(key);
        // This shared Character API also searches inside worn containers. The
        // old flat-inventory query would incorrectly expire nested item keys.
        const bool present = player.invlet_to_item(key) != nullptr;
        if (present) inventory.push_back(key);
    }
    json.member("inventoryLetters", letters); json.member("inventoryKeys", inventory);
    json.end_object();
}
bool running = false;
bool poisoned = false;
std::atomic<uint64_t> audio_buffers{0};
std::atomic<uint64_t> audible_buffers{0};
bool audio_diagnostics = false;
void inspect_audio(void *, Uint8 *stream, int length) {
    audio_buffers.fetch_add(1, std::memory_order_relaxed);
    // CDDA opens signed 16-bit PCM; all-zero bytes represent silence.
    for (int i = 0; i < length; ++i) {
        if (stream[i] != 0) {
            audible_buffers.fetch_add(1, std::memory_order_relaxed);
            break;
        }
    }
}
void publish() {
    ++generation;
    pending.clear();
    if (!callback) return;
    std::ostringstream stream;
    JsonOut json(stream);
    json.start_object();
    json.member("generation", generation);
    json.member("category", active ? active->get_category() : "");
    json.member("diagonal", active && (active->is_action_registered("LEFTUP") || active->is_action_registered("move_nw")));
    const std::string category = active ? active->get_category() : "";
    json.member("textInput", category == "STRING_INPUT" || category == "STRING_EDITOR");
    json.member("textEntry", active && (active->allow_text_entry || category == "HELP_KEYBINDINGS"));
    json.member("actions"); json.start_array();
    if (active) for (const auto &action : active->get_registered_actions()) {
        if (const auto *event = best_binding(action, category)) {
            write_shortcut(json, *event, action, action, active->get_action_name(action));
        }
    }
    json.end_array();
    json.member("manualKeys"); json.start_array();
    if (active) for (const auto &key : active->get_registered_manual_keys()) {
        write_shortcut(json, key.event, "shortcut:" + identity(key.event), "", key.text);
    }
    json.end_array();
    shortcut_events.clear();
    struct navigation_key { int key; std::string name; std::string label; };
    std::vector<navigation_key> navigation = {
        {KEY_UP, "UP", "↑"}, {KEY_DOWN, "DOWN", "↓"}, {KEY_LEFT, "LEFT", "←"}, {KEY_RIGHT, "RIGHT", "→"},
        {10, "CONFIRM", "↵"}, {27, "QUIT", "Esc"}, {'\t', "TAB", "⇥"}, {KEY_BTAB, "BACKTAB", "⇤"},
        {KEY_PPAGE, "PAGE_UP", "Pg↑"}, {KEY_NPAGE, "PAGE_DOWN", "Pg↓"},
        {KEY_HOME, "HOME", "Home"}, {KEY_END, "END", "End"}, {KEY_DC, "DELETE", "Del"},
        {KEY_BACKSPACE, "BACKSPACE", "⌫"}
    };
    for (int i = 1; i <= 12; ++i) navigation.push_back({KEY_F(i), "F" + std::to_string(i), "F" + std::to_string(i)});
    json.member("navigation"); json.start_array();
    if (active && category != "DEFAULTMODE") {
        for (size_t i = 0; i < 10; ++i) {
            const auto &key = navigation[i];
            input_event event(key.key, input_event_t::keyboard_char);
            const auto id = "navigation:" + key.name;
            shortcut_events.insert_or_assign(id, event);
            write_shortcut(json, event, id, "", key.label, key.label);
        }
    }
    json.end_array(); json.member("specialKeys"); json.start_array();
    if (active) for (const auto &key : navigation) {
        input_event event(key.key, input_event_t::keyboard_char);
        write_shortcut(json, event, "navigation:" + key.name, "", key.label, key.label);
    }
    json.end_array(); json.member("game"); write_game(json); json.end_object();
    callback(2, stream.str().c_str(), nullptr);
}
}
const char *cz_engine_build_id() { return CZ_BUILD_ID; }
uint32_t cz_engine_abi() { return 1; }
int32_t cz_engine_run(const char *resources, const char *userdata, CZEventCallback handler) {
    if (running || poisoned || !resources || !userdata || !handler) return -2;
    char previous[4096];
    bool restore = getcwd(previous, sizeof(previous)) != nullptr;
    if (chdir(resources) != 0) return -3;
    running = true; callback = handler;
    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    SDL_SetHint(SDL_HINT_AUDIO_CATEGORY, "AVAudioSessionCategoryAmbient");
    audio_diagnostics = SDL_getenv("CATAZOO_AUDIO_DIAGNOSTICS") != nullptr;
    audio_buffers = 0; audible_buffers = 0;
    const std::string data = std::string(resources) + "/";
    const char *argv[] = {"CataZoo", "--basepath", data.c_str(), "--userdir", userdata};
    int status = 0;
    try { status = cata_ios_main(5, argv); }
    catch (const cata_ios_exit &exit) { status = exit.status; }
    catch (const std::exception &error) { handler(3, error.what(), nullptr); status = -1; }
    catch (...) { handler(3, "Unknown engine exception", nullptr); status = -1; }
    // The main stack (menus, input scopes and UI adaptors) has unwound before
    // destroying resources. Also run this for partial initialization failures.
    active = nullptr; pending.clear(); shortcut_events.clear(); ++generation;
    try {
        // Mixer callbacks must not inspect game state while it is being destroyed.
        Mix_HookMusicFinished(nullptr);
        Mix_HaltMusic();
        Mix_HaltChannel(-1);
        Mix_SetPostMix(nullptr, nullptr);
        g.reset();
        MAPBUFFER.clear();
        overmap_buffer.clear();
        world_generator.reset();
        DynamicDataLoader::get_instance().unload_data();
        cata_ios_reset_translations();
        cata_ios_clear_json_caches();
        catacurses::endwin();
        if (audio_diagnostics) {
            SDL_Log("CataZoo audio: buffers=%llu audible=%llu afterClose=%d",
                    static_cast<unsigned long long>(audio_buffers.load()),
                    static_cast<unsigned long long>(audible_buffers.load()),
                    Mix_QuerySpec(nullptr, nullptr, nullptr));
        }
        cata_ios_reset_options();
        inp_mngr = input_manager();
        get_auto_pickup() = auto_pickup::player_settings();
        get_safemode() = safemode();
        get_auto_notes_settings() = auto_notes::auto_note_settings();
        uistate = uistatedata();
        IMG_Quit();
        while (TTF_WasInit()) TTF_Quit();
        SDL_Quit();
        deinitDebug();
    } catch (...) {
        poisoned = true; status = -5;
        handler(3, "Engine cleanup failed; reopen the app before retrying.", nullptr);
    }
    callback = nullptr; running = false;
    if (restore) chdir(previous);
    return status;
}
void cata_ios_window(SDL_Window *window) {
    int frequency = 0, channels = 0;
    Uint16 format = 0;
    if (Mix_QuerySpec(&frequency, &format, &channels)) {
        SDL_Log("CataZoo audio opened: %d Hz, %d channels, format=%u", frequency, channels, format);
        if (audio_diagnostics) Mix_SetPostMix(inspect_audio, nullptr);
    } else {
        SDL_LogError(SDL_LOG_CATEGORY_AUDIO, "CataZoo audio unavailable: %s", Mix_GetError());
    }
    SDL_SysWMinfo info{}; SDL_VERSION(&info.version);
    if (callback && SDL_GetWindowWMInfo(window, &info)) callback(1, "", (void *)info.info.uikit.window);
}
cata_ios_input_scope::cata_ios_input_scope(input_context &context): previous(active) { active = &context; publish(); }
cata_ios_input_scope::~cata_ios_input_scope() { active = previous; publish(); }
int32_t cz_engine_action(uint64_t expected, const char *action) {
    if (!active || generation != expected || !action || pending.size() >= 8) return 0;
    const std::string name(action);
    if (auto item = shortcut_events.find(name); item != shortcut_events.end()) {
        pending.push_back(item->second); return 1;
    }
    if (name.rfind("manual:", 0) == 0) {
        for (size_t i = 0; i < active->get_registered_manual_keys().size(); ++i) {
            if (name == "manual:" + std::to_string(i)) { pending.push_back(active->get_registered_manual_keys()[i].event); return 1; }
        }
        return 0;
    }
    if (!active->is_action_registered(action)) return 0;
    for (const auto &event : inp_mngr.get_input_for_action(action, active->get_category())) {
        if (usable_binding(event)) { pending.push_back(event); return 1; }
    }
    return 0;
}
int32_t cz_engine_key(uint64_t expected, int32_t key) {
    if (!active || expected != generation || pending.size() >= 8 || key < 0 || key > 0x10ffff) return 0;
    pending.emplace_back(key, input_event_t::keyboard_char); return 1;
}
int32_t cz_engine_input(uint64_t expected, int32_t type, int32_t key, uint32_t modifiers) {
    if (!active || expected != generation || pending.size() >= 8 || key < 0 || type < 0 || type > 2 || modifiers > 7) return 0;
    if (type == 0 && key > 0x10ffff) return 0;
    input_event event(key, type == 0 ? input_event_t::keyboard_char :
                      type == 1 ? input_event_t::keyboard_code : input_event_t::gamepad);
    if (modifiers & 1) event.modifiers.emplace(keymod_t::shift);
    if (modifiers & 2) event.modifiers.emplace(keymod_t::ctrl);
    if (modifiers & 4) event.modifiers.emplace(keymod_t::alt);
    pending.push_back(event); return 1;
}
int32_t cz_engine_text(uint64_t expected, const char *utf8) {
    if (!active || expected != generation || !utf8 || strlen(utf8) > 4096 || pending.size() >= 8) return 0;
    input_event event(static_cast<int>(UTF8_getch(std::string(utf8))), input_event_t::keyboard_char); event.text = utf8;
    pending.push_back(event); return 1;
}
void cz_engine_cancel_input() { pending.clear(); }
void cz_engine_set_audio_active(int32_t active) {
    if (running && Mix_QuerySpec(nullptr, nullptr, nullptr)) {
        Mix_PauseAudio(active ? 0 : 1);
        if (audio_diagnostics) SDL_Log("CataZoo audio active=%d", active != 0);
    }
}
bool cata_ios_take_input(input_event &event) {
    if (pending.empty()) return false;
    event = pending.front(); pending.pop_front(); return true;
}

static void learn_shortcut(const input_event &event, const std::string &category,
                           const std::string &action, const std::string &label, const char *source) {
    if (!callback || event.sequence.size() != 1 || !keyboard(event)) return;
    std::ostringstream stream; JsonOut json(stream);
    json.start_object(); json.member("saveID", current_save_id()); json.member("category", category);
    json.member("source", source); json.member("shortcut");
    write_shortcut(json, event, "shortcut:" + identity(event), action, label);
    json.end_object(); callback(4, stream.str().c_str(), nullptr);
}
void cata_ios_learn_action(int action) {
    const std::string name = action_ident(static_cast<action_id>(action));
    if (const auto *event = best_binding(name, "DEFAULTMODE")) {
        const input_context names("DEFAULTMODE");
        learn_shortcut(*event, "DEFAULTMODE", name, names.get_action_name(name), "action");
    }
}
void cata_ios_learn_inventory(int key, const std::string &label) {
    if (key > 0) learn_shortcut(input_event(key, input_event_t::keyboard_char), "INVENTORY", "", label, "inventory");
}
void cata_ios_observe_input(const input_event &event) {
    if (!active || !keyboard(event) || event.sequence.size() != 1) return;
    const auto &category = active->get_category();
    if (category == "STRING_INPUT" || category == "STRING_EDITOR" || category == "HELP_KEYBINDINGS" || active->allow_text_entry) return;
    const std::string action = active->input_to_action(event);
    learn_shortcut(event, category, action, event.short_description(), "keyboard");
}
void cata_ios_checkpoint() { if (callback) callback(5, "", nullptr); }

// Keep UIKit/SDL/ImGui translation in the host adapter, outside upstream sources.
void cata_ios_forward_input(const input_event &event, SDL_Window *window) {
    #if !defined(CZ_LEGACY)
    if (!imclient || !window) return;
    if (!event.text.empty()) {
        ImGui::GetIO().AddInputCharactersUTF8(event.text.c_str());
        if (utf8_width(event.text) != 1) return;
    }
    if (!keyboard(event) || event.sequence.size() != 1) return;
    SDL_Event key{};
    key.type = SDL_KEYDOWN;
    key.key.windowID = SDL_GetWindowID(window);
    key.key.state = SDL_PRESSED;
    key.key.keysym.sym = event.get_first_input();
    if (event.type == input_event_t::keyboard_char) {
        const std::map<int, SDL_Keycode> mapping = {
            {'\n', SDLK_RETURN}, {KEY_BACKSPACE, SDLK_BACKSPACE},
            {KEY_UP, SDLK_UP}, {KEY_DOWN, SDLK_DOWN}, {KEY_LEFT, SDLK_LEFT}, {KEY_RIGHT, SDLK_RIGHT},
            {KEY_PPAGE, SDLK_PAGEUP}, {KEY_NPAGE, SDLK_PAGEDOWN}, {KEY_HOME, SDLK_HOME},
            {KEY_END, SDLK_END}, {KEY_DC, SDLK_DELETE}, {KEY_BTAB, SDLK_TAB}
        };
        if (auto found = mapping.find(event.get_first_input()); found != mapping.end()) key.key.keysym.sym = found->second;
        if (event.get_first_input() == KEY_BTAB) key.key.keysym.mod |= KMOD_SHIFT;
        const int character = event.get_first_input();
        if (character >= 1 && character <= 26 && character != 9 && character != 10 && character != 13) {
            key.key.keysym.sym = SDLK_a + character - 1;
            key.key.keysym.mod |= KMOD_CTRL;
        }
        if (character >= KEY_F(1) && character <= KEY_F(12)) {
            key.key.keysym.sym = SDLK_F1 + character - KEY_F(1);
        }
        if (character >= 'A' && character <= 'Z') {
            key.key.keysym.sym = character - 'A' + 'a';
            key.key.keysym.mod |= KMOD_SHIFT;
        }
        const std::string shifted = "~!@#$%^&*()_+{}|:\"<>?";
        const std::string base = "`1234567890-=[]\\;',./";
        const auto position = shifted.find(static_cast<char>(character));
        if (character < 128 && position != std::string::npos) {
            key.key.keysym.sym = base[position]; key.key.keysym.mod |= KMOD_SHIFT;
        }
        if (event.text.empty() && character >= 32 && character < 127 &&
            !event.modifiers.count(keymod_t::ctrl) && !event.modifiers.count(keymod_t::alt)) {
            ImGui::GetIO().AddInputCharacter(character);
        }
    }
    for (auto modifier : event.modifiers) {
        if (modifier == keymod_t::shift) key.key.keysym.mod |= KMOD_SHIFT;
        if (modifier == keymod_t::ctrl) key.key.keysym.mod |= KMOD_CTRL;
        if (modifier == keymod_t::alt) key.key.keysym.mod |= KMOD_ALT;
    }
    key.key.keysym.scancode = SDL_GetScancodeFromKey(key.key.keysym.sym);
    imclient->process_input(&key);
    key.type = SDL_KEYUP; key.key.state = SDL_RELEASED; key.key.keysym.mod = KMOD_NONE;
    imclient->process_input(&key);
    #endif
}
