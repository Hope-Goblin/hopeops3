// The stand-in for the console (switch.h). HOST_SCRIPT is what is pressed, a
// letter each: u d l r a b x + , '.' for half a second without, 's' for a
// picture (<HOST_OUT>/<n>.ppm). The run ends with the script.
//   HOST_LINES=720     no 1080p window
//   HOST_APPLET=1      started from the album
//   HOST_KEYS=<text>   what the keyboard answers
//   HOST_ALL=1         a picture of every frame
#include "switch.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace
{
    std::string script = std::getenv("HOST_SCRIPT") ? std::getenv("HOST_SCRIPT") : ".s";
    size_t at = 0;
    int wait = 0, pictures = 0;
    bool wanted = false;
    u64 frames = 0;
    std::vector<u32> window;
    const auto started = std::chrono::steady_clock::now();
}

void padConfigureInput(u32, u32) {}
void padInitializeAny(PadState* pad) { *pad = {}; }
void padUpdate(PadState* pad)
{
    pad->down = pad->held = 0;
    if (wait > 0) { wait--; return; }
    if (at >= script.size()) return;
    const char c = script[at++];
    switch (c)
    {
    case 'u': pad->down = HidNpadButton_AnyUp; break;
    case 'd': pad->down = HidNpadButton_AnyDown; break;
    case 'l': pad->down = HidNpadButton_AnyLeft; break;
    case 'r': pad->down = HidNpadButton_AnyRight; break;
    case 'a': pad->down = HidNpadButton_A; break;
    case 'b': pad->down = HidNpadButton_B; break;
    case 'x': pad->down = HidNpadButton_X; break;
    case '+': pad->down = HidNpadButton_Plus; break;
    case '.': wait = 30; break;
    case 's': wanted = true; break;
    }
    pad->held = pad->down;
}
u64 padGetButtonsDown(const PadState* pad) { return pad->down; }
u64 padGetButtons(const PadState* pad) { return pad->held; }

NWindow* nwindowGetDefault() { return nullptr; }
Result framebufferCreate(Framebuffer* fb, NWindow*, u32 width, u32 height, u32, u32)
{
    const char* const lines = std::getenv("HOST_LINES");
    if (lines && height > u32(std::atoi(lines))) return 1;
    window.assign(size_t(width) * height, 0);
    *fb = { width, height, window.data() };
    return 0;
}
Result framebufferMakeLinear(Framebuffer*) { return 0; }
void* framebufferBegin(Framebuffer* fb, u32* stride)
{
    *stride = fb->width * 4;
    return fb->pixels;
}
void framebufferEnd(Framebuffer* fb)
{
    frames++;
    if (std::getenv("HOST_ALL")) wanted = true;
    if (!wanted) return;
    wanted = false;
    const char* const folder = std::getenv("HOST_OUT") ? std::getenv("HOST_OUT") : ".";
    char path[512];
    std::snprintf(path, sizeof path, "%s/%02d.ppm", folder, pictures++);
    if (FILE* file = std::fopen(path, "wb"))
    {
        std::fprintf(file, "P6 %u %u 255\n", fb->width, fb->height);
        for (size_t i = 0; i < size_t(fb->width) * fb->height; i++) std::fwrite(&fb->pixels[i], 3, 1, file);
        std::fclose(file);
    }
}
void framebufferClose(Framebuffer*)
{
    const double all = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    std::printf("%llu frames, %.1f ms each with the start\n", (unsigned long long)frames, all * 1000 / double(frames ? frames : 1));
}

// Time goes by the frame, so that a run is the same every time.
u64 armGetSystemTick() { return 1000000000ull + frames * 16666667ull; }
bool appletMainLoop() { return at < script.size() || wait > 0; }
bool envHasNextLoad() { return true; }
Result envSetNextLoad(const char* path, const char* argv)
{
    std::printf("next: %s %s\n", path, argv);
    return 0;
}

Result accountInitialize(int) { return 0; }
void accountExit() {}
Result accountGetPreselectedUser(AccountUid*) { return 1; }
Result accountGetLastOpenedUser(AccountUid* uid) { uid->uid[0] = 1; return 0; }
bool accountUidIsValid(const AccountUid* uid) { return uid->uid[0] != 0; }
Result accountGetProfile(AccountProfile*, AccountUid) { return 0; }
Result accountProfileGet(AccountProfile*, AccountUserData*, AccountProfileBase* base) { std::strcpy(base->nickname, "Player One"); return 0; }
void accountProfileClose(AccountProfile*) {}
Result setsysInitialize() { return 0; }
void setsysExit() {}
Result setsysGetDeviceNickname(SetSysDeviceNickName*) { return 1; }
Result setsysGetFirmwareVersion(SetSysFirmwareVersion* v) { std::strcpy(v->display_version, "20.0.0"); return 0; }
Result splInitialize() { return 0; }
void splExit() {}
Result splGetConfig(SplConfigItem item, u64* value) { *value = 9; return item == SplConfigItem_HardwareType ? 0 : 1; }
AppletType appletGetAppletType() { return std::getenv("HOST_APPLET") ? AppletType_LibraryApplet : AppletType_Application; }
Result svcGetInfo(u64* out, u32, u32, u64) { *out = std::getenv("HOST_APPLET") ? 400ull << 20 : 8831ull << 20; return 0; }

Result swkbdCreate(SwkbdConfig*, int) { return 0; }
void swkbdConfigMakePresetDefault(SwkbdConfig*) {}
void swkbdConfigSetHeaderText(SwkbdConfig*, const char*) {}
void swkbdConfigSetGuideText(SwkbdConfig*, const char*) {}
void swkbdConfigSetInitialText(SwkbdConfig*, const char*) {}
void swkbdConfigSetStringLenMax(SwkbdConfig*, u32) {}
Result swkbdShow(SwkbdConfig*, char* out, size_t size)
{
    const char* const keys = std::getenv("HOST_KEYS");
    if (!keys) return 1;
    std::snprintf(out, size, "%s", keys);
    return 0;
}
void swkbdClose(SwkbdConfig*) {}
