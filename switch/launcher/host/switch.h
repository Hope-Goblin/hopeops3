#pragma once
// What the launcher uses of the console's library, on a PC: the real
// launcher's code runs with buttons out of a script and its pictures go to
// files. For looking at the launcher without a console; nothing here is in
// the program for one.
#include <cstddef>
#include <cstdint>

using u8 = uint8_t;
using u32 = uint32_t;
using u64 = uint64_t;
using Result = u32;
#define R_FAILED(rc) ((rc) != 0)
#define R_SUCCEEDED(rc) ((rc) == 0)

enum : u64
{
    HidNpadButton_A = 1 << 0, HidNpadButton_B = 1 << 1, HidNpadButton_X = 1 << 2, HidNpadButton_Y = 1 << 3, HidNpadButton_Plus = 1 << 10,
    HidNpadButton_AnyLeft = 1 << 12, HidNpadButton_AnyUp = 1 << 13, HidNpadButton_AnyRight = 1 << 14, HidNpadButton_AnyDown = 1 << 15,
};
enum { HidNpadStyleSet_NpadStandard = 0, PIXEL_FORMAT_RGBA_8888 = 1, AccountServiceType_Application = 0 };
struct PadState { u64 down = 0, held = 0; };
void padConfigureInput(u32, u32);
void padInitializeAny(PadState*);
void padUpdate(PadState*);
u64 padGetButtonsDown(const PadState*);
u64 padGetButtons(const PadState*);

struct NWindow;
struct Framebuffer { u32 width, height; u32* pixels; };
NWindow* nwindowGetDefault();
Result framebufferCreate(Framebuffer*, NWindow*, u32, u32, u32, u32);
Result framebufferMakeLinear(Framebuffer*);
void* framebufferBegin(Framebuffer*, u32* stride);
void framebufferEnd(Framebuffer*);
void framebufferClose(Framebuffer*);

u64 armGetSystemTick();
inline u64 armTicksToNs(u64 t) { return t; }
inline u64 armNsToTicks(u64 t) { return t; }
bool appletMainLoop();
bool envHasNextLoad();
Result envSetNextLoad(const char*, const char*);

struct AccountUid { u64 uid[2]; };
struct AccountProfile {};
struct AccountProfileBase { char nickname[0x20]; };
struct AccountUserData;
Result accountInitialize(int);
void accountExit();
Result accountGetPreselectedUser(AccountUid*);
Result accountGetLastOpenedUser(AccountUid*);
bool accountUidIsValid(const AccountUid*);
Result accountGetProfile(AccountProfile*, AccountUid);
Result accountProfileGet(AccountProfile*, AccountUserData*, AccountProfileBase*);
void accountProfileClose(AccountProfile*);
struct SetSysDeviceNickName { char nickname[0x80]; };
struct SetSysFirmwareVersion { char display_version[0x18]; };
Result setsysInitialize();
void setsysExit();
Result setsysGetDeviceNickname(SetSysDeviceNickName*);
Result setsysGetFirmwareVersion(SetSysFirmwareVersion*);
enum SplConfigItem : u32 { SplConfigItem_HardwareType = 1 };
Result splInitialize();
void splExit();
Result splGetConfig(SplConfigItem, u64*);
enum AppletType { AppletType_Application = 0, AppletType_SystemApplication = 1, AppletType_LibraryApplet = 2 };
AppletType appletGetAppletType();
enum { InfoType_TotalMemorySize = 6 };
constexpr u32 CUR_PROCESS_HANDLE = 0xFFFF8001;
Result svcGetInfo(u64*, u32, u32, u64);

struct SwkbdConfig {};
Result swkbdCreate(SwkbdConfig*, int);
void swkbdConfigMakePresetDefault(SwkbdConfig*);
void swkbdConfigSetHeaderText(SwkbdConfig*, const char*);
void swkbdConfigSetGuideText(SwkbdConfig*, const char*);
void swkbdConfigSetInitialText(SwkbdConfig*, const char*);
void swkbdConfigSetStringLenMax(SwkbdConfig*, u32);
Result swkbdShow(SwkbdConfig*, char*, size_t);
void swkbdClose(SwkbdConfig*);
