// The one entry the homebrew menu has for Black Ops III. The multiplayer and
// the zombies are programs of their own in sdmc:/bo3-nx/bin/, and a running
// one cannot start another (horizon::HandOver), so this one starts them: the
// player's choices go into .env, which the runtime reads at its start, and
// hbloader is told which program to load once this one returns. A title that
// asked for the other left next.txt, and the launcher
// carries on with it. The Android app's start screen and settings, on the
// libnx console.
#include "canvas.h"
#include "content.h"
#include "disc.h"
#include "kindness.h"
#include "report.h"
#include "scenery.h"
#include "update.h"
#include "../../runtime/switch/home.h"
#include "third_party/qrcodegen/qrcodegen.h"

#include <dirent.h>
#include <strings.h>
#include <switch.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#ifndef AW_NX_VERSION
#define AW_NX_VERSION "0"
#endif

namespace
{
    const char* EnvFile() { return home::At(".env"); }
    const char* NextFile() { return home::At("next.txt"); }
    const char* LaunchDataFile() { return home::At("launchdata.bin"); }
    const char* GameFolder() { return home::At("game"); }
    const char* DlcFolder() { return home::At("dlc"); }
    constexpr const char* kDefaultRelay = "mw3.yassin.app:3074";
    const char* Folder() { return home::At(""); }
    const char* LogFile() { return home::At("bo3.log"); }
    const char* PreviousLogFile() { return home::At("bo3-previous.log"); }
    // Where this build's faults are reported: its repository, given to CMake
    // (AW_NX_PROJECT_URL). None: the report is only written.
#ifndef AW_NX_PROJECT_URL
#define AW_NX_PROJECT_URL ""
#endif
    constexpr const char* kProjectUrl = AW_NX_PROJECT_URL;
    // The launcher itself, as the Homebrew Menu started it: what an update replaces.
#if defined(__SWITCH2__)
    std::string g_program = "sdmc:/switch/bo3-nx2.nro";
#else
    std::string g_program = "sdmc:/switch/bo3-nx/bo3-nx.nro";
#endif
    // The launcher's own lines in .env; the runtime reads only MW2_ ones, and
    // these become them at a start.
    constexpr const char* kLogKey = "BO3NX_LOG";
    // Started from the album, homebrew has about 0.4 GB; the game needs a
    // game's memory, 3.2 GB.
    constexpr u64 kLeastMemory = 1536ull << 20;
    constexpr u64 kContinueSeconds = 3;
#if defined(__SWITCH2__)
    constexpr const char* kPlatform = "Unofficial port for Nintendo Switch 2";
#else
    constexpr const char* kPlatform = "Unofficial port for Nintendo Switch";
#endif

    enum class Program { Multiplayer, Zombies };

    // In the folder's bin; failing that, in the other folder's (the game's
    // files at the root and its programs beside the launcher, or the reverse).
    // The zombies for several players on this console are programs of their own (runtime/split.h).
    const char* PathOf(Program program, int players = 1)
    {
        const char* name = program != Program::Zombies ? "bo3.nro" : players > 2 ? "bo3zm4.nro" : players > 1 ? "bo3zm2.nro" : "bo3zm.nro";
        const std::string relative = std::string("bin/") + name;
        const char* path = home::At(relative.c_str());
        if (home::Exists(path)) return path;
        const char* otherFolder = home::Folder() == home::kRoot ? home::kInSwitch : home::kRoot;
        const std::string elsewhere = std::string(otherFolder) + "/" + relative;
        return home::Exists(elsewhere) ? home::Kept(elsewhere) : path;
    }

    bool IsFile(const char* path)
    {
        struct stat st{};
        return stat(path, &st) == 0 && S_ISREG(st.st_mode);
    }

    // What waits to be installed: in the folder to paste into, and the disc
    // images beside the game's folders, as before 0.6.0.
    content::Pasted Pasted()
    {
#if defined(__SWITCH2__)
        content::Pasted out = content::Look(home::kPaste);
#else
        content::Pasted out;
#endif
        if (DIR* dir = opendir(Folder()))
        {
            while (dirent* entry = readdir(dir))
            {
                const size_t length = std::strlen(entry->d_name);
                if (length > 4 && strcasecmp(entry->d_name + length - 4, ".iso") == 0)
                    out.images.push_back(std::string(Folder()) + "/" + entry->d_name);
            }
            closedir(dir);
        }
        return out;
    }

    // The folder to paste into, as the texts name it.
#if defined(__SWITCH2__)
    constexpr const char* kPasteWritten = "bo3-game";
#else
    constexpr const char* kPasteWritten = "sdmc:/bo3-nx";
#endif

    // .env: one NAME=value a line. Lines the launcher does not manage stay as
    // they are, in their order; an empty value is no line at all, which is
    // how the runtime reads one (env::Text).
    struct Env
    {
        std::vector<std::string> lines;

        void Load()
        {
            lines.clear();
            FILE* file = std::fopen(EnvFile(), "r");
            if (!file) return;
            char buffer[1024];
            while (std::fgets(buffer, sizeof buffer, file))
            {
                std::string line = buffer;
                while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
                lines.push_back(line);
            }
            std::fclose(file);
        }

        int Find(const char* key) const
        {
            const size_t length = std::strlen(key);
            for (size_t i = 0; i < lines.size(); i++)
                if (lines[i].size() > length && lines[i].compare(0, length, key) == 0 && lines[i][length] == '=')
                    return int(i);
            return -1;
        }

        bool Has(const char* key) const { return Find(key) >= 0; }

        std::string Get(const char* key, const std::string& fallback) const
        {
            const int at = Find(key);
            return at < 0 ? fallback : lines[size_t(at)].substr(std::strlen(key) + 1);
        }

        void Set(const char* key, const std::string& value)
        {
            const int at = Find(key);
            if (value.empty())
            {
                if (at >= 0) lines.erase(lines.begin() + at);
                return;
            }
            const std::string line = std::string(key) + "=" + value;
            if (at >= 0) lines[size_t(at)] = line;
            else lines.push_back(line);
        }

        bool Save() const
        {
            mkdir(Folder(), 0777);
            FILE* file = std::fopen(EnvFile(), "w");
            if (!file) return false;
            for (const std::string& line : lines) std::fprintf(file, "%s\n", line.c_str());
            return std::fclose(file) == 0;
        }
    };

    struct Choice
    {
        std::string value, label;
    };

    struct Setting
    {
        const char* key;
        const char* label;
        const char* help;
        const char* group;
        std::vector<Choice> choices;    // none: text, from the keyboard
        std::string fallback;           // its value while .env has no line
        int longest = 0;
        bool secret = false;
    };

    // Printable ASCII, as a gamertag is; at most `longest` characters.
    std::string Plain(const std::string& text, size_t longest)
    {
        std::string out;
        for (const char c : text)
            if (c >= 0x20 && c < 0x7F && out.size() < longest) out += c;
        while (!out.empty() && out.back() == ' ') out.pop_back();
        while (!out.empty() && out.front() == ' ') out.erase(out.begin());
        return out;
    }

    // The name the Android app would take from the device: the console's
    // user who started the game, else the console's own nickname.
    std::string Nickname()
    {
        std::string name;
        if (R_SUCCEEDED(accountInitialize(AccountServiceType_Application)))
        {
            AccountUid user{};
            if (R_FAILED(accountGetPreselectedUser(&user)) || !accountUidIsValid(&user))
                accountGetLastOpenedUser(&user);
            AccountProfile profile;
            if (accountUidIsValid(&user) && R_SUCCEEDED(accountGetProfile(&profile, user)))
            {
                AccountProfileBase base{};
                if (R_SUCCEEDED(accountProfileGet(&profile, nullptr, &base))) name = Plain(base.nickname, 15);
                accountProfileClose(&profile);
            }
            accountExit();
        }
        if (name.empty() && R_SUCCEEDED(setsysInitialize()))
        {
            SetSysDeviceNickName nickname{};
            if (R_SUCCEEDED(setsysGetDeviceNickname(&nickname))) name = Plain(nickname.nickname, 15);
            setsysExit();
        }
        return name.empty() ? "Player" : name;
    }

    bool Keyboard(const char* title, const std::string& initial, int longest, std::string& out)
    {
        SwkbdConfig keyboard;
        if (R_FAILED(swkbdCreate(&keyboard, 0))) return false;
        swkbdConfigMakePresetDefault(&keyboard);
        swkbdConfigSetHeaderText(&keyboard, title);
        swkbdConfigSetGuideText(&keyboard, title);
        swkbdConfigSetInitialText(&keyboard, initial.c_str());
        swkbdConfigSetStringLenMax(&keyboard, u32(longest));
        char text[256] = {};
        const Result rc = swkbdShow(&keyboard, text, sizeof text);
        swkbdClose(&keyboard);
        if (R_FAILED(rc)) return false;
        out = text;
        return true;
    }

    // ---- the screen -----------------------------------------------------------
    using ui::Align;
    using ui::Canvas;
    using ui::Clamp;
    using ui::Color;
    using ui::Font;

    constexpr int kWidth = 1920, kHeight = 1080;
    constexpr float kLeft = 96, kRight = kWidth - 96;
    constexpr Color kAccent{ 255, 122, 26 }, kWhite{ 244, 243, 240 }, kText{ 198, 198, 196 }, kDim{ 132, 134, 136 },
        kFaint{ 70, 73, 77 }, kInk{ 13, 13, 15 }, kGood{ 122, 204, 126 }, kBad{ 255, 92, 72 }, kWarn{ 255, 196, 84 };

    double Now() { return double(armTicksToNs(armGetSystemTick())) / 1e9; }

    // The window: a 1080p picture drawn in memory, and shown. Where the system
    // gives no 1080p window the picture is made smaller for a 720p one.
    class Display
    {
    public:
        bool Open()
        {
            frame.Make(kWidth, kHeight, 0xFF000000u);
            for (const int height : { 1080, 720 })
            {
                if (R_FAILED(framebufferCreate(&buffer, nwindowGetDefault(), u32(height * 16 / 9), u32(height), PIXEL_FORMAT_RGBA_8888, 2)))
                    continue;
                if (R_SUCCEEDED(framebufferMakeLinear(&buffer)))
                {
                    lines = height;
                    return true;
                }
                framebufferClose(&buffer);
            }
            return false;
        }

        void Close() { if (lines) framebufferClose(&buffer); lines = 0; }

        void Show()
        {
            u32 stride = 0;
            u8* const out = static_cast<u8*>(framebufferBegin(&buffer, &stride));
            if (!out) return;
            if (lines == kHeight)
                for (int y = 0; y < kHeight; y++) std::memcpy(out + size_t(y) * stride, frame.Row(y), kWidth * 4);
            else
                for (int y = 0; y < 720; y++)
                {
                    // Three rows and columns into two, each a mean of two.
                    u32* const row = reinterpret_cast<u32*>(out + size_t(y) * stride);
                    const u32* const a = frame.Row(y * 3 / 2);
                    const u32* const b = frame.Row(std::min(kHeight - 1, y * 3 / 2 + 1));
                    for (int x = 0; x < 1280; x++)
                    {
                        const int at = x * 3 / 2, next = std::min(kWidth - 1, at + 1);
                        const u32 rb = (a[at] & 0xFF00FF) + (a[next] & 0xFF00FF) + (b[at] & 0xFF00FF) + (b[next] & 0xFF00FF);
                        const u32 g = (a[at] >> 8 & 255) + (a[next] >> 8 & 255) + (b[at] >> 8 & 255) + (b[next] >> 8 & 255);
                        row[x] = 0xFF000000u | (rb >> 2 & 0xFF00FF) | (g >> 2) << 8;
                    }
                }
            framebufferEnd(&buffer);
        }

        ui::Picture frame;

    private:
        Framebuffer buffer{};
        int lines = 0;
    };

    // A step nearer to `to`, the same in a second whatever the frame rate.
    void Follow(float& value, float to, float seconds, float speed = 14)
    {
        value += (to - value) * (1 - std::exp(-seconds * speed));
        if (std::fabs(to - value) < 0.002f) value = to;
    }

    class Launcher
    {
    public:
        Launcher(PadState& pad, Display& display) : pad(pad), display(display), draw(display.frame) {}

        void Load()
        {
#if defined(__SWITCH2__)
            mkdir(home::kPaste, 0777);   // there to paste into, from the first start
#endif
            env.Load();
            found = content::Scan(GameFolder(), DlcFolder());
            pasted = Pasted();
            console = report::Read();
            nickname = Nickname();
            MakeSettings();
            FILE* file = std::fopen(NextFile(), "r");
            if (file)
            {
                char line[64] = {};
                if (std::fgets(line, sizeof line, file))
                {
                    std::string xex = line;
                    while (!xex.empty() && (xex.back() == '\n' || xex.back() == '\r')) xex.pop_back();
                    if (xex == "default.xex") { pending = Program::Multiplayer; continuing = true; }
                    else if (xex == "default_zm.xex") { pending = Program::Zombies; continuing = true; }
                }
                std::fclose(file);
                if (continuing) deadline = armGetSystemTick() + armNsToTicks(kContinueSeconds * 1000000000ull);
                else std::remove(NextFile());
            }
            deed = kindness::Deed(Opening());
            scenery::Backdrop(backdrop, kWidth, kHeight);
            if (!continuing)
            {
                scenery::City(cards[0].far, cards[0].near, kCardWidth, kCardHeight);
                scenery::Woods(cards[1].far, cards[1].near, kCardWidth, kCardHeight);
                pictures = true;
            }
            last = Now();
        }

        // One frame; true once the launcher is to return, with or without a
        // program for hbloader to load.
        bool Step(u64 down, u64 held)
        {
            const double now = Now();
            const float seconds = float(std::min(0.1, now - last));
            last = now;
            clock += seconds;
            down |= Repeated(held, now);
            const Screen before = screen;
            const bool carried = continuing;
            if (continuing) StepContinue(down);
            else if (screen == Screen::Settings) StepSettings(down);
            else if (screen == Screen::Tools) StepTools(down);
            else if (screen == Screen::Report || screen == Screen::About) StepPage(down);
            else if (screen == Screen::Spent) StepSpent(down);
            else StepHome(down);
            if (leaving) return true;
            if (screen != before || continuing != carried)
            {
                leftBehind = display.frame;
                turn = 0;
                turned = now;
            }
            if (!continuing && !pictures)
            {
                scenery::City(cards[0].far, cards[0].near, kCardWidth, kCardHeight);
                scenery::Woods(cards[1].far, cards[1].near, kCardWidth, kCardHeight);
                pictures = true;
            }
            for (size_t i = 0; i < kHomeEntries; i++) Follow(lit[i], home == i ? 1.0f : 0.0f, seconds, 11);
            Follow(alarm, 0, seconds, 2.2f);
            Follow(marker, float(RowOf(setting)), seconds, 22);
            Follow(toolMarker, float(tool), seconds, 22);
            Draw(seconds);
            display.Show();
            return false;
        }

    private:
        enum class Screen { Home, Settings, Tools, Report, About, Spent };
        enum class Action { Multiplayer, Zombies, Settings, Tools, Quit, Install, Update, Report, About, Back };
        struct Entry
        {
            Action action;
            std::string label, value, detail;
        };
        struct Card
        {
            ui::Picture far, near;
        };
        static constexpr int kCardWidth = 852, kCardHeight = 480, kCardTop = 176, kCut = 34;
        static constexpr size_t kHomeEntries = 5;

        PadState& pad;
        Display& display;
        Canvas draw;
        ui::Picture backdrop, leftBehind;
        Card cards[2];
        bool pictures = false;
        Env env;
        content::Found found;
        content::Pasted pasted;
        std::vector<std::string> spent;    // disc images just installed whole, which can go
        uint64_t spentBytes = 0;
        bool deleteSpent = false;          // the choice lit on that page; keeping them is the first
        report::Console console;
        std::string nickname;
        const char* deed = "";
        std::vector<Setting> settings;
        size_t home = 1, card = 1, setting = 0, tool = 0;
        Screen screen = Screen::Home;
        bool continuing = false;
        Program pending = Program::Multiplayer;
        u64 deadline = 0;
        std::string status;
        Color statusColor = kWarn;
        double statusUntil = 0;
        bool leaving = false;
        update::Release newer;      // found by Check for updates; none: not asked, or this is the newest
        float lit[kHomeEntries] = {}, alarm = 0, marker = 0, toolMarker = 0, turn = 1;
        double last = 0, clock = 0, turned = 0, heldSince = 0, heldNext = 0;
        u64 heldKey = 0;

        // How many times the launcher has been opened, from a chance number on.
        // Kept beside the settings; a card that cannot be written gets chance ones.
        static size_t Opening()
        {
            const char* const path = home::At("opened.txt");
            unsigned long opened = (unsigned long)(armGetSystemTick() / 1021 % 9973);
            if (FILE* file = std::fopen(path, "r"))
            {
                if (std::fscanf(file, "%lu", &opened) == 1) opened++;
                std::fclose(file);
            }
            mkdir(Folder(), 0777);
            if (FILE* file = std::fopen(path, "w"))
            {
                std::fprintf(file, "%lu\n", opened % 1000000);
                std::fclose(file);
            }
            return size_t(opened);
        }

        // A direction kept down counts again after a while.
        u64 Repeated(u64 held, double now)
        {
            u64 key = 0;
            for (const u64 k : { u64(HidNpadButton_AnyUp), u64(HidNpadButton_AnyDown), u64(HidNpadButton_AnyLeft), u64(HidNpadButton_AnyRight) })
                if (held & k) { key = k; break; }
            if (key != heldKey)
            {
                heldKey = key;
                heldNext = now + 0.42;
                return 0;
            }
            if (!key || now < heldNext) return 0;
            heldNext = now + 0.11;
            return key;
        }

        void MakeSettings()
        {
            settings = {
                { "MW2_NAME", "Player name",
                  "The name other players see, and your profile's. Up to 15 letters. Until you change it, it is your "
                  "console's user name.",
                  "Player", {}, nickname, 15 },
                { "MW2_UNLOCK_ALL", "Unlock everything",
                  "Multiplayer's weapons, attachments, perks and the rest, unlocked from the start.",
                  "Player", { { "0", "Off" }, { "1", "On" } }, "0" },
                { "MW2_BUTTONS", "Buttons",
                  "Switch letters: the button a prompt names is the one with that letter, so A confirms and B goes back. "
                  "Xbox positions: the button in the same place as on an Xbox controller, so B confirms.",
                  "Player", { { "", "Switch letters" }, { "positions", "Xbox positions" } }, "" },
                { "MW2_SPLIT", "Zombies players",
                  "Split screen for 2 to 4 players on this console, a controller each. The lobby opens by itself, and the other players "
                  "join it by themselves: wait until every name is there before you start.",
                  "Player", { { "", "1" }, { "2", "2, split screen" }, { "3", "3, split screen" }, { "4", "4, split screen" } }, "" },
                { "MW2_NETWORK", "Play with",
                  "Local network finds other consoles running this port near you, in Find LAN Game. Online does the same "
                  "through a relay server. Off plays alone or with the game's own bots.",
                  "Network", { { "none", "Off" }, { "lan", "Local network" }, { "server", "Online" } }, "none" },
                { "MW2_SERVER", "Relay server",
                  "The server Online plays through: a host, or host:port (3074 when no port is given).",
                  "Network", {}, kDefaultRelay, 63 },
                { "MW2_SERVER_PASSWORD", "Relay password", "Only for a relay server that asks for one.",
                  "Network", {}, "", 63, true },
#if defined(__SWITCH2__)
                // The Switch 2's fixed resolution and its edge smoothing
                // (runtime/switch/system_switch.cpp, gpu/vulkan/sharpen.cpp).
                { "MW2_SCALE", "Resolution",
                  "720p is the fastest. 1080p draws the game at 2560x1440 and shows it at 1920x1080: "
                  "sharper, and much more work for the graphics chip.",
                  "Display", { { "", "720p" }, { "2", "1080p" } }, "" },
                { "MW2_SCENE_DYNAMIC", "Dynamic resolution",
                  "Draws the 3D scene a little smaller while the graphics chip cannot keep up, and whole again after. "
                  "The menus and the HUD stay sharp. Off keeps every pixel, at a lower frame rate.",
                  "Display", { { "", "On" }, { "0", "Off" } }, "" },
                { "MW2_SHADOWS_FINE", "Multiplayer shadows",
                  "At 1080p, Finer draws the sun's shadows in multiplayer at twice the Xbox 360's size each way, which "
                  "costs the graphics chip several milliseconds a frame. No difference at 720p.",
                  "Display", { { "", "Original" }, { "1", "Finer" } }, "" },
                { "MW2_PICTURE", "Picture",
                  "Enhanced adds soft shade where surfaces meet, sharper floors and walls at a distance, and with Edge "
                  "smoothing on, finer detail and contrast. Original is the Xbox 360's.",
                  "Display", { { "", "Enhanced" }, { "original", "Original" } }, "" },
                { "MW2_FXAA", "Edge smoothing",
                  "Smooths jagged edges for almost nothing, and softens the picture a little.",
                  "Display", { { "", "Off" }, { "1", "On (FXAA)" } }, "" },
                { "MW2_NO_MSAA", "Multisampling",
                  "The game's own multisampling, as on the Xbox 360. Cleaner edges, and more work for the graphics chip.",
                  "Display", { { "", "Off" }, { "0", "On (MSAA)" } }, "" },
#else
                // The Switch 2 has its own dynamic resolution, above, and keeps
                // the system's clocks: neither setting is its.
                { "MW2_ADAPTIVE", "Graphics",
                  "Adaptive draws the scene a little smaller, and with fewer shadows, while the console is behind. Full "
                  "quality keeps every pixel, shadow and mesh, at a lower frame rate.",
                  "Display", { { "", "Adaptive" }, { "0", "Full quality" } }, "" },
                { "MW2_CLOCKS", "Clocks",
                  "With Horizon-OC installed, the game asks for a faster processor and graphics chip. Keep its memory "
                  "overclock off: it crashed the game. Stock lasts longer on battery.",
                  "Display", { { "", "Overclocked where installed" }, { "stock", "Stock" } }, "" },
#endif
                { "MW2_FPS_LIMIT", "Frame rate limit",
                  "30 is steadier where a level is too much for the console at 60.",
                  "Display", { { "60", "60 fps" }, { "30", "30 fps" } }, "60" },
                { "MW2_SHOW_FPS", "Frame rate counter",
                  "Shows the frame rate, the slowest frame and a graph in the top left corner while you play.",
                  "Display", { { "", "Off" }, { "1", "On" } }, "" },
                { kLogKey, "Log",
                  "Keeps what the game did in bo3.log, and the run before it in bo3-previous.log, for a problem report. "
                  "Detailed also times each part of the picture four times a minute.",
                  "Support", { { "", "On" }, { "2", "Detailed" }, { "0", "Off" } }, "" },
            };
        }

        // The row a setting is on, with a row above each group for its name.
        int RowOf(size_t which) const
        {
            int row = 0;
            for (size_t i = 0; i <= which && i < settings.size(); i++)
                if (i == 0 || std::strcmp(settings[i].group, settings[i - 1].group) != 0) row++;
            return row + int(which);
        }

        std::string Value(const Setting& s) const { return env.Get(s.key, s.fallback); }

        std::string Shown(const Setting& s) const
        {
            const std::string value = Value(s);
            if (s.choices.empty()) return s.secret ? (value.empty() ? "None" : "********") : value;
            for (const Choice& c : s.choices)
                if (c.value == value) return c.label;
            return value;
        }

        void Change(Setting& s, int step)
        {
            if (s.choices.empty())
            {
                std::string text;
                if (!Keyboard(s.label, Value(s), s.longest, text)) return;
                text = Plain(text, size_t(s.longest));
                if (std::strcmp(s.key, "MW2_NAME") == 0 && text.empty()) return;
                if (std::strcmp(s.key, "MW2_SERVER") == 0 && text.empty()) text = kDefaultRelay;
                env.Set(s.key, text);
            }
            else
            {
                const std::string value = Value(s);
                int at = 0;
                for (size_t i = 0; i < s.choices.size(); i++)
                    if (s.choices[i].value == value) at = int(i);
                const int count = int(s.choices.size());
                // An empty value is no line in .env at all.
                env.Set(s.key, s.choices[size_t(((at + step) % count + count) % count)].value);
            }
            if (!env.Save()) Say(kBad, "The settings could not be saved to sdmc:/bo3-nx/.env.");
        }

        void Say(Color color, const std::string& text)
        {
            status = home::Text(text);
            statusColor = color;
            statusUntil = Now() + 9;
        }
        void Hush() { status.clear(); }
        bool Message() const { return !status.empty() && Now() <= statusUntil; }

        int SplitPlayers() const { return std::atoi(env.Get("MW2_SPLIT", "").c_str()); }

        // What stands in the way of a start, in the player's words; "" for nothing.
        std::string Obstacle(Program program) const
        {
            const bool zombies = program == Program::Zombies;
            const bool files = zombies ? found.zombies : found.multiplayer;
            if ((!files || !found.UpdateReady()) && pasted.Any())
                return std::string("Found in ") + kPasteWritten + ": " + pasted.Words() + ". Press X to install.";
            if (!files)
                return std::string("Paste your disc image (.iso), title update 8 and Compatibility Packs 1 and 2 into the folder ") + kPasteWritten +
                       " of the SD card, then start this again and press X to install.";
            if (!found.UpdateReady())
                return std::string("Still missing: ") + (found.titleUpdate.empty() ? "title update 8" : "") +
                       (found.titleUpdate.empty() && found.MissingCompatibilityPacks() ? " and " : "") +
                       (!found.MissingCompatibilityPacks() ? "" : !found.compatibility[1] && !found.compatibility[2] ? "Compatibility Packs 1 and 2"
                        : !found.compatibility[1] ? "Compatibility Pack 1" : "Compatibility Pack 2") +
                       ". Paste it into the folder " + kPasteWritten + " of the SD card, start this again and press X to install.";
            if (!IsFile(PathOf(program, SplitPlayers()))) return std::string(PathOf(program, SplitPlayers())) + " is missing: copy the port's files to the SD card again.";
            if (!envHasNextLoad()) return "This loader cannot start another program. Start the port from the Homebrew Menu.";
            if (!console.application || console.memory < kLeastMemory)
                return "Not enough memory: the Homebrew Menu was opened as an applet. Quit, open it by holding R while starting a "
                       "game, and start the port again.";
            return "";
        }

        // Every MW2_ setting a line in .env, the Android app's defaults where
        // the player chose nothing, then hbloader is told what to load.
        bool Start(Program program)
        {
            const char* const path = PathOf(program, SplitPlayers());
            if (!Obstacle(program).empty())
            {
                // The home screen says what it is.
                Hush();
                home = card = program == Program::Zombies ? 1 : 0;
                alarm = 1;
                return false;
            }
            ShowStarting(program);
            for (const Setting& s : settings)
                if (std::strncmp(s.key, "MW2_", 4) == 0 && !s.fallback.empty() && !env.Has(s.key))
                    env.Set(s.key, s.fallback);
            if (env.Get(kLogKey, "") != "0")
            {
                // A title the other started carries on in its log.
                if (!continuing)
                {
                    std::remove(PreviousLogFile());
                    std::rename(LogFile(), PreviousLogFile());
                }
                env.Set("MW2_LOG_FILE", LogFile());
                env.Set("MW2_LOG_APPEND", continuing ? "1" : "");
                env.Set("MW2_REPORT", "1");
                env.Set("MW2_REPORT_SECONDS", "1");   // a line a second of play: frames, chip and renderer times
                env.Set("MW2_LOG_TIME", "1");
                // Detailed: the chip's time by rendering pass, a table each half minute.
                const bool detailed = env.Get(kLogKey, "") == "2";
                // On: three seconds of it a minute, which costs the play nothing between.
                env.Set("MW2_TIME_PASSES", "30");
                env.Set("MW2_TIME_PASSES_EVERY", detailed ? "15" : "60");
                env.Set("MW2_TIME_PASSES_FOR", detailed ? "5" : "3");
                env.Set("MW2_TIME_PASSES_ORDER", "1");
            }
            else
            {
                env.Set("MW2_LOG_FILE", "");
                env.Set("MW2_LOG_APPEND", "");
                env.Set("MW2_REPORT", "");
                env.Set("MW2_REPORT_SECONDS", "");
                env.Set("MW2_TIME_PASSES", "");
                env.Set("MW2_TIME_PASSES_EVERY", "");
                env.Set("MW2_TIME_PASSES_FOR", "");
                env.Set("MW2_TIME_PASSES_ORDER", "");
            }
            env.Save();
            if (!continuing) std::remove(LaunchDataFile());
            std::remove(NextFile());
            char argv[300];
            std::snprintf(argv, sizeof argv, "\"%s\"", path);
            if (R_FAILED(envSetNextLoad(path, argv)))
            {
                Say(kBad, "The Homebrew Menu would not start the game. Close it, open it again and try once more.");
                return false;
            }
            leaving = true;
            return true;
        }

        std::vector<Entry> Entries() const
        {
            return {
                { Action::Multiplayer, "MULTIPLAYER", "", "Play with bots, on your network or online, and run Freerun." },
                { Action::Zombies, "ZOMBIES", "", "Fight the dead alone or together. Pick the map in the lobby." },
                { Action::Settings, "SETTINGS", "", "Name, network, controls, display and log." },
                { Action::Tools, "HELP AND TOOLS", "", "Install your game, report a problem, credits." },
                { Action::Quit, "QUIT", "", "Back to the Homebrew Menu." },
            };
        }

        std::vector<Entry> Tools() const
        {
            std::vector<Entry> all = {
                { Action::Install, "Install your game", pasted.Any() ? "Found" : "Nothing found",
                  (pasted.Any() ? "Found: " + pasted.Words() + ". " : std::string()) + "Paste your disc image (.iso), title update 8 and the packs into " +
                      kPasteWritten + " on the SD card, then press A here. The image is copied out, which takes some minutes, and you are asked "
                      "afterwards whether to delete it. The update and the packs are moved. A file as large as the image needs an exFAT card." },
                { Action::Update, "Check for updates", newer.version.empty() ? "" : "Get " + newer.version,
                  newer.version.empty()
                      ? "Asks the project's page on GitHub for a newer launcher. Nothing is asked until you press A, and nothing is replaced "
                        "until you press it again."
                      : "Version " + newer.version + " is out, and this is " AW_NX_VERSION ". Press A to replace this launcher. The game's "
                        "programs are made on your PC: download the new version there and build it again to update them." },
                { Action::Report, "Report a problem", "",
                  "Writes report.txt: this console's versions, what is on the SD card, your settings without the relay "
                  "password, and the end of the game's log." },
                { Action::About, "About this port", "", "Version, credits and licences." },
                { Action::Back, "Back", "", "" },
            };
            if (!*kProjectUrl) std::erase_if(all, [](const Entry& entry) { return entry.action == Action::Update; });
            return all;
        }

        void Go(Screen to)
        {
            screen = to;
            Hush();
        }

        void StepHome(u64 down)
        {
            // Two cards, and three buttons under them.
            const bool above = home < 2;
            if (down & HidNpadButton_AnyLeft) home = above ? 0 : home > 2 ? home - 1 : 2;
            if (down & HidNpadButton_AnyRight) home = above ? 1 : home < 4 ? home + 1 : 4;
            if ((down & HidNpadButton_AnyDown) && above) { card = home; home = home == 0 ? 2 : 3; }
            else if ((down & HidNpadButton_AnyUp) && !above) home = card;
            if (home < 2) card = home;
            if (down & HidNpadButton_Plus) leaving = true;
            if ((down & HidNpadButton_X) && pasted.Any()) { Install(); return; }
            if (!(down & HidNpadButton_A)) return;
            switch (Entries()[home].action)
            {
            case Action::Multiplayer: Start(Program::Multiplayer); break;
            case Action::Zombies: Start(Program::Zombies); break;
            case Action::Settings: Go(Screen::Settings); break;
            case Action::Tools: pasted = Pasted(); Go(Screen::Tools); break;
            case Action::Quit: leaving = true; break;
            default: break;
            }
        }

        void StepTools(u64 down)
        {
            const std::vector<Entry> entries = Tools();
            if (down & HidNpadButton_AnyUp) tool = (tool + entries.size() - 1) % entries.size();
            if (down & HidNpadButton_AnyDown) tool = (tool + 1) % entries.size();
            if (down & (HidNpadButton_B | HidNpadButton_Plus)) { Go(Screen::Home); return; }
            if (!(down & HidNpadButton_A)) return;
            switch (entries[tool].action)
            {
            case Action::Report:
            {
                const std::string error = report::Write(console, found, env.lines);
                if (!error.empty()) Say(kBad, error);
                else Go(Screen::Report);
                break;
            }
            case Action::Install: Install(); break;
            case Action::Update: Update(); break;
            case Action::About: Go(Screen::About); break;
            default: Go(Screen::Home); break;
            }
        }

        void StepPage(u64 down)
        {
            if (down & (HidNpadButton_B | HidNpadButton_A | HidNpadButton_Plus)) Go(Screen::Tools);
        }

        // First asks what the newest version is; with one found, puts it in this
        // launcher's place and starts it.
        void Update()
        {
            const bool replace = !newer.version.empty();
            double drawn = -1;
            const auto going = [&](uint64_t at, uint64_t total) {
                padUpdate(&pad);
                if ((padGetButtonsDown(&pad) & HidNpadButton_B) || !appletMainLoop()) return false;
                if (const double now = Now(); now - drawn >= 0.1)
                {
                    drawn = now;
                    ShowProgress(replace ? "Downloading version " + newer.version : "Asking GitHub", replace ? at : 0, replace ? total : 0, "", "UPDATE");
                }
                return true;
            };
            going(0, 0);
            if (!replace)
            {
                update::Release latest;
                const size_t slash = g_program.rfind('/');
                const std::string error = update::Latest(kProjectUrl, slash == std::string::npos ? g_program : g_program.substr(slash + 1), latest, going);
                if (error == "stopped") Say(kWarn, "Stopped.");
                else if (!error.empty()) Say(kBad, error);
                else if (!update::Newer(latest.version, AW_NX_VERSION)) Say(kGood, "You have the newest version, " AW_NX_VERSION ".");
                else
                {
                    newer = latest;
                    Say(kGood, "Version " + newer.version + " is out. Press A to get it.");
                }
                return;
            }
            const std::string error = update::Install(newer, g_program, going);
            if (error == "stopped") { Say(kWarn, "Stopped. Nothing was changed."); return; }
            if (!error.empty()) { Say(kBad, error); return; }
            const std::string argv = "\"" + g_program + "\"";
            if (R_SUCCEEDED(envSetNextLoad(g_program.c_str(), argv.c_str()))) { leaving = true; return; }
            newer = {};
            Say(kGood, "The launcher is updated. Quit and open it again.");
        }

        // What was pasted, put in its place: the update and the packs moved, the
        // disc's image copied out whole. The screen shows how far it is, and B
        // stops it; a copy started again keeps what is there.
        void Install()
        {
            const auto over = [&](Color color, const std::string& text) {
                found = content::Scan(GameFolder(), DlcFolder());
                pasted = Pasted();
                Say(color, text);
            };
            pasted = Pasted();
            if (!pasted.Any())
            {
                Say(kWarn, std::string("There is nothing to install in ") + kPasteWritten + " yet. Put your disc image, the update and the packs there first.");
                return;
            }
            ShowProgress("Looking at what is there", 0, 0, "");
            mkdir(Folder(), 0777);
            if (const std::string error = content::Move(pasted, GameFolder(), DlcFolder()); !error.empty()) { over(kBad, error + "."); return; }
            std::string done;
            spent.clear();
            spentBytes = 0;
            bool any = !pasted.packages.empty() || !pasted.unpacked.empty();
            for (const std::string& path : pasted.images)
            {
                const std::string name = path.substr(path.rfind('/') + 1);
                ShowProgress("Reading " + name, 0, 0, "");
                const disc::Image image = disc::Read(path);
                if (!image.error.empty())
                {
                    done += (done.empty() ? "" : " ") + name + " " + image.error + ".";
                    continue;
                }
                if (!image.IsGameDisc())
                {
                    done += (done.empty() ? "" : " ") + name + " is not a Black Ops III disc, and was left alone.";
                    continue;
                }
                double drawn = 0;
                bool stop = false;
                const std::string error = disc::Extract(
                    path, image, GameFolder(), "",
                    [&](uint64_t at, uint64_t total, const std::string& file) {
                        const double now = Now();
                        if (now - drawn < 0.1 && at < total) return true;
                        drawn = now;
                        padUpdate(&pad);
                        if ((padGetButtonsDown(&pad) & HidNpadButton_B) || !appletMainLoop()) stop = true;
                        ShowProgress("Installing " + name, at, total, file);
                        return !stop;
                    });
                if (!error.empty())
                {
                    if (error == "stopped") over(kWarn, "Stopped. Install again to carry on from here.");
                    else over(kBad, error);
                    return;
                }
                any = true;
                struct stat st{};
                if (stat(path.c_str(), &st) == 0) spentBytes += uint64_t(st.st_size);
                spent.push_back(path);
            }
            // Every file of these images is in the game's folder: ask whether they may go.
            if (!spent.empty())
            {
                deleteSpent = false;
                Go(Screen::Spent);
            }
            over(any ? kGood : kWarn, (any ? "Installed." : "") + std::string(any && !done.empty() ? " " : "") + done);
        }

        // The disc images that were just installed: kept, or deleted from the SD card.
        void StepSpent(u64 down)
        {
            if (down & HidNpadButton_AnyUp) deleteSpent = false;
            if (down & HidNpadButton_AnyDown) deleteSpent = true;
            const bool keep = (down & (HidNpadButton_B | HidNpadButton_Plus)) || ((down & HidNpadButton_A) && !deleteSpent);
            if (!keep && !(down & HidNpadButton_A)) return;
            std::string failed;
            if (!keep)
                for (const std::string& path : spent)
                    if (std::remove(path.c_str()) != 0) failed += (failed.empty() ? "" : " and ") + path.substr(path.rfind('/') + 1);
            const bool one = spent.size() == 1;
            spent.clear();
            pasted = Pasted();
            Go(Screen::Home);
            if (keep) Say(kGood, std::string("Installed. The disc image") + (one ? "" : "s") + " stayed on the SD card. Install again to be asked again.");
            else if (failed.empty()) Say(kGood, std::string("Installed, and the disc image") + (one ? " was" : "s were") + " deleted.");
            else Say(kBad, failed + " could not be deleted. The game is installed; delete it on a computer.");
        }

        void StepSettings(u64 down)
        {
            if (down & HidNpadButton_AnyUp) setting = (setting + settings.size() - 1) % settings.size();
            if (down & HidNpadButton_AnyDown) setting = (setting + 1) % settings.size();
            Setting& s = settings[setting];
            if (down & HidNpadButton_A) Change(s, 1);
            else if (!s.choices.empty() && (down & HidNpadButton_AnyRight)) Change(s, 1);
            else if (!s.choices.empty() && (down & HidNpadButton_AnyLeft)) Change(s, -1);
            if (down & (HidNpadButton_B | HidNpadButton_Plus)) Go(Screen::Home);
        }

        void StepContinue(u64 down)
        {
            if (down & HidNpadButton_B)
            {
                continuing = false;
                std::remove(NextFile());
                std::remove(LaunchDataFile());
                return;
            }
            if ((down & HidNpadButton_A) || armGetSystemTick() >= deadline)
                if (!Start(pending)) continuing = false;
        }

        // ---- drawing ----------------------------------------------------------

        void Draw(float seconds)
        {
            display.frame.pixels = backdrop.pixels;
            Embers();
            if (continuing) DrawContinue();
            else if (screen == Screen::Settings) DrawSettings();
            else if (screen == Screen::Tools) DrawTools();
            else if (screen == Screen::Report) DrawReport();
            else if (screen == Screen::About) DrawAbout();
            else if (screen == Screen::Spent) DrawSpent();
            else DrawHome();
            if (turn >= 1 || leftBehind.pixels.empty()) return;
            // The screen before, fading out over this one.
            turn = std::min(1.0f, turn + seconds / 0.16f);
            const uint32_t keep = uint32_t((1 - turn) * 256), take = 256 - keep;
            uint32_t* const now = display.frame.pixels.data();
            const uint32_t* const was = leftBehind.pixels.data();
            for (size_t i = 0; i < display.frame.pixels.size(); i++)
                now[i] = 0xFF000000u | (((now[i] & 0xFF00FF) * take + (was[i] & 0xFF00FF) * keep) >> 8 & 0xFF00FF) |
                         (((now[i] & 0x00FF00) * take + (was[i] & 0x00FF00) * keep) >> 8 & 0x00FF00);
        }

        // Sparks rising out of the warm corner.
        void Embers()
        {
            // Fewer, and fainter, behind a page of words.
            const bool quiet = !continuing && screen != Screen::Home;
            for (int i = 0; i < (quiet ? 18 : 34); i++)
            {
                auto part = [&](int k) {
                    uint32_t h = uint32_t(i) * 374761393u + uint32_t(k) * 668265263u;
                    h = (h ^ h >> 13) * 1274126177u;
                    return float((h ^ h >> 16) & 0xFFFF) / 65535.0f;
                };
                const float life = 7 + part(1) * 9;
                const float at = float(std::fmod(clock / life + part(2), 1.0));
                const float x = kWidth * (0.40f + part(3) * 0.62f) - at * 170 * (part(4) - 0.3f) + std::sin(float(clock) * (0.5f + part(5)) + i) * 15;
                const float y = kHeight + 20 - at * (300 + part(6) * 520);
                const float light = std::sin(at * 3.14159f) * (0.35f + 0.45f * part(7)) * (quiet ? 0.5f : 1.0f);
                draw.Glow(x, y, 7 + part(8) * 7, { 255, 104, 22 }, light * 0.45f);
                draw.Disc(x, y, 0.7f + part(9) * 1.1f, { 255, 196, 120 }, light);
            }
        }

        void DrawHeader(const std::string& title, const std::string& under)
        {
            // The port's own mark, out of its icon: three bars.
            constexpr float x = kLeft + 26, y = 88;
            for (int i = -1; i <= 1; i++)
            {
                const float at = x + i * 17.3f;
                draw.Shape({ { at - 5.6f, y - 17.4f }, { at + 5.6f, y - 23 }, { at + 5.6f, y + 17.4f }, { at - 5.6f, y + 23 } }, kAccent);
            }
            draw.Text(Font::Title, 42, kLeft + 76, 46, title, kWhite, 1, Align::Left, 2);
            draw.Text(Font::Body, 23, kLeft + 77, 99, under, kDim);
            const std::string name = env.Get("MW2_NAME", nickname), network = env.Get("MW2_NETWORK", "none");
            draw.Text(Font::Strong, 27, kRight, 60, name, kWhite, 1, Align::Right);
            const std::string where = network == "server" ? "Online" : network == "lan" ? "Local network" : "Offline";
            const float width = draw.Text(Font::Body, 23, kRight, 95, where, kDim, 1, Align::Right);
            draw.Disc(kRight - width - 14, 110, 4.5f, network == "none" ? kFaint : kGood);
        }

        // A button's picture and what it does; the column after them.
        float Hint(float x, const char* button, const std::string& text)
        {
            const float y = 1018;
            if (button[1])
            {
                // Directions: a small cross.
                draw.Rect(x + 11, y - 15, 9, 30, kText);
                draw.Rect(x + 0.5f, y - 4.5f, 30, 9, kText);
            }
            else
            {
                draw.Disc(x + 15.5f, y, 15.5f, kText);
                draw.Text(Font::Title, 21, x + 15.5f, y - 13.5f, button, kInk, 1, Align::Center);
            }
            return x + 42 + draw.Text(Font::Body, 25, x + 42, y - 15, text, kText) + 44;
        }

        void DrawFooter(std::initializer_list<std::pair<const char*, std::string>> hints)
        {
            draw.Rect(kLeft, 976, kRight - kLeft, 1, kFaint);
            float x = kLeft;
            for (const auto& [button, text] : hints) x = Hint(x, button, text);
            draw.Text(Font::Body, 21, kRight, 1005, "v" AW_NX_VERSION, kFaint, 1, Align::Right);
            if (!Message() || (screen == Screen::Home && !continuing)) return;    // the home screen has a place for it
            // A message, over the lowest part of the screen.
            const std::vector<std::string> lines = Canvas::Wrap(Font::Body, 26, kRight - kLeft - 84, status);
            const float tall = float(lines.size()) * 35 + 38, y = 958 - tall;
            draw.Shape(ui::CutPanel(kLeft, y, kRight - kLeft, tall, 18), { 24, 24, 27 }, 0.97f);
            draw.Rect(kLeft, y, 6, tall, statusColor);
            for (size_t i = 0; i < lines.size(); i++) draw.Text(Font::Body, 26, kLeft + 42, y + 17 + float(i) * 35, lines[i], kWhite);
        }

        void DrawCard(int which, float light)
        {
            const Entry entry = Entries()[size_t(which)];
            const float x = kLeft + float(which) * (kCardWidth + 24);
            const Card& c = cards[which];
            const float drift = std::sin(float(clock) * 0.16f + float(which) * 1.7f) * 0.5f + 0.5f;
            const float room = scenery::kDrift - 2;
            for (int i = 5; i > 0; i--)
                draw.Outline(ui::CutPanel(x, kCardTop, kCardWidth, kCardHeight, kCut, float(i) * 3), 3, kAccent, light * 0.055f * float(6 - i));
            draw.Panel(c.far, drift * room * 0.35f, c.near, (1 - drift) * room, int(x), kCardTop, kCardWidth, kCardHeight, kCut, 0.12f + 0.88f * light);
            const bool ready = which == 0 ? found.multiplayer : found.zombies;
            draw.Text(Font::Title, 82, x + 38, kCardTop + kCardHeight - 178, entry.label, ui::Mix(kText, { 255, 255, 255 }, light), 0.62f + 0.38f * light,
                      Align::Left, 1);
            draw.Rect(x + 42, kCardTop + kCardHeight - 74, 26 + 46 * light, 4, light > 0.02f ? kAccent : kFaint, 0.4f + 0.6f * light);
            draw.Text(Font::Body, 26, x + 40, kCardTop + kCardHeight - 57, ready ? entry.detail : "The game's files are missing",
                      ready ? kText : kBad, 0.55f + 0.45f * light);
            draw.Outline(ui::CutPanel(x, kCardTop, kCardWidth, kCardHeight, kCut), 1.5f + 1.8f * light, ui::Mix({ 62, 65, 69 }, kAccent, light));
        }

        void DrawHome()
        {
            DrawHeader("BLACK OPS III", kPlatform);
            DrawCard(0, lit[0]);
            DrawCard(1, lit[1]);
            const std::vector<Entry> entries = Entries();
            constexpr float kTop = kCardTop + kCardHeight + 22, kTall = 90, kGap = 24;
            constexpr float wide = (kRight - kLeft - 2 * kGap) / 3;
            for (int i = 0; i < 3; i++)
            {
                const float light = lit[i + 2], x = kLeft + float(i) * (wide + kGap);
                draw.Shape(ui::CutPanel(x, kTop, wide, kTall, 16), ui::Mix({ 27, 28, 31 }, kAccent, light), 0.80f + 0.20f * light);
                draw.Outline(ui::CutPanel(x, kTop, wide, kTall, 16), 1.5f, ui::Mix({ 56, 59, 63 }, kAccent, light));
                const Entry& e = entries[size_t(i) + 2];
                draw.Text(Font::Label, 28, x + 28, kTop + 14, e.label, ui::Mix(kWhite, kInk, light), 1, Align::Left, 1);
                draw.Text(Font::Body, 22, x + 28, kTop + 50, e.detail, ui::Mix(kDim, { 60, 28, 6 }, light));
            }
            DrawReadiness(kTop + kTall + 24);
            // Something kind to do, in the place others ask for money.
            const float from = kLeft + 13, y = 951;
            for (int side = -1; side <= 1; side += 2) draw.Disc(from + float(side) * 4.6f, y - 3.5f, 5.6f, kAccent);
            draw.Shape({ { from - 9.6f, y - 0.5f }, { from + 9.6f, y - 0.5f }, { from, y + 11 } }, kAccent);
            const float lead = draw.Text(Font::Body, 25, from + 26, y - 16, kindness::kLead, kDim);
            draw.Text(Font::Body, 25, from + 26 + lead + 7, y - 16, deed, kText);
            if (pasted.Any()) DrawFooter({ { "A", home < 2 ? "Play" : home == 4 ? "Quit" : "Open" }, { "X", "Install" }, { "dpad", "Choose" }, { "+", "Quit" } });
            else DrawFooter({ { "A", home < 2 ? "Play" : home == 4 ? "Quit" : "Open" }, { "dpad", "Choose" }, { "+", "Quit" } });
        }

        void Mark(float x, float y, bool good)
        {
            draw.Disc(x, y, 12, good ? kGood : kBad, 0.18f);
            if (good)
            {
                draw.Line(x - 5.5f, y + 0.5f, x - 1.5f, y + 4.5f, 2.6f, kGood);
                draw.Line(x - 2.2f, y + 4.6f, x + 6, y - 4.5f, 2.6f, kGood);
            }
            else
            {
                draw.Line(x - 4.5f, y - 4.5f, x + 4.5f, y + 4.5f, 2.6f, kBad);
                draw.Line(x + 4.5f, y - 4.5f, x - 4.5f, y + 4.5f, 2.6f, kBad);
            }
        }

        // What is on the card, and whether it is enough to play.
        void DrawReadiness(float y)
        {
            const std::string obstacle = Obstacle(home == 0 || (home > 1 && card == 0) ? Program::Multiplayer : Program::Zombies);
            constexpr float kTall = 122;
            draw.Shape(ui::CutPanel(kLeft, y, kRight - kLeft, kTall, 16), { 17, 18, 20 }, 0.82f);
            if (alarm > 0) draw.Shape(ui::CutPanel(kLeft, y, kRight - kLeft, kTall, 16), kBad, 0.34f * alarm);
            draw.Rect(kLeft, y, 5, kTall, Message() ? statusColor : obstacle.empty() ? kGood : kBad);
            draw.Text(Font::Label, 26, kLeft + 32, y + 27, obstacle.empty() ? "READY TO PLAY" : "NOT READY YET", kWhite, 1, Align::Left, 1);
            const float from = kLeft + 372;
            draw.Rect(from - 34, y + 24, 1, kTall - 48, kFaint);
            if (!obstacle.empty()) draw.Text(Font::Body, 22, kLeft + 32, y + 64, "What to do first", kDim);
            else draw.Text(Font::Body, 22, kLeft + 32, y + 64, "Everything needed is here", kDim);
            if (Message() || !obstacle.empty())
            {
                const std::vector<std::string> lines = Canvas::Wrap(Font::Body, 25, kRight - from - 40, Message() ? status : obstacle);
                const float top = y + kTall / 2 - float(std::min<size_t>(3, lines.size())) * 16.5f;
                for (size_t i = 0; i < lines.size() && i < 3; i++) draw.Text(Font::Body, 25, from, top + float(i) * 33, lines[i], kText);
                return;
            }
            struct Item { const char* name; std::string value; float wide; };
            std::string maps = found.kino ? "Kino der Toten" : "";
            for (const content::MapPack& p : found.mapPacks)
                maps += (maps.empty() ? "" : ", ") + (p.name.empty() ? "Map Pack " + std::to_string(p.number) : p.name);
            const Item items[] = { { "Game", "Multiplayer, Zombies", 330 }, { "Update", "Title update 8", 262 }, { "Compatibility", "Packs 1 and 2", 262 },
                                   { "Extra maps", maps.empty() ? "None" : maps, kRight - from - 854 - 36 } };
            float x = from;
            for (const Item& item : items)
            {
                const bool none = item.value == "None";
                if (none) draw.Disc(x + 12, y + 41, 4, kFaint);
                else Mark(x + 12, y + 41, true);
                draw.Text(Font::Body, 22, x + 36, y + 26, item.name, kDim);
                draw.Text(Font::Strong, 25, x + 36, y + 59, Canvas::Fit(Font::Strong, 25, item.wide - 48, item.value), none ? kDim : kWhite);
                x += item.wide;
            }
        }

        // The panel on the right of a list: a title, words, and where they end.
        float Side(float x, float y, float height, const std::string& title, const std::string& words)
        {
            draw.Shape(ui::CutPanel(x, y, kRight - x, height, 24), { 17, 18, 20 }, 0.86f);
            draw.Outline(ui::CutPanel(x, y, kRight - x, height, 24), 1.5f, { 52, 55, 59 });
            draw.Text(Font::Label, 34, x + 40, y + 34, title, kWhite);
            draw.Rect(x + 40, y + 86, 60, 4, kAccent);
            float at = y + 112;
            for (const std::string& line : Canvas::Wrap(Font::Body, 26, kRight - x - 80, home::Text(words)))
            {
                draw.Text(Font::Body, 26, x + 40, at, line, kText);
                at += 37;
            }
            return at;
        }

        void Marker(float x, float y, float wide, float tall)
        {
            draw.Shape(ui::CutPanel(x, y, wide, tall, 12), kAccent, 0.17f);
            draw.Rect(x, y, 5, tall, kAccent);
        }

        void DrawSettings()
        {
            DrawHeader("SETTINGS", "Saved as you change them. The game reads them when it starts.");
            constexpr float kTop = 158, kRow = 44, kSideAt = 1150, kWide = kSideAt - 32 - kLeft;
            Marker(kLeft, kTop + marker * kRow, kWide, kRow);
            for (size_t i = 0; i < settings.size(); i++)
            {
                const Setting& s = settings[i];
                const float y = kTop + float(RowOf(i)) * kRow;
                if (i == 0 || std::strcmp(s.group, settings[i - 1].group) != 0)
                {
                    std::string group = s.group;
                    for (char& c : group) c = char(std::toupper(c));
                    const float wide = draw.Text(Font::Label, 20, kLeft, y - kRow + 16, group, kAccent, 1, Align::Left, 2);
                    draw.Rect(kLeft + wide + 18, y - kRow + 29, kWide - wide - 18, 1, kFaint, 0.7f);
                }
                const bool here = i == setting;
                draw.Text(here ? Font::Strong : Font::Body, 27, kLeft + 26, y + 6, s.label, here ? kWhite : kText);
                const std::string value = Canvas::Fit(Font::Strong, 26, 440, Shown(s));
                const float end = kLeft + kWide - 44;
                const float wide = draw.Text(Font::Strong, 26, end, y + 7, value, here ? kWhite : kDim, 1, Align::Right);
                if (here && !s.choices.empty())
                    for (int side = -1; side <= 1; side += 2)
                    {
                        const float ax = side < 0 ? end - wide - 20 : end + 20, ay = y + kRow / 2;
                        draw.Shape({ { ax - float(side) * 4.5f, ay - 8 }, { ax + float(side) * 4.5f, ay }, { ax - float(side) * 4.5f, ay + 8 } }, kAccent);
                    }
            }
            const Setting& s = settings[setting];
            float y = Side(kSideAt, kTop + 8, 786, s.label, s.help) + 26;
            for (const Choice& c : s.choices)
            {
                const bool chosen = c.value == Value(s);
                draw.Ring(kSideAt + 53, y + 19, 11, 2.2f, chosen ? kAccent : kFaint);
                if (chosen) draw.Disc(kSideAt + 53, y + 19, 5.5f, kAccent);
                draw.Text(chosen ? Font::Strong : Font::Body, 26, kSideAt + 82, y + 3, c.label, chosen ? kWhite : kDim);
                y += 48;
            }
            if (s.choices.empty()) DrawFooter({ { "A", "Type" }, { "dpad", "Choose" }, { "B", "Back" } });
            else DrawFooter({ { "A", "Change" }, { "dpad", "Choose and change" }, { "B", "Back" } });
        }

        void DrawTools()
        {
            DrawHeader("HELP AND TOOLS", kPlatform);
            const std::vector<Entry> entries = Tools();
            constexpr float kTop = 180, kRow = 84, kSideAt = 1010, kWide = kSideAt - 32 - kLeft;
            Marker(kLeft, kTop + toolMarker * kRow, kWide, kRow - 10);
            for (size_t i = 0; i < entries.size(); i++)
            {
                const float y = kTop + float(i) * kRow;
                const bool here = i == tool;
                draw.Text(here ? Font::Strong : Font::Body, 30, kLeft + 30, y + 17, entries[i].label, here ? kWhite : kText);
                draw.Text(Font::Body, 24, kLeft + kWide - 28, y + 22, entries[i].value, kDim, 1, Align::Right);
            }
            if (entries[tool].action != Action::Back) Side(kSideAt, kTop, 400, entries[tool].label, entries[tool].detail);
            float y = 620;
            draw.Text(Font::Label, 20, kLeft, y, "THIS CONSOLE", kAccent, 1, Align::Left, 2);
            draw.Rect(kLeft + 200, y + 13, kRight - kLeft - 200, 1, kFaint, 0.7f);
            y += 44;
            auto item = [&](const char* name, const std::string& value, Color color) {
                draw.Text(Font::Body, 26, kLeft, y, name, kDim);
                draw.Text(Font::Body, 26, kLeft + 230, y, value, color);
                y += 43;
            };
            item("Model", console.model.empty() ? "Unknown" : console.model, kText);
            item("Firmware", console.firmware.empty() ? "Unknown" : console.firmware, kText);
#if !defined(__SWITCH2__)
            // A Switch 2 runs homebrew under kaiHEN, with no Atmosphère.
            item("Atmosphere", console.atmosphere.empty() ? "Not found" : console.atmosphere, console.atmosphere.empty() ? kWarn : kText);
#endif
            const bool enough = console.application && console.memory >= kLeastMemory;
            char memory[64];
            std::snprintf(memory, sizeof memory, "%.1f GB%s", double(console.memory) / (1024.0 * 1024.0 * 1024.0), enough ? "" : ", not enough to play");
            item("Memory", memory, enough ? kText : kBad);
            item("Files", Folder(), kText);
            DrawFooter({ { "A", "Choose" }, { "dpad", "Move" }, { "B", "Back" } });
        }

        // A QR code, `size` across with its quiet zone.
        void DrawCode(float x, float y, float size, const char* text)
        {
            static uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(5)], scratch[qrcodegen_BUFFER_LEN_FOR_VERSION(5)];
            if (!qrcodegen_encodeText(text, scratch, code, qrcodegen_Ecc_LOW, 1, 5, qrcodegen_Mask_AUTO, true)) return;
            const int modules = qrcodegen_getSize(code);
            const int cell = int(size) / (modules + 8);
            const float edge = float((int(size) - cell * modules) / 2);
            draw.Rect(x, y, size, size, { 255, 255, 255 });
            for (int row = 0; row < modules; row++)
                for (int column = 0; column < modules; column++)
                    if (qrcodegen_getModule(code, column, row))
                        draw.Rect(x + edge + float(column * cell), y + edge + float(row * cell), float(cell), float(cell), { 0, 0, 0 });
        }

        void Paragraphs(float x, float y, float width, std::initializer_list<std::pair<std::string, Color>> texts)
        {
            for (const auto& [text, color] : texts)
            {
                for (const std::string& line : Canvas::Wrap(Font::Body, 28, width, home::Text(text)))
                {
                    draw.Text(Font::Body, 28, x, y, line, color);
                    y += 40;
                }
                y += 22;
            }
        }

        void DrawReport()
        {
            DrawHeader("REPORT A PROBLEM", "The report is on the SD card.");
            const bool code = *kProjectUrl;
            if (code) DrawCode(kLeft, 200, 430, kProjectUrl);
            const float x = code ? kLeft + 494 : kLeft;
            Paragraphs(x, 196, std::min(1160.0f, kRight - x),
                       { { "Written to sdmc:/bo3-nx/report.txt", kGood },
                         { "It holds this console's versions, what is on the SD card, your settings and the end of the game's log. The relay "
                           "password is left out.", kText },
                         { "Take it off the SD card with a card reader or over FTP, and say what you were doing when the problem came.", kText },
                         { code ? std::string("Send it to ") + kProjectUrl : "This is an unofficial build: please do not send its faults to the "
                                                                              "original project.", kDim } });
            DrawFooter({ { "B", "Back" } });
        }

        void DrawSpent()
        {
            const bool one = spent.size() == 1;
            DrawHeader("DISC INSTALLED", one ? "The disc image is no longer needed." : "The disc images are no longer needed.");
            Paragraphs(kLeft, 190, 1500,
                       { { std::string("Every file of the game was copied out of ") + (one ? "the disc image" : "these disc images") +
                               ". Do you want to delete " + (one ? "it" : "them") + " from the SD card?", kText } });
            float y = 330;
            for (size_t i = 0; i < spent.size() && i < 4; i++, y += 42)
                draw.Text(Font::Strong, 28, kLeft, y, Canvas::Fit(Font::Strong, 28, kRight - kLeft, spent[i].substr(spent[i].rfind('/') + 1)), kWhite);
            char size[48];
            std::snprintf(size, sizeof size, "%.1f GB", double(spentBytes) / 1e9);
            const std::string choices[] = { one ? "Keep it" : "Keep them", std::string(one ? "Delete it" : "Delete them") + ", and free " + size };
            y = 540;
            for (int i = 0; i < 2; i++, y += 84)
            {
                const bool here = deleteSpent == (i == 1);
                if (here) Marker(kLeft, y, 900, 74);
                draw.Text(here ? Font::Strong : Font::Body, 30, kLeft + 30, y + 17, choices[i], here ? kWhite : kText);
            }
            draw.Text(Font::Body, 24, kLeft, y + 12, "Deleting cannot be undone. To install again later you would copy the image to the card again.", kDim);
            DrawFooter({ { "A", "Choose" }, { "dpad", "Move" }, { "B", "Keep" } });
        }

        void DrawAbout()
        {
            DrawHeader("ABOUT THIS PORT", "hopeops3 version " AW_NX_VERSION);
            constexpr float kNames = 470;
            float y = 190;
            auto item = [&](const char* what, const char* who) {
                draw.Text(Font::Body, 27, kLeft, y, what, kDim);
                for (const std::string& line : Canvas::Wrap(Font::Body, 27, kRight - kLeft - kNames, who))
                {
                    draw.Text(Font::Body, 27, kLeft + kNames, y, line, kWhite);
                    y += 38;
                }
                y += 9;
            };
            item("This port", "HopeGoblin");
            item("Black Ops III recompilation", "yassinsolim and contributors (bo3-recomp)");
            item("Runtime it grew from", "PaulCombal, GuruMachanica and contributors");
            item("Recompiler", "XenonRecomp, by hedge-dev");
            item("Graphics driver", "Mesa NVK, and OunceVK for the Switch 2");
            item("Switch 2 groundwork", "HDErick (aw-nx2), brendongl (blur-nx) and ouncebrew (ounce-devkit)");
            item("Console toolchain", "devkitPro and libnx");
            item("Fonts", "Chakra Petch and Barlow, under the SIL Open Font License");
            item("Text and codes", "stb_truetype by Sean Barrett, QR Code generator by Project Nayuki, mbed TLS");
            y += 12;
            draw.Rect(kLeft, y, kRight - kLeft, 1, kFaint, 0.7f);
            Paragraphs(kLeft, y + 26, 1500,
                       { { "Free software under the GNU General Public License, version 3. It comes with no game files: they are yours, from your own copy "
                           "of the game.", kText },
                         { "An unofficial fan project, not made or approved by Activision, Treyarch, Microsoft or Nintendo.", kDim } });
            DrawFooter({ { "B", "Back" } });
        }

        void ShowProgress(const std::string& what, uint64_t at, uint64_t total, const std::string& file, const char* title = "INSTALL")
        {
            const double now = Now();
            clock += std::min(0.1, now - last);
            last = now;
            display.frame.pixels = backdrop.pixels;
            Embers();
            DrawHeader(title, "Keep the console awake until it is done.");
            draw.Text(Font::Label, 40, kLeft, 390, Canvas::Fit(Font::Label, 40, kRight - kLeft, what), kWhite);
            const float part = total ? float(double(at) / double(total)) : 0;
            draw.Rect(kLeft, 480, kRight - kLeft, 14, { 40, 42, 46 });
            draw.Rect(kLeft, 480, (kRight - kLeft) * part, 14, kAccent);
            if (total)
            {
                char line[96];
                std::snprintf(line, sizeof line, total < 100000000 ? "%.1f of %.1f MB" : "%.1f of %.1f GB", double(at) / (total < 100000000 ? 1e6 : 1e9),
                              double(total) / (total < 100000000 ? 1e6 : 1e9));
                draw.Text(Font::Body, 27, kLeft, 516, line, kText);
                std::snprintf(line, sizeof line, "%d%%", int(part * 100));
                draw.Text(Font::Title, 34, kRight, 511, line, kWhite, 1, Align::Right);
            }
            draw.Text(Font::Body, 23, kLeft, 562, Canvas::Fit(Font::Body, 23, kRight - kLeft, file), kDim);
            Hush();
            DrawFooter({ { "B", "Stop" } });
            display.Show();
        }

        // The last picture before the program: the screen is black while it starts.
        void ShowStarting(Program program)
        {
            display.frame.pixels = backdrop.pixels;
            Embers();
            draw.Text(Font::Body, 30, kWidth / 2, 452, "Starting", kDim, 1, Align::Center);
            draw.Text(Font::Title, 92, kWidth / 2, 486, program == Program::Zombies ? "ZOMBIES" : "MULTIPLAYER", kWhite, 1, Align::Center, 2);
            draw.Rect(kWidth / 2 - 60, 616, 120, 4, kAccent);
            display.Show();
        }

        void DrawContinue()
        {
            const u64 now = armGetSystemTick();
            const float left = now >= deadline ? 0 : float(armTicksToNs(deadline - now)) / 1e9f;
            const float y = 380;
            draw.Ring(kWidth / 2, y, 62, 7, { 46, 48, 52 });
            draw.Ring(kWidth / 2, y, 62, 7, kAccent, 1, Clamp(left / float(kContinueSeconds)));
            draw.Text(Font::Title, 56, kWidth / 2, y - 37, std::to_string(int(std::ceil(left))), kWhite, 1, Align::Center);
            draw.Text(Font::Body, 30, kWidth / 2, 484, "Changing over to", kDim, 1, Align::Center);
            draw.Text(Font::Title, 92, kWidth / 2, 518, pending == Program::Zombies ? "ZOMBIES" : "MULTIPLAYER", kWhite, 1, Align::Center, 2);
            DrawFooter({ { "A", "Start now" }, { "B", "Stay here" } });
        }
    };
}

int main(int argc, char** argv)
{
    // Not a name a cable sent it under (nxlink), which is no file.
    if (argc > 0 && argv[0] && std::strstr(argv[0], ".nro") && IsFile(argv[0])) g_program = argv[0];
    Display display;
    if (!display.Open()) return 1;
    // Any controller: a pad's player number is wherever the system put it.
    padConfigureInput(8, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeAny(&pad);
    {
        Launcher launcher(pad, display);
        launcher.Load();
        while (appletMainLoop())
        {
            padUpdate(&pad);
            if (launcher.Step(padGetButtonsDown(&pad), padGetButtons(&pad))) break;
        }
    }
    display.Close();
    return 0;
}
