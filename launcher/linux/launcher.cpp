// The launcher on Linux: the After Burner Climax launcher's design with this game's options (see launcher/mac),
// import of the player's own game files, and Play. It is the AppImage's AppRun. With arguments (--play for none), the game starts at once;
// RecompLauncher uses --play --game=folder (recomplauncher.json).
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

namespace fs = std::filesystem;
using std::string;

namespace {

fs::path UserFolder(const char* variable, const char* otherwise) {
  if (const char* set = std::getenv(variable); set && *set == '/') return set;
  const char* home = std::getenv("HOME");
  return fs::path(home ? home : ".") / otherwise;
}

const char kName[] = "Corum III", kExeSha1[] = "36bdaf2d8487d2978ae034d46fc80038bdd57da1";  // the Corum3.exe the program was translated from
constexpr float kHeaderFade = 90;
fs::path g_app, g_beside, g_data, g_game, g_saves;

// ------------------------------------------------------------------ settings
// userdata/settings.txt, "key=number" lines read by read_settings in runtime/user.c.
struct Choice {
  string label;
  int value;
};
struct Option {
  string label;
  const char* key;
  int column;
  std::vector<Choice> choices;
  int selected;  // at first: the choice on the first run
};
std::vector<Option> g_options = {
    {"Aspect ratio", "width", 0, {{"4:3", 640}, {"16:10", 768}, {"16:9", 848}}, 0},
    {"Mode", "fullscreen", 0, {{"Window", 0}, {"Full screen", 1}}, 0},
    {"Window size", "window", 0, {{"", 480}, {"", 720}, {"", 960}, {"", 1200}, {"", 1440}}, 2},
    {"Other screen shapes", "stretch", 0, {{"Black bars", 0}, {"Stretch", 1}}, 0},
    {"Pixels", "smooth", 1, {{"Sharp", 0}, {"Smooth", 1}}, 0},
    {"Whole-number scaling", "whole", 1, {{"Off", 0}, {"On", 1}}, 0},
    {"VSync", "vsync", 1, {{"Off", 0}, {"On", 1}}, 0},
    {"Controller", "controller", 1, {{"Automatic", 0}, {"Off", -1}}, 0},
};
Option& Get(const char* key) {
  for (Option& o : g_options) {
    if (!std::strcmp(o.key, key)) return o;
  }
  return g_options[0];
}
int Value(const char* key) { return Get(key).choices[size_t(Get(key).selected)].value; }
// The game always draws 480 lines; a wider shape shows more of the map.
void NameSizes() {
  for (Choice& c : Get("window").choices) c.label = std::to_string(Value("width") * c.value / 480) + " × " + std::to_string(c.value);
}
// The connected controllers: a value stands for the maker and model (runtime/pad.c). A chosen one stays in the list when it isn't connected.
void ListControllers(const std::vector<Choice>& connected, int chosen) {
  Option& o = Get("controller");
  o.choices.resize(2);
  auto has = [&](int value) { return std::any_of(o.choices.begin(), o.choices.end(), [&](const Choice& c) { return c.value == value; }); };
  for (const Choice& c : connected) {
    if (!has(c.value)) o.choices.push_back(c);
  }
  if (!has(chosen)) o.choices.push_back({"Not connected", chosen});
  for (int i = 0; i < int(o.choices.size()); ++i) {
    if (o.choices[size_t(i)].value == chosen) o.selected = i;
  }
}
std::vector<Choice> g_controllers;
// What a controller button can do in the game: SDL2's button numbers, or 30 and 31 for the triggers. The left stick and the D-pad always move (runtime/pad.c).
struct Action {
  const char* key;
  const char* label;
  int standard, control;
};
Action g_actions[] = {
    {"pad_act", "Attack, talk, confirm", 0, 0},
    {"pad_back", "Go back", 1, 1},
    {"pad_c", "C key", 2, 2},
    {"pad_s", "S key", 3, 3},
    {"pad_menu", "Menu", 6, 6},
    {"pad_status", "Show or hide the status display", 4, 4},
    {"pad_item1", "Quick item 1", 9, 9},
    {"pad_item2", "Quick item 2", 10, 10},
    {"pad_item3", "Quick item 3", 30, 30},
    {"pad_item4", "Quick item 4", 31, 31},
    {"pad_item5", "Quick item 5", 8, 8},
};
constexpr int kActions = int(std::size(g_actions));
int g_waiting = -1;  // the action that takes the next button pressed
const char* ControlName(int control) {  // as on an Xbox controller
  switch (control) {
    case 0: return "A";
    case 1: return "B";
    case 2: return "X";
    case 3: return "Y";
    case 4: return "Back";
    case 6: return "Start";
    case 7: return "Left stick click";
    case 8: return "Right stick click";
    case 9: return "LB";
    case 10: return "RB";
    case 15: return "Extra button";
    case 16: return "Paddle 1";
    case 17: return "Paddle 2";
    case 18: return "Paddle 3";
    case 19: return "Paddle 4";
    case 20: return "Touchpad";
    case 30: return "LT";
    case 31: return "RT";
  }
  return "None";
}
// If another action has this button, the two trade places, so every action keeps one.
void Assign(int control, int action) {
  for (Action& a : g_actions) {
    if (a.control != control) continue;
    a.control = g_actions[action].control;
    break;
  }
  g_actions[action].control = control;
}
// The controllers the game would use now.
bool Usable(int controller) {
  const int chosen = Value("controller");
  return std::any_of(g_controllers.begin(), g_controllers.end(), [&](const Choice& c) { return (!controller || c.value == controller) && (!chosen || c.value == chosen); });
}
void Select(const string& key, int value) {
  if (key == "controller") return ListControllers(g_controllers, value);
  for (Action& a : g_actions) {
    if (key == a.key) a.control = value;
  }
  for (Option& o : g_options) {
    for (int i = 0; key == o.key && i < int(o.choices.size()); ++i) {
      if (o.choices[size_t(i)].value == value) o.selected = i;
    }
  }
}
void LoadSettings() {
  std::ifstream file(g_saves / "settings.txt");
  if (file) {
    for (string line; std::getline(file, line);) {
      const size_t eq = line.find('=');
      if (eq != string::npos) Select(line.substr(0, eq), std::atoi(line.c_str() + eq + 1));
    }
  } else {
    int width = 0;  // older versions only kept the width
    std::ifstream old(g_saves / "display.txt");
    if (old >> width) Select("width", width);
  }
  NameSizes();
}
bool SaveSettings() {
  std::error_code ec;
  fs::create_directories(g_saves, ec);
  const fs::path temporary = g_saves / "settings.new";
  {
    std::ofstream file(temporary, std::ios::trunc);
    for (const Option& o : g_options) file << o.key << "=" << o.choices[size_t(o.selected)].value << "\n";
    for (const Action& a : g_actions) file << a.key << "=" << a.control << "\n";
    if (!file.flush()) return false;
  }
  fs::rename(temporary, g_saves / "settings.txt", ec);
  return !ec;
}

// ------------------------------------------------------------------ files
string Sha1(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);
  std::vector<uint8_t> d((std::istreambuf_iterator<char>(file)), {});
  uint32_t h[5] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0};
  const uint64_t bits = uint64_t(d.size()) * 8;
  d.push_back(0x80);
  while (d.size() % 64 != 56) d.push_back(0);
  for (int i = 7; i >= 0; --i) d.push_back(uint8_t(bits >> (8 * i)));
  auto turn = [](uint32_t x, int n) { return x << n | x >> (32 - n); };
  for (size_t at = 0; at < d.size(); at += 64) {
    uint32_t w[80], v[5];
    for (size_t i = 0; i < 16; ++i) w[i] = uint32_t(d[at + 4 * i]) << 24 | uint32_t(d[at + 4 * i + 1]) << 16 | uint32_t(d[at + 4 * i + 2]) << 8 | d[at + 4 * i + 3];
    for (int i = 16; i < 80; ++i) w[i] = turn(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    std::copy(h, h + 5, v);
    for (int i = 0; i < 80; ++i) {
      const uint32_t f = i < 20 ? (v[1] & v[2]) | (~v[1] & v[3]) : i >= 40 && i < 60 ? (v[1] & v[2]) | (v[1] & v[3]) | (v[2] & v[3]) : v[1] ^ v[2] ^ v[3];
      const uint32_t k[4] = {0x5a827999, 0x6ed9eba1, 0x8f1bbcdc, 0xca62c1d6}, t = turn(v[0], 5) + f + v[4] + k[i / 20] + w[i];
      v[4] = v[3], v[3] = v[2], v[2] = turn(v[1], 30), v[1] = v[0], v[0] = t;
    }
    for (int i = 0; i < 5; ++i) h[i] += v[i];
  }
  char text[41];
  for (int i = 0; i < 5; ++i) std::snprintf(text + 8 * i, 9, "%08x", h[i]);
  return text;
}

// Runs the game to its end, with its messages in corum3.log. Returns its exit code, or -1.
int Run() {
  const string program = (g_app / "usr/bin/corum3").string(), folder = g_game.string(), log = (g_data / "corum3.log").string();
  char* arguments[] = {const_cast<char*>(program.c_str()), const_cast<char*>(folder.c_str()), nullptr};
  posix_spawn_file_actions_t files;
  posix_spawn_file_actions_init(&files);
  posix_spawn_file_actions_addopen(&files, 2, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  pid_t child = 0;
  const int failed = posix_spawn(&child, arguments[0], &files, nullptr, arguments, environ);
  posix_spawn_file_actions_destroy(&files);
  int status = 0;
  if (failed || waitpid(child, &status, 0) != child) return -1;
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

// ------------------------------------------------------------------ import
string Lower(string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  return s;
}
// A file or folder of that name, whatever its capitals; empty if there is none.
fs::path Item(const fs::path& folder, const string& name) {
  std::error_code ec;
  for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
    if (Lower(it->path().filename().string()) == name) return it->path();
  }
  return {};
}
bool Ready(const fs::path& folder) {
  const fs::path exe = Item(folder, "corum3.exe");
  return !exe.empty() && Sha1(exe) == kExeSha1;
}
bool HasMusic(const fs::path& folder) {
  const fs::path music = Item(folder, "music");
  return !music.empty() && !Item(music, "track02.ogg").empty();
}
bool HasSaves(const fs::path& userdata) {
  std::error_code ec;
  for (fs::directory_iterator it(userdata / "save", ec), end; !ec && it != end; it.increment(ec)) {
    if (Lower(it->path().extension().string()) == ".sav") return true;
  }
  return false;
}
// The nearest folder holding Corum3.exe: the chosen one, or one a few levels inside it.
fs::path Find(const fs::path& source) {
  std::error_code ec;
  if (!fs::is_directory(source, ec)) return Lower(source.filename().string()) == "corum3.exe" ? source.parent_path() : fs::path();
  std::vector<fs::path> level{source};
  size_t seen = 0;
  for (int depth = 0; depth < 4 && seen < 20000; ++depth) {
    std::vector<fs::path> next;
    for (const fs::path& folder : level) {
      if (!Item(folder, "corum3.exe").empty()) return folder;
    }
    for (const fs::path& folder : level) {
      std::error_code skip;
      for (fs::directory_iterator it(folder, skip), end; !skip && it != end; it.increment(skip)) {
        std::error_code ignored;
        if (it->is_directory(ignored)) next.push_back(it->path());
      }
    }
    seen += next.size();
    level = std::move(next);
  }
  return {};
}
// Older versions kept saves in a "userdata" folder next to the game: copies them once, if there are none here yet.
void BringSaves(const std::vector<fs::path>& places) {
  if (HasSaves(g_saves)) return;
  for (const fs::path& place : places) {
    std::error_code ec;
    const fs::path old = place / "userdata";
    if (place.empty() || !HasSaves(old) || fs::equivalent(old, g_saves, ec)) continue;
    fs::create_directories(g_saves, ec);
    fs::copy(old, g_saves, fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
    return;
  }
}
// Copies next to the game first, so a failed import never touches a working one. Only reads the chosen folder.
string Import(const fs::path& source) {
  std::error_code ec;
  const fs::path game = Find(source), staging = g_data / "import-temporary", old = g_data / "import-old";
  if (game.empty()) return "No Corum3.exe found there. Choose the game’s folder; if it’s a .zip or .rar archive, extract it first.";
  if (!Ready(game)) return "This is another version of the game. This app needs the English one, “Full-rip With an English Translation”.";
  if (Item(game, "data").empty()) return "The Data folder is missing there. Copy the whole game.";
  if (!fs::equivalent(game, g_game, ec)) {
    fs::create_directories(g_data, ec);
    fs::remove_all(staging, ec);
    ec.clear();
    fs::copy(fs::canonical(game), staging, fs::copy_options::recursive, ec);
    if (!ec) {  // the program looks for this exact name
      const fs::path exe = Item(staging, "corum3.exe");
      if (exe.filename() != "Corum3.exe") fs::rename(exe, staging / "Corum3.exe", ec);
    }
    std::error_code ignored;
    if (ec) {
      fs::remove_all(staging, ignored);
      return "Couldn’t copy the game files. Is there enough free space?";
    }
    fs::remove_all(old, ignored);
    if (fs::exists(fs::symlink_status(g_game, ignored))) fs::rename(g_game, old, ec);
    if (!ec) fs::rename(staging, g_game, ec);
    if (ec) {
      if (!fs::exists(g_game, ignored)) fs::rename(old, g_game, ignored);
      fs::remove_all(staging, ignored);
      return "Couldn’t put the game files in place: is the folder read-only?";
    }
    fs::remove_all(old, ignored);
  }
  if (!std::getenv("RECOMPLAUNCHER")) BringSaves({g_beside, game.parent_path()});  // it carries saves over itself
  return {};
}

// ------------------------------------------------------------------ window
SDL_Window* g_window;
SDL_Renderer* g_renderer;
bool g_busy = false, g_ready = false, g_music = true, g_playing = false;
string g_message;
// What other threads (import, the game, the file dialog) report to the window.
std::mutex g_mutex;
std::optional<string> g_import_result, g_chosen, g_dialog_error;
std::optional<int> g_game_code;

void Wake() {
  SDL_Event event{};
  event.type = SDL_EVENT_USER;
  SDL_PushEvent(&event);
}
template <typename T>
void Report(std::optional<T>& slot, T value) {
  {
    std::lock_guard lock(g_mutex);
    slot = std::move(value);
  }
  Wake();
}
template <typename T>
std::optional<T> Take(std::optional<T>& slot) {
  std::lock_guard lock(g_mutex);
  return std::exchange(slot, std::nullopt);
}

void StartImport(const string& source) {
  if (source.empty() || g_busy || g_playing) return;
  g_busy = true;
  g_message.clear();
  std::thread([source] { Report(g_import_result, Import(source)); }).detach();
}

void SDLCALL Chosen(void*, const char* const* files, int) {
  if (!files) Report(g_dialog_error, string("No file chooser found. Drop your game folder on this window instead."));
  else if (*files) Report(g_chosen, string(*files));
}

void Play() {
  if (!g_ready || g_busy || g_playing) return;
  g_message.clear();
  if (!SaveSettings()) {
    g_message = "Couldn’t save the settings in " + g_data.string() + ".";
    return;
  }
  g_playing = true;
  SDL_HideWindow(g_window);
  SDL_QuitSubSystem(SDL_INIT_GAMEPAD);  // the controller is the game's now
  std::thread([] { Report(g_game_code, Run()); }).detach();
}

void FindControllers() {
  int count = 0;
  SDL_JoystickID* ids = SDL_GetGamepads(&count);
  g_controllers.clear();
  for (int i = 0; ids && i < count; ++i) {
    const int model = int(uint32_t(SDL_GetGamepadVendorForID(ids[i])) << 16 | SDL_GetGamepadProductForID(ids[i]));
    const char* name = SDL_GetGamepadNameForID(ids[i]);
    if (model != 0 && model != -1) g_controllers.push_back({name ? name : "Controller", model});
  }
  // Kept open, so the Buttons window hears them all; opening one again only counts.
  for (int i = 0; ids && i < count; ++i) {
    if (!SDL_GetGamepadFromID(ids[i])) SDL_OpenGamepad(ids[i]);
  }
  SDL_free(ids);
  ListControllers(g_controllers, Value("controller"));
}

// The Buttons window: SDL3 numbers buttons by place, the settings by their Xbox name, as SDL2 does in the game.
int ControlOf(SDL_JoystickID id, int button) {
  switch (SDL_GetGamepadButtonLabel(SDL_GetGamepadFromID(id), SDL_GamepadButton(button))) {
    case SDL_GAMEPAD_BUTTON_LABEL_A: return 0;
    case SDL_GAMEPAD_BUTTON_LABEL_B: return 1;
    case SDL_GAMEPAD_BUTTON_LABEL_X: return 2;
    case SDL_GAMEPAD_BUTTON_LABEL_Y: return 3;
    default: return button;
  }
}
void Pressed(SDL_JoystickID id, int control) {
  const int model = int(uint32_t(SDL_GetGamepadVendorForID(id)) << 16 | SDL_GetGamepadProductForID(id));
  if (g_waiting < 0 || !Usable(model) || control == SDL_GAMEPAD_BUTTON_GUIDE || (control >= SDL_GAMEPAD_BUTTON_DPAD_UP && control <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT) ||
      control > 31 || (control > 20 && control < 30)) return;
  Assign(control, std::exchange(g_waiting, -1));
  if (!SaveSettings()) g_message = "Couldn’t save the settings in " + g_data.string() + ".";
}
void ButtonEvent(const SDL_Event& event) {
  static std::vector<std::pair<SDL_JoystickID, int>> pulled;  // triggers held down
  if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) Pressed(event.gbutton.which, ControlOf(event.gbutton.which, event.gbutton.button));
  if (event.type != SDL_EVENT_GAMEPAD_AXIS_MOTION || event.gaxis.axis < SDL_GAMEPAD_AXIS_LEFT_TRIGGER) return;
  const std::pair<SDL_JoystickID, int> trigger{event.gaxis.which, event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? 30 : 31};
  const auto held = std::find(pulled.begin(), pulled.end(), trigger);
  if (event.gaxis.value > 10000 && held == pulled.end()) {
    pulled.push_back(trigger);
    Pressed(trigger.first, trigger.second);
  } else if (event.gaxis.value < 8000 && held != pulled.end()) {
    pulled.erase(held);
  }
}
// The controller also moves through this window; not while a button is awaited, nor until that button is let go.
void SetNavigation() {
  bool off = g_waiting >= 0;
  ImGuiIO& io = ImGui::GetIO();
  if (!off && !(io.ConfigFlags & ImGuiConfigFlags_NavEnableGamepad)) {
    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    for (int i = 0; ids && i < count; ++i) {
      SDL_Gamepad* pad = SDL_GetGamepadFromID(ids[i]);
      for (int b = 0; pad && b < SDL_GAMEPAD_BUTTON_COUNT; ++b) off |= SDL_GetGamepadButton(pad, SDL_GamepadButton(b));
    }
    SDL_free(ids);
  }
  if (off) io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
  else io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
}

void CheckFiles() {
  g_ready = Ready(g_game);
  g_music = HasMusic(g_game);
}

ImU32 Accent(float brightness = 1) { return IM_COL32(int(204 * brightness), int(102 * brightness), int(20 * brightness), 255); }
constexpr ImU32 kBackground = IM_COL32(15, 15, 15, 255), kClear = IM_COL32(15, 15, 15, 0);

SDL_Texture* LoadPicture(const fs::path& path, float* w, float* h) {
  int width = 0, height = 0;
  stbi_uc* pixels = stbi_load(path.c_str(), &width, &height, nullptr, 4);
  if (!pixels) return nullptr;
  SDL_Surface* surface = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_RGBA32, pixels, width * 4);
  SDL_Texture* texture = SDL_CreateTextureFromSurface(g_renderer, surface);
  SDL_DestroySurface(surface);
  stbi_image_free(pixels);
  *w = float(width);
  *h = float(height);
  return texture;
}

bool Button(const char* label, ImVec2 position, ImVec2 size, bool enabled, bool main) {
  const ImU32 fill = main ? Accent() : IM_COL32(66, 64, 82, 255);
  ImGui::SetCursorPos(position);
  ImGui::BeginDisabled(!enabled);
  ImGui::PushStyleColor(ImGuiCol_Button, enabled ? fill : IM_COL32(48, 46, 60, 255));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, main ? Accent(0.9f) : IM_COL32(80, 78, 98, 255));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, main ? Accent(0.75f) : IM_COL32(50, 48, 62, 255));
  const bool pressed = ImGui::Button(label, size);
  ImGui::PopStyleColor(3);
  ImGui::EndDisabled();
  return pressed;
}

constexpr float kWidth = 740, kPicture = 416;
int Rows() {
  int rows[2] = {0, 0};
  for (const Option& o : g_options) ++rows[o.column];
  return std::max(rows[0], rows[1]);
}
float Bottom() { return kPicture + 20 + 34 + float(Rows()) * 34 + 14; }

bool g_open_buttons = false;
void About(float s, ImFont* font) {
  const ImGuiViewport* view = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(view->GetCenter(), ImGuiCond_Always, {0.5f, 0.5f});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {24 * s, 20 * s});
  if (ImGui::BeginPopupModal("about", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::PushFont(font, 18 * s);
    ImGui::TextUnformatted(kName);
    ImGui::PopFont();
    ImGui::TextUnformatted("The 1999 game as a native program, rebuilt by static recompilation.");
    ImGui::Spacing();
    ImGui::TextLinkOpenURL("github.com/avalon-biskup/corum3-recomp", "https://github.com/avalon-biskup/corum3-recomp");
    ImGui::Spacing();
    ImGui::TextUnformatted("A fan project. Corum III is © 1999 Hicom Entertainment.");
    ImGui::Spacing();
    if (ImGui::Button("Close", {90 * s, 30 * s}) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  ImGui::PopStyleVar();
}

void Buttons(float s, ImFont* font) {
  const ImGuiViewport* view = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(view->GetCenter(), ImGuiCond_Always, {0.5f, 0.5f});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {24 * s, 20 * s});
  if (ImGui::BeginPopupModal("buttons", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize)) {
    const bool usable = Usable(0), escape = ImGui::IsKeyPressed(ImGuiKey_Escape);
    if (!usable) g_waiting = -1;
    ImGui::PushFont(font, 18 * s);
    ImGui::TextUnformatted("Controller buttons");
    ImGui::PopFont();
    ImGui::PushTextWrapPos(396 * s);
    ImGui::TextUnformatted(usable ? "Click a button here, then press the one you want on the controller. Names are as on an Xbox controller. The left stick and the D-pad always move."
                                  : "Connect your controller to change its buttons.");
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    bool changed = false;
    for (int i = 0; i < kActions; ++i) {
      changed |= g_actions[i].control != g_actions[i].standard;
      const bool waiting = i == g_waiting;
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted(g_actions[i].label);
      ImGui::SameLine(252 * s);
      ImGui::BeginDisabled(!usable);
      if (waiting) ImGui::PushStyleColor(ImGuiCol_Button, Accent());
      ImGui::PushID(i);
      if (ImGui::Button(waiting ? "Press a button…" : ControlName(g_actions[i].control), {144 * s, 0})) g_waiting = waiting ? -1 : i;
      ImGui::PopID();
      if (waiting) ImGui::PopStyleColor();
      ImGui::EndDisabled();
    }
    ImGui::Spacing();
    ImGui::BeginDisabled(!changed);
    if (ImGui::Button("Restore defaults", {140 * s, 30 * s})) {
      g_waiting = -1;
      for (Action& a : g_actions) a.control = a.standard;
      if (!SaveSettings()) g_message = "Couldn’t save the settings in " + g_data.string() + ".";
    }
    ImGui::EndDisabled();
    ImGui::SameLine(296 * s);
    if (ImGui::Button(g_waiting < 0 ? "Done###done" : "Cancel###done", {100 * s, 30 * s}) || escape) {
      if (g_waiting < 0) ImGui::CloseCurrentPopup();
      g_waiting = -1;
    }
    ImGui::EndPopup();
  }
  ImGui::PopStyleVar();
}

void Draw(float s, SDL_Texture* picture, float picture_w, float picture_h, ImFont* font) {
  const ImGuiViewport* view = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(view->Pos);
  ImGui::SetNextWindowSize(view->Size);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
  ImGui::Begin("launcher", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
  ImGui::PopStyleVar();
  ImDrawList* list = ImGui::GetWindowDrawList();
  const float w = kWidth * s, h = kPicture * s, fade = kHeaderFade * s;
  if (picture) {  // fills the area, keeping the picture's proportions
    const float k = std::max(w / picture_w, h / picture_h), x = (picture_w - w / k) / 2 / picture_w, y = (picture_h - h / k) / 2 / picture_h;
    list->AddImage(ImTextureRef(picture), {0, 0}, {w, h}, {x, y}, {1 - x, 1 - y});
  }
  list->AddRectFilledMultiColor({0, h - fade}, {w, h + 1}, kClear, kClear, kBackground, kBackground);

  const char* titles[2] = {"Display", "Graphics and controller"};
  float y[2];
  for (int c = 0; c < 2; ++c) {
    ImGui::PushFont(font, 18 * s);
    ImGui::SetCursorPos({(24 + float(c) * 364) * s, (kPicture + 18) * s});
    ImGui::TextUnformatted(titles[c]);
    ImGui::PopFont();
    y[c] = kPicture + 54;
  }
  for (Option& o : g_options) {
    const float x = 24 + float(o.column) * 364, line = y[o.column];
    y[o.column] += 34;
    ImGui::SetCursorPos({x * s, (line + 5) * s});
    ImGui::TextUnformatted(o.label.c_str());
    if (!std::strcmp(o.key, "controller") && Button("Buttons…", {(x + 72) * s, line * s}, {74 * s, 26 * s}, !g_busy && Value("controller") != -1, false)) {
      g_open_buttons = true;
    }
    ImGui::SetCursorPos({(x + 152) * s, line * s});
    ImGui::SetNextItemWidth(176 * s);
    ImGui::BeginDisabled(g_busy || (!std::strcmp(o.key, "window") && Value("fullscreen")) || (!std::strcmp(o.key, "whole") && Value("stretch")));
    if (ImGui::BeginCombo(("##" + o.label).c_str(), o.choices[size_t(o.selected)].label.c_str(), ImGuiComboFlags_HeightLargest)) {
      for (int i = 0; i < int(o.choices.size()); ++i) {
        if (ImGui::Selectable(o.choices[size_t(i)].label.c_str(), i == o.selected)) {
          o.selected = i;
          NameSizes();
          if (!SaveSettings()) g_message = "Couldn’t save the settings in " + g_data.string() + ".";
        }
        if (i == o.selected) ImGui::SetItemDefaultFocus();
      }
      ImGui::EndCombo();
    }
    ImGui::EndDisabled();
  }

  const float bottom = Bottom();
  if (Button("About", {632 * s, (kPicture + 16) * s}, {84 * s, 26 * s}, !g_busy, false)) ImGui::OpenPopup("about");
  About(s, font);
  if (g_open_buttons) ImGui::OpenPopup("buttons");
  g_open_buttons = false;
  Buttons(s, font);
  const string status = g_busy              ? "Importing game files…"
                        : !g_message.empty() ? g_message
                        : !g_ready           ? "Import your Corum III game folder to play (English full-rip version)."
                        : g_music            ? "Ready to play"
                                             : "Ready to play, without music: the game files have no Music folder.";
  ImGui::SetCursorPos({24 * s, (bottom + (g_message.empty() && (g_music || !g_ready) ? 8 : 0)) * s});
  ImGui::PushTextWrapPos(428 * s);
  ImGui::PushStyleColor(ImGuiCol_Text, !g_busy && !g_message.empty() ? IM_COL32(255, 140, 115, 255) : IM_COL32(235, 235, 240, 255));
  ImGui::TextUnformatted(status.c_str());
  ImGui::PopStyleColor();
  ImGui::PopTextWrapPos();
  if (Button(g_ready ? "Replace files…" : "Import game files…", {440 * s, bottom * s}, {150 * s, 34 * s}, !g_busy, !g_ready)) {
    SDL_ShowOpenFolderDialog(Chosen, nullptr, g_window, g_beside.c_str(), false);
  }
  if (Button("Play", {602 * s, bottom * s}, {114 * s, 34 * s}, g_ready && !g_busy, g_ready)) Play();
  if (g_ready && ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere(-1);
  ImGui::End();
}

void Style(float s) {
  ImGuiStyle& style = ImGui::GetStyle();
  style = ImGuiStyle();
  ImGui::StyleColorsDark();
  style.WindowPadding = {10, 8};
  style.WindowBorderSize = 0;
  style.FrameRounding = style.PopupRounding = 6;
  style.FramePadding = {9, 5};
  style.ItemSpacing = {8, 6};
  style.ScaleAllSizes(s);
  style.FontSizeBase = 15 * s;
  auto set = [&](ImGuiCol which, ImU32 colour) { style.Colors[which] = ImGui::ColorConvertU32ToFloat4(colour); };
  set(ImGuiCol_WindowBg, kBackground);
  set(ImGuiCol_PopupBg, IM_COL32(38, 37, 48, 255));
  set(ImGuiCol_FrameBg, IM_COL32(56, 54, 70, 255));
  set(ImGuiCol_FrameBgHovered, IM_COL32(70, 68, 86, 255));
  set(ImGuiCol_Button, IM_COL32(56, 54, 70, 255));
  set(ImGuiCol_ButtonHovered, IM_COL32(70, 68, 86, 255));
  set(ImGuiCol_Header, Accent(0.8f));
  set(ImGuiCol_HeaderHovered, Accent());
  set(ImGuiCol_HeaderActive, Accent(0.7f));
  set(ImGuiCol_TextLink, IM_COL32(255, 160, 80, 255));
  set(ImGuiCol_ModalWindowDimBg, IM_COL32(0, 0, 0, 150));
  set(ImGuiCol_NavCursor, IM_COL32(255, 255, 255, 200));
}

void SavePicture(const char* path) {  // CORUM_LAUNCHER_PICTURE, for tests
  if (SDL_Surface* surface = SDL_RenderReadPixels(g_renderer, nullptr)) {
    SDL_SaveBMP(surface, path);
    SDL_DestroySurface(surface);
  }
}

// --game=folder: becomes the game at once, with its messages in corum3.log. Exit codes 20 and 21 are explained in recomplauncher.json.
int PlayNow(const fs::path& given) {
  std::error_code ec;
  fs::create_directories(g_saves, ec);
  if (std::freopen((g_data / "corum3.log").c_str(), "w", stderr)) std::setvbuf(stderr, nullptr, _IONBF, 0);
  const fs::path game = Find(given);
  if (game.empty() || !fs::exists(game / "Corum3.exe", ec) || Item(game, "data").empty()) {  // the program looks for this exact name
    std::fputs("The game files were not found.\n", stderr);
    return 20;
  }
  if (!Ready(game)) {
    std::fputs("This is another version of the game.\n", stderr);
    return 21;
  }
  const string program = (g_app / "usr/bin/corum3").string();
  execl(program.c_str(), program.c_str(), game.c_str(), nullptr);
  std::perror(program.c_str());
  return 1;
}

}  // namespace

int main(int argc, char** argv) {
  g_app = fs::read_symlink("/proc/self/exe").parent_path();
  g_data = UserFolder("XDG_DATA_HOME", ".local/share") / kName;
  const char* given = std::getenv("RECOMPLAUNCHER_DATA");
  if (given && *given) g_data = given;  // everything the game writes goes there
  g_game = g_data / "CORUM3";
  g_saves = g_data / "userdata";
  if (const char* image = std::getenv("APPIMAGE")) g_beside = fs::path(image).parent_path();
  setenv("CORUM_USER", g_saves.c_str(), given && *given);
  for (int i = 1; i < argc; ++i) {
    if (!std::strncmp(argv[i], "--game=", 7)) return PlayNow(argv[i] + 7);
  }
  if (argc > 1) {
    const string game = (g_app / "usr/bin/corum3").string(), folder = g_game.string();
    const char* what = std::strcmp(argv[1], "--play") ? argv[1] : folder.c_str();
    execl(game.c_str(), game.c_str(), what, nullptr);
    std::perror(game.c_str());
    return 1;
  }

  SDL_SetHint(SDL_HINT_APP_ID, "corum3");
  SDL_SetHint(SDL_HINT_APP_NAME, kName);
  SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");
  SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");  // the click that activates the window counts too
  if (!SDL_Init(SDL_INIT_VIDEO)) {
    std::fprintf(stderr, "%s: no screen to open a window on: %s\n", kName, SDL_GetError());
    return 1;
  }
  SDL_InitSubSystem(SDL_INIT_GAMEPAD);
  LoadSettings();
  CheckFiles();

  const float height = Bottom() + 60;
  float content = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
  if (content <= 0) content = 1;
  // On Wayland window sizes are already in scaled units; on X11 they are pixels.
  const string driver = SDL_GetCurrentVideoDriver();
  const float units = driver == "wayland" ? 1 : content;
  g_window = SDL_CreateWindow(kName, int(kWidth * units), int(height * units), SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN);
  g_renderer = g_window ? SDL_CreateRenderer(g_window, nullptr) : nullptr;
  if (g_window && !g_renderer) g_renderer = SDL_CreateRenderer(g_window, SDL_SOFTWARE_RENDERER);
  if (!g_renderer) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kName, SDL_GetError(), g_window);
    return 1;
  }
  SDL_SetRenderVSync(g_renderer, 1);
  int icon_w = 0, icon_h = 0;
  if (stbi_uc* icon = stbi_load((g_app / "corum3.png").c_str(), &icon_w, &icon_h, nullptr, 4)) {
    SDL_Surface* surface = SDL_CreateSurfaceFrom(icon_w, icon_h, SDL_PIXELFORMAT_RGBA32, icon, icon_w * 4);
    SDL_SetWindowIcon(g_window, surface);
    SDL_DestroySurface(surface);
    stbi_image_free(icon);
  }
  float picture_w = 1, picture_h = 1;
  SDL_Texture* picture = LoadPicture(g_app / "usr/share/corum3/header.jpg", &picture_w, &picture_h);

  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
  ImGui_ImplSDL3_InitForSDLRenderer(g_window, g_renderer);
  ImGui_ImplSDLRenderer3_Init(g_renderer);
  ImFont* font = io.Fonts->AddFontFromFileTTF((g_app / "usr/share/corum3/Roboto-Medium.ttf").c_str());
  float styled = 0;
  SDL_ShowWindow(g_window);

  SDL_Joystick* test_joystick = nullptr;
  if (const char* test_pad = std::getenv("CORUM_LAUNCHER_PAD")) {  // a made-up controller of this name
    SDL_VirtualJoystickDesc pad;
    SDL_INIT_INTERFACE(&pad);
    pad.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    pad.naxes = SDL_GAMEPAD_AXIS_COUNT;
    pad.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    pad.vendor_id = 0x8bad;
    pad.product_id = 1;
    pad.name = test_pad;
    test_joystick = SDL_OpenJoystick(SDL_AttachVirtualJoystick(&pad));
    if (!test_joystick) std::fprintf(stderr, "%s\n", SDL_GetError());
  }
  // For tests: opens the Buttons window, waits for the first action's button, and presses this one (SDL3's number).
  const char* test_button = std::getenv("CORUM_LAUNCHER_BUTTONS");
  const char* test_picture = std::getenv("CORUM_LAUNCHER_PICTURE");
  if (const char* test_import = std::getenv("CORUM_LAUNCHER_IMPORT")) StartImport(test_import);
  for (int frames = 0, active = 0; ;) {
    SDL_Event event;
    bool any = active > 0 && !g_playing ? SDL_PollEvent(&event) : SDL_WaitEventTimeout(&event, 250);
    bool quit = false;
    for (; any; any = SDL_PollEvent(&event)) {
      active = 10;  // a few frames, so hover and menus settle
      if (g_playing) continue;
      ImGui_ImplSDL3_ProcessEvent(&event);
      if (event.type == SDL_EVENT_GAMEPAD_ADDED || event.type == SDL_EVENT_GAMEPAD_REMOVED) FindControllers();
      ButtonEvent(event);
      if (event.type == SDL_EVENT_DROP_FILE && event.drop.data) StartImport(event.drop.data);
      if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) quit = true;
    }
    if (quit && !g_busy) break;
    if (auto path = Take(g_chosen)) StartImport(*path);
    if (auto error = Take(g_dialog_error)) g_message = *error;
    if (auto result = Take(g_import_result)) {
      g_message = *result;
      g_busy = false;
      CheckFiles();
      LoadSettings();
    }
    if (auto code = Take(g_game_code)) {
      if (*code == 0) break;
      g_message = "The game stopped unexpectedly. Its log is in " + g_data.string() + ".";
      g_playing = false;
      SDL_InitSubSystem(SDL_INIT_GAMEPAD);
      SDL_ShowWindow(g_window);
      SDL_RaiseWindow(g_window);
    }
    if (g_playing) continue;
    --active;
    // The window's own units: what it was made with, whatever the screen's scale.
    int window_w = 0, window_h = 0;
    SDL_GetWindowSize(g_window, &window_w, &window_h);
    const float s = float(window_w) / kWidth;
    if (s != styled) Style(styled = s);
    SetNavigation();
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    Draw(s, picture, picture_w, picture_h, font);
    ImGui::Render();
    SDL_SetRenderScale(g_renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
    const ImVec4 back = ImGui::ColorConvertU32ToFloat4(kBackground);
    SDL_SetRenderDrawColorFloat(g_renderer, back.x, back.y, back.z, 1);
    SDL_RenderClear(g_renderer);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), g_renderer);
    if (test_picture && ++frames % 10 == 0) SavePicture(test_picture);
    if (test_button && test_joystick) {
      static int step = 0;
      ++step;
      if (step == 10) g_open_buttons = true;
      if (step == 14) g_waiting = 0;
      if (step == 20 || step == 26) SDL_SetJoystickVirtualButton(test_joystick, std::atoi(test_button), step == 20);
      active = 10;
    }
    SDL_RenderPresent(g_renderer);
  }
  SDL_Quit();
  return 0;
}
