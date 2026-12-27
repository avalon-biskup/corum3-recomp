// The launcher on Windows: the After Burner Climax launcher's design with this game's options (see launcher/mac),
// import of the player's own game files, and Play.
#ifndef UNICODE
#define UNICODE
#endif
#include <windows.h>
#include <bcrypt.h>
#include <commctrl.h>
#include <objidl.h>
#include <gdiplus.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <uxtheme.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using std::string, std::wstring;

namespace {

fs::path Root() {
  wchar_t path[32768];
  GetModuleFileNameW(nullptr, path, 32768);
  return fs::path(path).parent_path();
}
const wchar_t kName[] = L"Corum III";
const char kExeSha1[] = "36bdaf2d8487d2978ae034d46fc80038bdd57da1";  // the Corum3.exe the program was translated from
constexpr COLORREF kAccent = RGB(204, 102, 20), kBackground = RGB(15, 15, 15);
constexpr int kHeaderFade = 90;
// Everything stays in the program's own folder, or in the one RecompLauncher gives.
fs::path DataFolder() {
  const wchar_t* given = _wgetenv(L"RECOMPLAUNCHER_DATA");
  return given && *given ? fs::path(given) : Root();
}
const fs::path g_app = Root(), g_data = DataFolder(), g_beside, g_game = g_data / L"CORUM3", g_saves = g_data / L"userdata";

// ------------------------------------------------------------------ settings
// userdata/settings.txt, "key=number" lines read by read_settings in runtime/user.c.
struct Choice {
  wstring label;
  int value;
};
struct Option {
  wstring label;
  const char* key;
  int column;
  std::vector<Choice> choices;
  int selected;  // at first: the choice on the first run
  HWND combo = nullptr;
};
std::vector<Option> g_options = {
    {L"Aspect ratio", "width", 0, {{L"4:3", 640}, {L"16:10", 768}, {L"16:9", 848}}, 0},
    {L"Mode", "fullscreen", 0, {{L"Window", 0}, {L"Full screen", 1}}, 0},
    {L"Window size", "window", 0, {{L"", 480}, {L"", 720}, {L"", 960}, {L"", 1200}, {L"", 1440}}, 2},
    {L"Other screen shapes", "stretch", 0, {{L"Black bars", 0}, {L"Stretch", 1}}, 0},
    {L"Pixels", "smooth", 1, {{L"Sharp", 0}, {L"Smooth", 1}}, 0},
    {L"Whole-number scaling", "whole", 1, {{L"Off", 0}, {L"On", 1}}, 0},
    {L"VSync", "vsync", 1, {{L"Off", 0}, {L"On", 1}}, 0},
    {L"Controller", "controller", 1, {{L"Automatic", 0}, {L"Off", -1}}, 0},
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
  for (Choice& c : Get("window").choices) c.label = std::to_wstring(Value("width") * c.value / 480) + L" × " + std::to_wstring(c.value);
}
// The connected controllers: a value stands for the maker and model (runtime/pad.c). A chosen one stays in the list when it isn't connected.
void ListControllers(const std::vector<Choice>& connected, int chosen) {
  Option& o = Get("controller");
  o.choices.resize(2);
  auto has = [&](int value) { return std::any_of(o.choices.begin(), o.choices.end(), [&](const Choice& c) { return c.value == value; }); };
  for (const Choice& c : connected) {
    if (!has(c.value)) o.choices.push_back(c);
  }
  if (!has(chosen)) o.choices.push_back({L"Not connected", chosen});
  for (int i = 0; i < int(o.choices.size()); ++i) {
    if (o.choices[size_t(i)].value == chosen) o.selected = i;
  }
}
std::vector<Choice> g_controllers;
// What a controller button can do in the game: SDL2's button numbers, or 30 and 31 for the triggers. The left stick and the D-pad always move (runtime/pad.c).
struct Action {
  const char* key;
  const wchar_t* label;
  int standard, control;
};
Action g_actions[] = {
    {"pad_act", L"Attack, talk, confirm", 0, 0},
    {"pad_back", L"Go back", 1, 1},
    {"pad_c", L"C key", 2, 2},
    {"pad_s", L"S key", 3, 3},
    {"pad_menu", L"Menu", 6, 6},
    {"pad_status", L"Show or hide the status display", 4, 4},
    {"pad_item1", L"Quick item 1", 9, 9},
    {"pad_item2", L"Quick item 2", 10, 10},
    {"pad_item3", L"Quick item 3", 30, 30},
    {"pad_item4", L"Quick item 4", 31, 31},
    {"pad_item5", L"Quick item 5", 8, 8},
};
constexpr int kActions = int(std::size(g_actions));
int g_waiting = -1;  // the action that takes the next button pressed
const wchar_t* ControlName(int control) {  // as on an Xbox controller
  switch (control) {
    case 0: return L"A";
    case 1: return L"B";
    case 2: return L"X";
    case 3: return L"Y";
    case 4: return L"Back";
    case 6: return L"Start";
    case 7: return L"Left stick click";
    case 8: return L"Right stick click";
    case 9: return L"LB";
    case 10: return L"RB";
    case 15: return L"Extra button";
    case 16: return L"Paddle 1";
    case 17: return L"Paddle 2";
    case 18: return L"Paddle 3";
    case 19: return L"Paddle 4";
    case 20: return L"Touchpad";
    case 30: return L"LT";
    case 31: return L"RT";
  }
  return L"None";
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

// ------------------------------------------------------------------ window
enum { kPlay = 100, kImport, kAbout, kButtons, kDefaults, kFirstOption = 200, kFirstAction = 300 };
constexpr UINT kDone = WM_APP + 1, kGameEnded = WM_APP + 2, kControllers = WM_APP + 3, kPress = WM_APP + 4;
HWND g_buttons = nullptr, g_buttons_hint, g_action_buttons[kActions], g_defaults, g_done, g_open_buttons;  // the Buttons window
HWND g_window, g_status, g_play, g_import;
HFONT g_font, g_bold;
HBRUSH g_back;
Gdiplus::Image* g_header = nullptr;
double g_scale = 1;
bool g_busy = false, g_ready = false, g_music = true;
wstring g_message;

int S(int v) { return int(v * g_scale + 0.5); }
string Sha1(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) return {};
  BCRYPT_ALG_HANDLE algorithm = nullptr;
  BCRYPT_HASH_HANDLE hash = nullptr;
  string text;
  if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA1_ALGORITHM, nullptr, 0) >= 0 &&
      BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) >= 0) {
    std::vector<char> buffer(1 << 20);
    while (file.read(buffer.data(), std::streamsize(buffer.size())), file.gcount() > 0) {
      BCryptHashData(hash, reinterpret_cast<PUCHAR>(buffer.data()), ULONG(file.gcount()), 0);
    }
    UCHAR digest[20];
    BCryptFinishHash(hash, digest, 20, 0);
    for (UCHAR b : digest) {
      text += "0123456789abcdef"[b >> 4];
      text += "0123456789abcdef"[b & 15];
    }
  }
  if (hash) BCryptDestroyHash(hash);
  if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
  return text;
}
// Runs the game to its end. Returns its exit code, or -1. Without a folder, the game uses the CORUM3 next to it.
long Run(const fs::path& game = {}) {
  const fs::path program = g_app / L"corum3.exe";
  wstring line = L"\"" + program.wstring() + L"\"";
  STARTUPINFOW start{};
  start.cb = sizeof(start);
  HANDLE log = INVALID_HANDLE_VALUE;
  if (!game.empty()) {
    wstring folder = fs::absolute(game).wstring();
    if (folder.back() == L'\\') folder += L'.';  // a backslash would escape the closing quote
    line += L" \"" + folder + L"\"";
    std::error_code ec;
    fs::create_directories(g_saves, ec);
    SetEnvironmentVariableW(L"CORUM_USER", g_saves.c_str());
    SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
    log = CreateFileW((g_data / L"corum3.log").c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (log != INVALID_HANDLE_VALUE) {
      start.dwFlags |= STARTF_USESTDHANDLES;
      start.hStdOutput = start.hStdError = log;
    }
  }
  PROCESS_INFORMATION process{};
  const BOOL started = CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, log != INVALID_HANDLE_VALUE, 0, nullptr, g_app.c_str(), &start, &process);
  if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
  if (!started) return -1;
  AllowSetForegroundWindow(process.dwProcessId);
  WaitForSingleObject(process.hProcess, INFINITE);
  DWORD code = 1;
  GetExitCodeProcess(process.hProcess, &code);
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return long(code & 0x7FFFFFFF);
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
wstring Import(const fs::path& source) {
  std::error_code ec;
  const fs::path game = Find(source), staging = g_data / "import-temporary", old = g_data / "import-old";
  if (game.empty()) return L"No Corum3.exe found there. Choose the game’s folder; if it’s a .zip or .rar archive, extract it first.";
  if (!Ready(game)) return L"This is another version of the game. This app needs the English one, “Full-rip With an English Translation”.";
  if (Item(game, "data").empty()) return L"The Data folder is missing there. Copy the whole game.";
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
      return L"Couldn’t copy the game files. Is there enough free space?";
    }
    fs::remove_all(old, ignored);
    if (fs::exists(fs::symlink_status(g_game, ignored))) fs::rename(g_game, old, ec);
    if (!ec) fs::rename(staging, g_game, ec);
    if (ec) {
      if (!fs::exists(g_game, ignored)) fs::rename(old, g_game, ignored);
      fs::remove_all(staging, ignored);
      return L"Couldn’t put the game files in place: is the folder read-only?";
    }
    fs::remove_all(old, ignored);
  }
  if (!_wgetenv(L"RECOMPLAUNCHER")) BringSaves({g_beside, game.parent_path()});  // it carries saves over itself
  return {};
}

fs::path Choose() {
  fs::path chosen;
  IFileOpenDialog* dialog = nullptr;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog, reinterpret_cast<void**>(&dialog)))) {
    return chosen;
  }
  DWORD options = 0;
  dialog->GetOptions(&options);
  dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_PICKFOLDERS);
  dialog->SetTitle(L"Choose your Corum III folder: the one with Corum3.exe, Data and Music");
  IShellItem* item = nullptr;
  if (SUCCEEDED(dialog->Show(g_window)) && SUCCEEDED(dialog->GetResult(&item))) {
    PWSTR path = nullptr;
    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
      chosen = path;
      CoTaskMemFree(path);
    }
    item->Release();
  }
  dialog->Release();
  return chosen;
}

// ------------------------------------------------------------------ behaviour
void Refresh() {
  EnableWindow(g_play, g_ready && !g_busy);
  EnableWindow(g_import, !g_busy);
  SetWindowTextW(g_import, g_ready ? L"Replace files…" : L"Import game files…");
  const wchar_t* status = g_busy               ? L"Importing game files…"
                          : !g_message.empty() ? g_message.c_str()
                          : !g_ready           ? L"Import your Corum III game folder to play (English full-rip version)."
                          : g_music            ? L"Ready to play"
                                               : L"Ready to play, without music: the game files have no Music folder.";
  SetWindowTextW(g_status, status);
  EnableWindow(Get("window").combo, !Value("fullscreen"));
  EnableWindow(Get("whole").combo, !Value("stretch"));
  EnableWindow(g_open_buttons, Value("controller") != -1);
  InvalidateRect(g_status, nullptr, TRUE);
}

void ShowChoices() {
  NameSizes();
  for (Option& o : g_options) {
    SendMessageW(o.combo, CB_RESETCONTENT, 0, 0);
    for (const Choice& c : o.choices) SendMessageW(o.combo, CB_ADDSTRING, 0, LPARAM(c.label.c_str()));
    SendMessageW(o.combo, CB_SETCURSEL, WPARAM(o.selected), 0);
  }
}
void CheckFiles() {
  g_ready = Ready(g_game);
  g_music = HasMusic(g_game);
}
void Save() {
  if (!SaveSettings()) g_message = L"Couldn’t save the settings: is the game folder read-only?";
}

void StartImport(const fs::path& source) {
  if (source.empty() || g_busy) return;
  g_busy = true;
  g_message.clear();
  Refresh();
  std::thread([source] { PostMessageW(g_window, kDone, 0, LPARAM(new wstring(Import(source)))); }).detach();
}

// Asks the game program which controllers are connected, now and whenever that changes: "id name" lines, then an empty line.
// Between Listen(true) and Listen(false) it also tells the buttons pressed: "! id control".
HANDLE g_watch = nullptr, g_watch_input = nullptr;
void WatchControllers() {
  SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
  HANDLE input = nullptr, output = nullptr, write = nullptr;
  if (g_watch || !CreatePipe(&input, &g_watch_input, &inherit, 0)) return;
  if (!CreatePipe(&output, &write, &inherit, 0)) {
    CloseHandle(input);
    CloseHandle(g_watch_input);
    return;
  }
  SetHandleInformation(g_watch_input, HANDLE_FLAG_INHERIT, 0);
  SetHandleInformation(output, HANDLE_FLAG_INHERIT, 0);
  STARTUPINFOW start{};
  start.cb = sizeof(start);
  start.dwFlags = STARTF_USESTDHANDLES;
  start.hStdInput = input;
  start.hStdOutput = start.hStdError = write;
  const fs::path program = g_app / L"corum3.exe";
  wstring line = L"\"" + program.wstring() + L"\" --controllers";
  PROCESS_INFORMATION process{};
  const BOOL started = CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, TRUE, 0, nullptr, g_app.c_str(), &start, &process);
  CloseHandle(input);
  CloseHandle(write);
  if (!started) {
    CloseHandle(output);
    CloseHandle(g_watch_input);
    return;
  }
  CloseHandle(process.hThread);
  g_watch = process.hProcess;
  std::thread([output] {
    string text;  // the current line
    auto* list = new std::vector<Choice>;
    char buffer[1024];
    for (DWORD n = 0; ReadFile(output, buffer, sizeof(buffer), &n, nullptr) && n;) {
      for (DWORD i = 0; i < n; ++i) {
        if (buffer[i] != '\n') {
          if (buffer[i] != '\r') text += buffer[i];
          continue;
        }
        const size_t space = text.find(' ');
        int controller = 0, control = 0;
        if (text.empty()) {
          PostMessageW(g_window, kControllers, 0, LPARAM(list));
          list = new std::vector<Choice>;
        } else if (std::sscanf(text.c_str(), "! %d %d", &controller, &control) == 2) {
          PostMessageW(g_window, kPress, WPARAM(control), LPARAM(controller));
        } else if (space != string::npos) {
          wchar_t name[128] = L"";
          MultiByteToWideChar(CP_UTF8, 0, text.c_str() + space + 1, -1, name, 128);
          list->push_back({name, std::atoi(text.c_str())});
        }
        text.clear();
      }
    }
    delete list;
    CloseHandle(output);
  }).detach();
}
void Listen(bool on) {
  DWORD n = 0;
  if (g_watch) WriteFile(g_watch_input, on ? "+" : "-", 1, &n, nullptr);
}
void StopWatching() {
  if (!g_watch) return;
  CloseHandle(g_watch_input);  // the program ends when its input closes
  if (WaitForSingleObject(g_watch, 2000) != WAIT_OBJECT_0) TerminateProcess(g_watch, 0);
  CloseHandle(g_watch);
  g_watch = nullptr;
}

void Play() {
  if (!g_ready || g_busy) return;
  g_message.clear();
  Save();
  ShowWindow(g_window, SW_HIDE);
  StopWatching();  // the controller is the game's now
  std::thread([] {
    PostMessageW(g_window, kGameEnded, WPARAM(Run(g_data == g_app ? fs::path() : g_game)), 0);
  }).detach();
}

void DrawButton(const DRAWITEMSTRUCT& d) {
  const bool waiting = g_waiting >= 0 && d.CtlID == UINT(kFirstAction + g_waiting);
  const bool main = d.hwndItem == (g_ready ? g_play : g_import) || waiting, off = d.itemState & ODS_DISABLED;
  const COLORREF fill = off ? RGB(48, 46, 60) : main ? kAccent : RGB(66, 64, 82);
  FillRect(d.hDC, &d.rcItem, g_back);
  HBRUSH brush = CreateSolidBrush(d.itemState & ODS_SELECTED ? RGB(GetRValue(fill) * 3 / 4, GetGValue(fill) * 3 / 4, GetBValue(fill) * 3 / 4) : fill);
  HGDIOBJ old_brush = SelectObject(d.hDC, brush), old_pen = SelectObject(d.hDC, GetStockObject(NULL_PEN));
  RoundRect(d.hDC, d.rcItem.left, d.rcItem.top, d.rcItem.right, d.rcItem.bottom, S(12), S(12));
  SelectObject(d.hDC, old_brush);
  SelectObject(d.hDC, old_pen);
  DeleteObject(brush);
  wchar_t text[64];
  GetWindowTextW(d.hwndItem, text, 64);
  SetBkMode(d.hDC, TRANSPARENT);
  SetTextColor(d.hDC, off ? RGB(130, 130, 140) : RGB(255, 255, 255));
  RECT r = d.rcItem;
  DrawTextW(d.hDC, text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  if (d.itemState & ODS_FOCUS) {
    InflateRect(&r, -S(4), -S(4));
    DrawFocusRect(d.hDC, &r);
  }
}

void Paint(HDC dc) {
  Gdiplus::Graphics g(dc);
  g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
  const int w = S(740), h = S(416), fade = S(kHeaderFade);
  if (g_header && g_header->GetLastStatus() == Gdiplus::Ok) {
    // Fills the area, keeping the picture's proportions.
    const double iw = g_header->GetWidth(), ih = g_header->GetHeight(), k = std::max(w / iw, h / ih);
    g.SetClip(Gdiplus::Rect(0, 0, w, h));
    g.DrawImage(g_header, Gdiplus::RectF(float((w - iw * k) / 2), float((h - ih * k) / 2), float(iw * k), float(ih * k)));
    g.ResetClip();
  }
  const Gdiplus::Color back(255, GetRValue(kBackground), GetGValue(kBackground), GetBValue(kBackground));
  const Gdiplus::Color clear(0, GetRValue(kBackground), GetGValue(kBackground), GetBValue(kBackground));
  Gdiplus::LinearGradientBrush gradient(Gdiplus::Point(0, h - fade - 1), Gdiplus::Point(0, h), clear, back);
  g.FillRectangle(&gradient, 0, h - fade, w, fade);
}

HRESULT CALLBACK OpenLink(HWND, UINT message, WPARAM, LPARAM link, LONG_PTR) {
  if (message == TDN_HYPERLINK_CLICKED) ShellExecuteW(nullptr, L"open", reinterpret_cast<const wchar_t*>(link), nullptr, nullptr, SW_SHOWNORMAL);
  return S_OK;
}
void About() {
  TASKDIALOGCONFIG dialog{};
  dialog.cbSize = sizeof(dialog);
  dialog.hwndParent = g_window;
  dialog.hInstance = GetModuleHandleW(nullptr);
  dialog.dwFlags = TDF_ENABLE_HYPERLINKS | TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
  dialog.dwCommonButtons = TDCBF_OK_BUTTON;
  dialog.pszWindowTitle = L"About Corum III";
  dialog.pszMainIcon = MAKEINTRESOURCEW(1);
  dialog.pszMainInstruction = kName;
  dialog.pszContent = L"The 1999 game as a native program, rebuilt by static recompilation.\n\n"
                      L"<a href=\"https://github.com/avalon-biskup/corum3-recomp\">github.com/avalon-biskup/corum3-recomp</a>\n\n"
                      L"A fan project. Corum III is © 1999 Hicom Entertainment.";
  dialog.pfCallback = OpenLink;
  TaskDialogIndirect(&dialog, nullptr, nullptr, nullptr);
}

// The Buttons window: what each controller button does. Click an action's button, then press the new one.
HWND AddTo(HWND parent, const wchar_t* kind, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id, HFONT font) {
  HWND control = CreateWindowExW(0, kind, text, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h), parent,
                                 HMENU(INT_PTR(id)), GetModuleHandleW(nullptr), nullptr);
  SendMessageW(control, WM_SETFONT, WPARAM(font), TRUE);
  return control;
}
void RefreshButtons() {
  if (!g_buttons) return;
  const bool usable = Usable(0);
  if (!usable) g_waiting = -1;
  bool changed = false;
  for (int i = 0; i < kActions; ++i) {
    changed |= g_actions[i].control != g_actions[i].standard;
    SetWindowTextW(g_action_buttons[i], i == g_waiting ? L"Press a button…" : ControlName(g_actions[i].control));
    EnableWindow(g_action_buttons[i], usable);
    InvalidateRect(g_action_buttons[i], nullptr, TRUE);
  }
  EnableWindow(g_defaults, changed);
  SetWindowTextW(g_done, g_waiting < 0 ? L"Done" : L"Cancel");
  SetWindowTextW(g_buttons_hint, usable ? L"Click a button here, then press the one you want on the controller. Names are as on an Xbox controller. The left stick and the D-pad always move."
                                        : L"Connect your controller to change its buttons.");
  InvalidateRect(g_buttons_hint, nullptr, TRUE);
}
LRESULT CALLBACK ButtonsProcedure(HWND window, UINT message, WPARAM w, LPARAM l) {
  switch (message) {
    case WM_CTLCOLORSTATIC:
      SetBkMode(HDC(w), TRANSPARENT);
      SetTextColor(HDC(w), RGB(235, 235, 240));
      return LRESULT(g_back);
    case WM_DRAWITEM: DrawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(l)); return TRUE;
    case WM_COMMAND: {
      const int id = LOWORD(w);
      if (id >= kFirstAction && id < kFirstAction + kActions) {
        g_waiting = g_waiting == id - kFirstAction ? -1 : id - kFirstAction;
      } else if (id == kDefaults) {
        g_waiting = -1;
        for (Action& a : g_actions) a.control = a.standard;
        Save();
        SetFocus(g_done);
      } else if (id == IDOK) {  // the Return key
        SendMessageW(GetFocus(), BM_CLICK, 0, 0);
        return 0;
      } else if (id == IDCANCEL) {  // Done, Cancel or the Escape key
        if (g_waiting < 0) {
          SendMessageW(window, WM_CLOSE, 0, 0);
          return 0;
        }
        g_waiting = -1;
      }
      RefreshButtons();
      return 0;
    }
    case WM_CLOSE:
      EnableWindow(g_window, TRUE);  // first, so it becomes the active window
      DestroyWindow(window);
      return 0;
    case WM_DESTROY:
      g_buttons = nullptr;
      g_waiting = -1;
      Listen(false);
      Refresh();
      return 0;
  }
  return DefWindowProcW(window, message, w, l);
}
void ShowButtons() {
  if (g_buttons) return;
  WNDCLASSEXW type{sizeof(type)};
  type.lpfnWndProc = ButtonsProcedure;
  type.hInstance = GetModuleHandleW(nullptr);
  type.hIcon = LoadIconW(type.hInstance, MAKEINTRESOURCEW(1));
  type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  type.hbrBackground = g_back;
  type.lpszClassName = L"Corum3Buttons";
  RegisterClassExW(&type);  // fails harmlessly the second time
  const int bottom = 92 + kActions * 34 + 10;
  const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
  RECT r{0, 0, S(420), S(bottom + 52)}, owner;
  AdjustWindowRect(&r, style, FALSE);
  GetWindowRect(g_window, &owner);
  const int width = r.right - r.left, height = r.bottom - r.top;
  g_buttons = CreateWindowExW(0, type.lpszClassName, L"Controller buttons", style, owner.left + (owner.right - owner.left - width) / 2,
                              std::max(0L, owner.top + (owner.bottom - owner.top - height) / 2), width, height, g_window, nullptr, type.hInstance, nullptr);
  if (!g_buttons) return;
  g_buttons_hint = AddTo(g_buttons, L"STATIC", L"", 0, 24, 18, 372, 64, 0, g_font);
  for (int i = 0; i < kActions; ++i) {
    AddTo(g_buttons, L"STATIC", g_actions[i].label, SS_CENTERIMAGE, 24, 92 + i * 34, 220, 26, 0, g_font);
    g_action_buttons[i] = AddTo(g_buttons, L"BUTTON", L"", BS_OWNERDRAW | WS_TABSTOP, 252, 92 + i * 34, 144, 26, kFirstAction + i, g_font);
  }
  g_defaults = AddTo(g_buttons, L"BUTTON", L"Restore defaults", BS_OWNERDRAW | WS_TABSTOP, 24, bottom, 140, 32, kDefaults, g_font);
  g_done = AddTo(g_buttons, L"BUTTON", L"Done", BS_OWNERDRAW | WS_TABSTOP, 296, bottom, 100, 32, IDCANCEL, g_font);
  RefreshButtons();
  EnableWindow(g_window, FALSE);
  ShowWindow(g_buttons, SW_SHOW);
  SetFocus(Usable(0) ? g_action_buttons[0] : g_done);
  Listen(true);
}

void SavePicture() {  // CORUM_LAUNCHER_PICTURE, for tests
  KillTimer(g_window, 1);
  HWND shown = g_buttons ? g_buttons : g_window;
  RECT r;
  GetWindowRect(shown, &r);
  HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
  HBITMAP picture = CreateCompatibleBitmap(screen, r.right - r.left, r.bottom - r.top);
  HGDIOBJ old = SelectObject(dc, picture);
  HDC window = GetDCEx(shown, nullptr, DCX_WINDOW | DCX_CACHE);
  BitBlt(dc, 0, 0, r.right - r.left, r.bottom - r.top, window, 0, 0, SRCCOPY);
  ReleaseDC(shown, window);
  SelectObject(dc, old);
  const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
  Gdiplus::Bitmap(picture, nullptr).Save(_wgetenv(L"CORUM_LAUNCHER_PICTURE"), &png, nullptr);
  DeleteObject(picture);
  DeleteDC(dc);
  ReleaseDC(nullptr, screen);
}

LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
  switch (message) {
    case WM_PAINT: {
      PAINTSTRUCT ps;
      Paint(BeginPaint(window, &ps));
      EndPaint(window, &ps);
      return 0;
    }
    case WM_TIMER:
      if (w == 1) {
        SavePicture();
      } else {
        KillTimer(window, 2);
        ShowButtons();
        SendMessageW(g_buttons, WM_COMMAND, kFirstAction, 0);
      }
      return 0;
    case WM_CTLCOLORSTATIC:
      SetBkMode(HDC(w), TRANSPARENT);
      SetTextColor(HDC(w), HWND(l) == g_status && !g_message.empty() ? RGB(255, 140, 115) : RGB(235, 235, 240));
      return LRESULT(g_back);
    case WM_DRAWITEM: DrawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(l)); return TRUE;
    case WM_COMMAND:
      if (LOWORD(w) >= kFirstOption && HIWORD(w) == CBN_SELCHANGE) {
        Option& o = g_options[size_t(LOWORD(w) - kFirstOption)];
        o.selected = int(SendMessageW(o.combo, CB_GETCURSEL, 0, 0));
        g_message.clear();
        Save();
        if (!std::strcmp(o.key, "width")) ShowChoices();
        Refresh();
      } else if (LOWORD(w) == kPlay || LOWORD(w) == IDOK) {
        Play();
      } else if (LOWORD(w) == kImport) {
        StartImport(Choose());
      } else if (LOWORD(w) == kAbout) {
        About();
      } else if (LOWORD(w) == kButtons) {
        ShowButtons();
      }
      return 0;
    case WM_DROPFILES: {
      wchar_t path[32768];
      if (DragQueryFileW(HDROP(w), 0, path, 32768)) StartImport(path);
      DragFinish(HDROP(w));
      return 0;
    }
    case kDone: {
      auto* error = reinterpret_cast<wstring*>(l);
      g_message = *error;
      delete error;
      g_busy = false;
      CheckFiles();
      LoadSettings();
      ShowChoices();
      Refresh();
      return 0;
    }
    case kGameEnded:
      if (w == 0) {
        DestroyWindow(window);
        return 0;
      }
      g_message = L"The game stopped unexpectedly. corum3.log, next to this program, says why.";
      Refresh();
      WatchControllers();
      ShowWindow(window, SW_SHOW);
      SetForegroundWindow(window);
      return 0;
    case kControllers: {
      auto* list = reinterpret_cast<std::vector<Choice>*>(l);
      g_controllers = std::move(*list);
      delete list;
      ListControllers(g_controllers, Value("controller"));
      ShowChoices();
      RefreshButtons();
      return 0;
    }
    case kPress:
      if (g_waiting < 0 || !Usable(int(l))) return 0;
      Assign(int(w), std::exchange(g_waiting, -1));
      Save();
      RefreshButtons();
      return 0;
    case WM_CLOSE:
      if (!g_busy) DestroyWindow(window);
      return 0;
    case WM_DESTROY:
      StopWatching();
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(window, message, w, l);
}

HWND Add(const wchar_t* kind, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id, HFONT font) {
  return AddTo(g_window, kind, text, style, x, y, w, h, id, font);
}

// --play [--game=folder]: starts the game at once, without the window. Exit codes 20 and 21 are explained in recomplauncher.json.
int PlayNow(const wstring& given) {
  const fs::path game = Find(given.empty() ? g_game : fs::path(given));
  if (game.empty() || Item(game, "data").empty()) return 20;
  if (!Ready(game)) return 21;
  return int(Run(game));
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
  bool play = false;
  wstring given;
  for (int i = 1; i < __argc; ++i) {
    const wstring word = __wargv[i];
    if (word == L"--play") play = true;
    if (word.starts_with(L"--game=")) given = word.substr(7);
  }
  if (play) return PlayNow(given);

  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES};
  InitCommonControlsEx(&controls);
  Gdiplus::GdiplusStartupInput input;
  ULONG_PTR gdiplus = 0;
  Gdiplus::GdiplusStartup(&gdiplus, &input, nullptr);
  HDC screen = GetDC(nullptr);
  g_scale = GetDeviceCaps(screen, LOGPIXELSX) / 96.0;
  ReleaseDC(nullptr, screen);

  g_back = CreateSolidBrush(kBackground);
  g_font = CreateFontW(-S(14), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
  g_bold = CreateFontW(-S(17), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
  g_header = Gdiplus::Image::FromFile((g_app / L"header.jpg").c_str());

  WNDCLASSEXW type{sizeof(type)};
  type.lpfnWndProc = Procedure;
  type.hInstance = instance;
  type.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
  type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  type.hbrBackground = g_back;
  type.lpszClassName = L"Corum3Launcher";
  RegisterClassExW(&type);

  int rows[2] = {0, 0};
  for (const Option& o : g_options) ++rows[o.column];
  const int bottom = 416 + 20 + 34 + std::max(rows[0], rows[1]) * 34 + 14;
  const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
  RECT r{0, 0, S(740), S(bottom + 60)};
  AdjustWindowRect(&r, style, FALSE);
  const int width = r.right - r.left, height = r.bottom - r.top;
  g_window = CreateWindowExW(WS_EX_ACCEPTFILES, type.lpszClassName, kName, style,
                             (GetSystemMetrics(SM_CXSCREEN) - width) / 2, std::max(0, (GetSystemMetrics(SM_CYSCREEN) - height) / 2),
                             width, height, nullptr, nullptr, instance, nullptr);

  const wchar_t* titles[2] = {L"Display", L"Graphics and controller"};
  int y[2];
  for (int c = 0; c < 2; ++c) {
    Add(L"STATIC", titles[c], 0, 24 + c * 364, 436, 200, 26, 0, g_bold);
    y[c] = 470;
  }
  for (size_t i = 0; i < g_options.size(); ++i) {
    Option& o = g_options[i];
    const int x = 24 + o.column * 364;
    const bool controller = !std::strcmp(o.key, "controller");
    Add(L"STATIC", o.label.c_str(), SS_CENTERIMAGE, x, y[o.column], controller ? 70 : 150, 26, 0, g_font);
    if (controller) g_open_buttons = Add(L"BUTTON", L"Buttons…", BS_OWNERDRAW | WS_TABSTOP, x + 72, y[o.column], 74, 26, kButtons, g_font);
    o.combo = Add(L"COMBOBOX", o.label.c_str(), CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, x + 152, y[o.column], 176, 260,
                  kFirstOption + int(i), g_font);
    if (controller) SendMessageW(o.combo, CB_SETDROPPEDWIDTH, WPARAM(S(300)), 0);
    SetWindowTheme(o.combo, L"DarkMode_CFD", nullptr);
    y[o.column] += 34;
  }
  Add(L"BUTTON", L"About", BS_OWNERDRAW | WS_TABSTOP, 632, 434, 84, 26, kAbout, g_font);
  g_status = Add(L"STATIC", L"", 0, 24, bottom + 2, 400, 44, 0, g_font);
  g_import = Add(L"BUTTON", L"", BS_OWNERDRAW | WS_TABSTOP, 440, bottom, 150, 34, kImport, g_font);
  g_play = Add(L"BUTTON", L"Play", BS_OWNERDRAW | WS_TABSTOP, 602, bottom, 114, 34, kPlay, g_font);

  CheckFiles();
  LoadSettings();
  ShowChoices();
  Refresh();
  ShowWindow(g_window, SW_SHOWNORMAL);
  WatchControllers();
  SetFocus(g_ready ? g_play : g_import);
  if (const wchar_t* test_import = _wgetenv(L"CORUM_LAUNCHER_IMPORT")) StartImport(test_import);
  if (_wgetenv(L"CORUM_LAUNCHER_PICTURE")) SetTimer(g_window, 1, _wgetenv(L"CORUM_LAUNCHER_BUTTONS") ? 6000 : 1500, nullptr);
  if (_wgetenv(L"CORUM_LAUNCHER_BUTTONS")) SetTimer(g_window, 2, 3000, nullptr);  // opens the Buttons window, waiting for the first action's button
  MSG message;
  while (GetMessageW(&message, nullptr, 0, 0) > 0) {
    if (!(g_buttons && IsDialogMessageW(g_buttons, &message)) && !IsDialogMessageW(g_window, &message)) {
      TranslateMessage(&message);
      DispatchMessageW(&message);
    }
  }
  delete g_header;
  Gdiplus::GdiplusShutdown(gdiplus);
  return 0;
}
