/* mini-SDL3 for Switch 2 (kaiHEN): the part of the SDL3 API that recompiled games
 * call, for libounce (Trishula only needs these declarations to build). Not SDL: names and
 * signatures follow SDL3 so the upstream sources build unchanged; behaviour is what a
 * single full-screen Switch program needs:
 *   - audio: streams mixed in software into one audren voice (48 kHz stereo);
 *   - gamepad: one pad (handheld + player 1) through libnx pad/hid, with six-axis and
 *     vibration, reported as a Nintendo Switch Pro controller, buttons by position;
 *   - video: one 1280x720 "window"; SDL_GetSwitchNWindow gives OunceVK its NWindow;
 *   - events: a queue fed by SDL_PushEvent, applet exit (SDL_EVENT_QUIT) and pads;
 *   - keyboard, mouse, desktop features: present, inert.
 * Values of enums follow SDL3 where code might store them; the rest only need to be
 * distinct. Add what new upstream code asks for: the build fails on anything missing. */
#ifndef MINI_SDL3_SDL_H
#define MINI_SDL3_SDL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SDLCALL
#define SDL_arraysize(a) (sizeof(a) / sizeof((a)[0]))

typedef uint8_t Uint8;
typedef int8_t Sint8;
typedef uint16_t Uint16;
typedef int16_t Sint16;
typedef uint32_t Uint32;
typedef int32_t Sint32;
typedef uint64_t Uint64;
typedef int64_t Sint64;

#define SDL_NS_PER_MS 1000000ull
#define SDL_STANDARD_GRAVITY 9.80665f
#define SDL_PI_F 3.141592653589793238f

/* ---- init, errors, hints, memory, time ------------------------------------------ */

typedef Uint32 SDL_InitFlags;
#define SDL_INIT_AUDIO    0x00000010u
#define SDL_INIT_VIDEO    0x00000020u
#define SDL_INIT_JOYSTICK 0x00000200u
#define SDL_INIT_GAMEPAD  0x00002000u
#define SDL_INIT_EVENTS   0x00004000u

bool SDL_InitSubSystem(SDL_InitFlags flags);
void SDL_QuitSubSystem(SDL_InitFlags flags);
SDL_InitFlags SDL_WasInit(SDL_InitFlags flags);
const char* SDL_GetError(void);
bool SDL_SetError(const char* fmt, ...);
bool SDL_SetHint(const char* name, const char* value);
#define SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS "SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS"
void SDL_free(void* mem);
Uint64 SDL_GetTicks(void);
Uint64 SDL_GetTicksNS(void);
void SDL_Delay(Uint32 ms);
void SDL_DelayPrecise(Uint64 ns);

/* ---- properties --------------------------------------------------------------- */

typedef Uint32 SDL_PropertiesID;
void* SDL_GetPointerProperty(SDL_PropertiesID props, const char* name, void* default_value);
bool SDL_GetBooleanProperty(SDL_PropertiesID props, const char* name, bool default_value);
Sint64 SDL_GetNumberProperty(SDL_PropertiesID props, const char* name, Sint64 default_value);
#define SDL_PROP_WINDOW_WIN32_HWND_POINTER        "SDL.window.win32.hwnd"
#define SDL_PROP_WINDOW_WIN32_INSTANCE_POINTER    "SDL.window.win32.instance"
#define SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER   "SDL.window.wayland.display"
#define SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER   "SDL.window.wayland.surface"
#define SDL_PROP_WINDOW_X11_DISPLAY_POINTER       "SDL.window.x11.display"
#define SDL_PROP_WINDOW_X11_WINDOW_NUMBER         "SDL.window.x11.window"
#define SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN       "SDL.joystick.cap.rumble"
#define SDL_PROP_GAMEPAD_CAP_RGB_LED_BOOLEAN      "SDL.joystick.cap.rgb_led"

/* ---- threads -------------------------------------------------------------------- */

typedef struct SDL_Thread SDL_Thread;
typedef int (SDLCALL* SDL_ThreadFunction)(void* data);
typedef enum SDL_ThreadPriority {
    SDL_THREAD_PRIORITY_LOW,
    SDL_THREAD_PRIORITY_NORMAL,
    SDL_THREAD_PRIORITY_HIGH,
    SDL_THREAD_PRIORITY_TIME_CRITICAL
} SDL_ThreadPriority;
SDL_Thread* SDL_CreateThread(SDL_ThreadFunction fn, const char* name, void* data);
void SDL_WaitThread(SDL_Thread* thread, int* status);
bool SDL_SetCurrentThreadPriority(SDL_ThreadPriority priority);
bool SDL_SetLinuxThreadPriorityAndPolicy(Sint64 thread_id, int sdl_priority, int sched_policy);

/* ---- audio -------------------------------------------------------------------- */

typedef enum SDL_AudioFormat {
    SDL_AUDIO_UNKNOWN = 0x0000u,
    SDL_AUDIO_S16 = 0x8010u,
    SDL_AUDIO_F32 = 0x8120u
} SDL_AudioFormat;
typedef struct SDL_AudioSpec {
    SDL_AudioFormat format;
    int channels;
    int freq;
} SDL_AudioSpec;
typedef Uint32 SDL_AudioDeviceID;
#define SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK ((SDL_AudioDeviceID)0xFFFFFFFFu)
typedef struct SDL_AudioStream SDL_AudioStream;
typedef void (SDLCALL* SDL_AudioStreamCallback)(void* userdata, SDL_AudioStream* stream,
                                                int additional_amount, int total_amount);
bool SDL_GetAudioDeviceFormat(SDL_AudioDeviceID devid, SDL_AudioSpec* spec, int* sample_frames);
SDL_AudioStream* SDL_OpenAudioDeviceStream(SDL_AudioDeviceID devid, const SDL_AudioSpec* spec,
                                           SDL_AudioStreamCallback callback, void* userdata);
SDL_AudioDeviceID SDL_GetAudioStreamDevice(SDL_AudioStream* stream);
bool SDL_PutAudioStreamData(SDL_AudioStream* stream, const void* buf, int len);
bool SDL_FlushAudioStream(SDL_AudioStream* stream);
bool SDL_ResumeAudioStreamDevice(SDL_AudioStream* stream);
bool SDL_PauseAudioStreamDevice(SDL_AudioStream* stream);
void SDL_DestroyAudioStream(SDL_AudioStream* stream);

/* ---- video -------------------------------------------------------------------- */

typedef Uint32 SDL_DisplayID;
typedef Uint32 SDL_WindowID;
typedef Uint64 SDL_WindowFlags;
typedef struct SDL_Window SDL_Window;
typedef struct SDL_Surface SDL_Surface;
typedef Uint32 SDL_PixelFormat;
#define SDL_WINDOW_FULLSCREEN         0x0000000000000001ull
#define SDL_WINDOW_OCCLUDED           0x0000000000000004ull
#define SDL_WINDOW_HIDDEN             0x0000000000000008ull
#define SDL_WINDOW_RESIZABLE          0x0000000000000020ull
#define SDL_WINDOW_MINIMIZED          0x0000000000000040ull
#define SDL_WINDOW_INPUT_FOCUS        0x0000000000000200ull
#define SDL_WINDOW_HIGH_PIXEL_DENSITY 0x0000000000002000ull
#define SDL_WINDOW_VULKAN             0x0000000010000000ull
#define SDL_WINDOWPOS_CENTERED_MASK   0x2FFF0000u
#define SDL_WINDOWPOS_CENTERED_DISPLAY(X) (SDL_WINDOWPOS_CENTERED_MASK | (X))
#define SDL_WINDOWPOS_CENTERED        SDL_WINDOWPOS_CENTERED_DISPLAY(0)
typedef struct SDL_Rect { int x, y, w, h; } SDL_Rect;
typedef struct SDL_DisplayMode {
    SDL_DisplayID displayID;
    SDL_PixelFormat format;
    int w, h;
    float pixel_density;
    float refresh_rate;
    int refresh_rate_numerator;
    int refresh_rate_denominator;
    void* internal;
} SDL_DisplayMode;

SDL_Window* SDL_CreateWindow(const char* title, int w, int h, SDL_WindowFlags flags);
void SDL_DestroyWindow(SDL_Window* window);
SDL_WindowFlags SDL_GetWindowFlags(SDL_Window* window);
SDL_PropertiesID SDL_GetWindowProperties(SDL_Window* window);
bool SDL_GetWindowSizeInPixels(SDL_Window* window, int* w, int* h);
float SDL_GetWindowPixelDensity(SDL_Window* window);
bool SDL_SetWindowSize(SDL_Window* window, int w, int h);
bool SDL_SetWindowPosition(SDL_Window* window, int x, int y);
bool SDL_SetWindowFullscreen(SDL_Window* window, bool fullscreen);
bool SDL_SetWindowFullscreenMode(SDL_Window* window, const SDL_DisplayMode* mode);
bool SDL_SetWindowIcon(SDL_Window* window, SDL_Surface* icon);
bool SDL_SetWindowRelativeMouseMode(SDL_Window* window, bool enabled);
bool SDL_ShowWindow(SDL_Window* window);
bool SDL_RaiseWindow(SDL_Window* window);
bool SDL_SyncWindow(SDL_Window* window);
SDL_DisplayID SDL_GetDisplayForWindow(SDL_Window* window);
const SDL_DisplayMode* SDL_GetCurrentDisplayMode(SDL_DisplayID display);
const SDL_DisplayMode* SDL_GetDesktopDisplayMode(SDL_DisplayID display);
SDL_DisplayMode** SDL_GetFullscreenDisplayModes(SDL_DisplayID display, int* count);
bool SDL_GetDisplayUsableBounds(SDL_DisplayID display, SDL_Rect* rect);
SDL_Surface* SDL_LoadPNG(const char* file);
void SDL_DestroySurface(SDL_Surface* surface);
bool SDL_ShowCursor(void);
bool SDL_HideCursor(void);
/** Switch extension: the NWindow* to give vkCreateViSurfaceNN. */
void* SDL_GetSwitchNWindow(SDL_Window* window);

typedef Uint32 SDL_MessageBoxFlags;
#define SDL_MESSAGEBOX_ERROR       0x00000010u
#define SDL_MESSAGEBOX_WARNING     0x00000020u
#define SDL_MESSAGEBOX_INFORMATION 0x00000040u
/** Switch: written to stderr (the log on SD); there is no dialog. */
bool SDL_ShowSimpleMessageBox(SDL_MessageBoxFlags flags, const char* title, const char* message, SDL_Window* window);

/* ---- keyboard and mouse (none on a Switch: inert) ------------------------------- */

typedef enum SDL_Scancode {
    SDL_SCANCODE_UNKNOWN = 0,
    SDL_SCANCODE_A = 4, SDL_SCANCODE_B = 5, SDL_SCANCODE_C = 6, SDL_SCANCODE_D = 7,
    SDL_SCANCODE_E = 8, SDL_SCANCODE_F = 9, SDL_SCANCODE_G = 10, SDL_SCANCODE_H = 11,
    SDL_SCANCODE_I = 12, SDL_SCANCODE_J = 13, SDL_SCANCODE_K = 14, SDL_SCANCODE_L = 15,
    SDL_SCANCODE_M = 16, SDL_SCANCODE_N = 17, SDL_SCANCODE_O = 18, SDL_SCANCODE_P = 19,
    SDL_SCANCODE_Q = 20, SDL_SCANCODE_R = 21, SDL_SCANCODE_S = 22, SDL_SCANCODE_T = 23,
    SDL_SCANCODE_U = 24, SDL_SCANCODE_V = 25, SDL_SCANCODE_W = 26, SDL_SCANCODE_X = 27,
    SDL_SCANCODE_Y = 28, SDL_SCANCODE_Z = 29,
    SDL_SCANCODE_1 = 30, SDL_SCANCODE_2 = 31, SDL_SCANCODE_3 = 32, SDL_SCANCODE_4 = 33,
    SDL_SCANCODE_5 = 34, SDL_SCANCODE_6 = 35, SDL_SCANCODE_7 = 36, SDL_SCANCODE_8 = 37,
    SDL_SCANCODE_9 = 38, SDL_SCANCODE_0 = 39,
    SDL_SCANCODE_RETURN = 40, SDL_SCANCODE_ESCAPE = 41, SDL_SCANCODE_BACKSPACE = 42,
    SDL_SCANCODE_TAB = 43, SDL_SCANCODE_SPACE = 44,
    SDL_SCANCODE_F1 = 58, SDL_SCANCODE_F11 = 68, SDL_SCANCODE_F12 = 69,
    SDL_SCANCODE_DELETE = 76, SDL_SCANCODE_RIGHT = 79, SDL_SCANCODE_LEFT = 80,
    SDL_SCANCODE_DOWN = 81, SDL_SCANCODE_UP = 82, SDL_SCANCODE_KP_ENTER = 88,
    SDL_SCANCODE_LCTRL = 224, SDL_SCANCODE_LSHIFT = 225, SDL_SCANCODE_LALT = 226,
    SDL_SCANCODE_RCTRL = 228, SDL_SCANCODE_RSHIFT = 229, SDL_SCANCODE_RALT = 230,
    SDL_SCANCODE_COUNT = 512
} SDL_Scancode;
typedef Uint32 SDL_Keycode;
#define SDLK_SCANCODE_MASK (1u << 30)
#define SDLK_RETURN   0x0000000du
#define SDLK_ESCAPE   0x0000001bu
#define SDLK_BACKSPACE 0x00000008u
#define SDLK_TAB      0x00000009u
#define SDLK_SPACE    0x00000020u
#define SDLK_A        0x00000061u
#define SDLK_D        0x00000064u
#define SDLK_F11      0x40000044u
#define SDLK_F12      0x40000045u
#define SDLK_RIGHT    0x4000004fu
#define SDLK_LEFT     0x40000050u
#define SDLK_DOWN     0x40000051u
#define SDLK_UP       0x40000052u
#define SDLK_KP_ENTER 0x40000058u
typedef Uint16 SDL_Keymod;
#define SDL_KMOD_NONE  0x0000u
#define SDL_KMOD_SHIFT 0x0003u
#define SDL_KMOD_CTRL  0x00c0u
#define SDL_KMOD_ALT   0x0300u
const bool* SDL_GetKeyboardState(int* numkeys);
SDL_Window* SDL_GetKeyboardFocus(void);
const char* SDL_GetScancodeName(SDL_Scancode scancode);

typedef Uint32 SDL_MouseID;
typedef Uint32 SDL_MouseButtonFlags;
#define SDL_BUTTON_LEFT   1
#define SDL_BUTTON_MIDDLE 2
#define SDL_BUTTON_RIGHT  3
#define SDL_BUTTON_X1     4
#define SDL_BUTTON_X2     5
#define SDL_BUTTON_MASK(X) (1u << ((X) - 1))
typedef enum SDL_MouseWheelDirection { SDL_MOUSEWHEEL_NORMAL, SDL_MOUSEWHEEL_FLIPPED } SDL_MouseWheelDirection;
SDL_MouseButtonFlags SDL_GetMouseState(float* x, float* y);

/* ---- gamepad ------------------------------------------------------------------ */

typedef Uint32 SDL_JoystickID;
typedef struct SDL_GUID { Uint8 data[16]; } SDL_GUID;
typedef struct SDL_Gamepad SDL_Gamepad;
typedef enum SDL_GamepadType {
    SDL_GAMEPAD_TYPE_UNKNOWN = 0,
    SDL_GAMEPAD_TYPE_STANDARD,
    SDL_GAMEPAD_TYPE_XBOX360,
    SDL_GAMEPAD_TYPE_XBOXONE,
    SDL_GAMEPAD_TYPE_PS3,
    SDL_GAMEPAD_TYPE_PS4,
    SDL_GAMEPAD_TYPE_PS5,
    SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO,
    SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT,
    SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT,
    SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR,
    SDL_GAMEPAD_TYPE_GAMECUBE,
    SDL_GAMEPAD_TYPE_STEAM,
    SDL_GAMEPAD_TYPE_COUNT
} SDL_GamepadType;
typedef enum SDL_GamepadButton {
    SDL_GAMEPAD_BUTTON_INVALID = -1,
    SDL_GAMEPAD_BUTTON_SOUTH,
    SDL_GAMEPAD_BUTTON_EAST,
    SDL_GAMEPAD_BUTTON_WEST,
    SDL_GAMEPAD_BUTTON_NORTH,
    SDL_GAMEPAD_BUTTON_BACK,
    SDL_GAMEPAD_BUTTON_GUIDE,
    SDL_GAMEPAD_BUTTON_START,
    SDL_GAMEPAD_BUTTON_LEFT_STICK,
    SDL_GAMEPAD_BUTTON_RIGHT_STICK,
    SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
    SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
    SDL_GAMEPAD_BUTTON_DPAD_UP,
    SDL_GAMEPAD_BUTTON_DPAD_DOWN,
    SDL_GAMEPAD_BUTTON_DPAD_LEFT,
    SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
    SDL_GAMEPAD_BUTTON_MISC1,
    SDL_GAMEPAD_BUTTON_COUNT
} SDL_GamepadButton;
typedef enum SDL_GamepadAxis {
    SDL_GAMEPAD_AXIS_INVALID = -1,
    SDL_GAMEPAD_AXIS_LEFTX,
    SDL_GAMEPAD_AXIS_LEFTY,
    SDL_GAMEPAD_AXIS_RIGHTX,
    SDL_GAMEPAD_AXIS_RIGHTY,
    SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
    SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
    SDL_GAMEPAD_AXIS_COUNT
} SDL_GamepadAxis;
typedef enum SDL_SensorType {
    SDL_SENSOR_INVALID = -1,
    SDL_SENSOR_UNKNOWN,
    SDL_SENSOR_ACCEL,
    SDL_SENSOR_GYRO
} SDL_SensorType;

SDL_JoystickID* SDL_GetGamepads(int* count);
SDL_GUID SDL_GetGamepadGUIDForID(SDL_JoystickID instance_id);
SDL_Gamepad* SDL_OpenGamepad(SDL_JoystickID instance_id);
void SDL_CloseGamepad(SDL_Gamepad* gamepad);
bool SDL_GamepadConnected(SDL_Gamepad* gamepad);
SDL_PropertiesID SDL_GetGamepadProperties(SDL_Gamepad* gamepad);
SDL_GamepadType SDL_GetGamepadType(SDL_Gamepad* gamepad);
const char* SDL_GetGamepadName(SDL_Gamepad* gamepad);
void SDL_UpdateGamepads(void);
bool SDL_GetGamepadButton(SDL_Gamepad* gamepad, SDL_GamepadButton button);
Sint16 SDL_GetGamepadAxis(SDL_Gamepad* gamepad, SDL_GamepadAxis axis);
bool SDL_GamepadHasSensor(SDL_Gamepad* gamepad, SDL_SensorType type);
bool SDL_SetGamepadSensorEnabled(SDL_Gamepad* gamepad, SDL_SensorType type, bool enabled);
bool SDL_GetGamepadSensorData(SDL_Gamepad* gamepad, SDL_SensorType type, float* data, int num_values);
bool SDL_RumbleGamepad(SDL_Gamepad* gamepad, Uint16 low_frequency_rumble, Uint16 high_frequency_rumble, Uint32 duration_ms);
bool SDL_SetGamepadLED(SDL_Gamepad* gamepad, Uint8 red, Uint8 green, Uint8 blue);

/* ---- events ------------------------------------------------------------------- */

typedef enum SDL_EventType {
    SDL_EVENT_FIRST = 0,
    SDL_EVENT_QUIT = 0x100,
    SDL_EVENT_DISPLAY_ORIENTATION = 0x151,
    SDL_EVENT_DISPLAY_ADDED,
    SDL_EVENT_DISPLAY_REMOVED,
    SDL_EVENT_DISPLAY_MOVED,
    SDL_EVENT_DISPLAY_DESKTOP_MODE_CHANGED,
    SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED,
    SDL_EVENT_WINDOW_SHOWN = 0x202,
    SDL_EVENT_WINDOW_HIDDEN,
    SDL_EVENT_WINDOW_EXPOSED,
    SDL_EVENT_WINDOW_MOVED,
    SDL_EVENT_WINDOW_RESIZED,
    SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED,
    SDL_EVENT_WINDOW_METAL_VIEW_RESIZED,
    SDL_EVENT_WINDOW_MINIMIZED,
    SDL_EVENT_WINDOW_MAXIMIZED,
    SDL_EVENT_WINDOW_RESTORED,
    SDL_EVENT_WINDOW_MOUSE_ENTER,
    SDL_EVENT_WINDOW_MOUSE_LEAVE,
    SDL_EVENT_WINDOW_FOCUS_GAINED,
    SDL_EVENT_WINDOW_FOCUS_LOST,
    SDL_EVENT_WINDOW_CLOSE_REQUESTED,
    SDL_EVENT_WINDOW_HIT_TEST,
    SDL_EVENT_WINDOW_ICCPROF_CHANGED,
    SDL_EVENT_WINDOW_DISPLAY_CHANGED,
    SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED,
    SDL_EVENT_WINDOW_SAFE_AREA_CHANGED,
    SDL_EVENT_WINDOW_OCCLUDED,
    SDL_EVENT_WINDOW_ENTER_FULLSCREEN,
    SDL_EVENT_WINDOW_LEAVE_FULLSCREEN,
    SDL_EVENT_KEY_DOWN = 0x300,
    SDL_EVENT_KEY_UP,
    SDL_EVENT_MOUSE_MOTION = 0x400,
    SDL_EVENT_MOUSE_BUTTON_DOWN,
    SDL_EVENT_MOUSE_BUTTON_UP,
    SDL_EVENT_MOUSE_WHEEL,
    SDL_EVENT_JOYSTICK_ADDED = 0x605,
    SDL_EVENT_JOYSTICK_REMOVED,
    SDL_EVENT_GAMEPAD_AXIS_MOTION = 0x650,
    SDL_EVENT_GAMEPAD_BUTTON_DOWN,
    SDL_EVENT_GAMEPAD_BUTTON_UP,
    SDL_EVENT_GAMEPAD_ADDED,
    SDL_EVENT_GAMEPAD_REMOVED,
    SDL_EVENT_AUDIO_DEVICE_ADDED = 0x1100,
    SDL_EVENT_AUDIO_DEVICE_REMOVED,
    SDL_EVENT_AUDIO_DEVICE_FORMAT_CHANGED,
    SDL_EVENT_USER = 0x8000,
    SDL_EVENT_LAST = 0xFFFF
} SDL_EventType;

typedef struct SDL_CommonEvent { Uint32 type; Uint32 reserved; Uint64 timestamp; } SDL_CommonEvent;
typedef struct SDL_DisplayEvent {
    Uint32 type; Uint32 reserved; Uint64 timestamp;
    SDL_DisplayID displayID; Sint32 data1; Sint32 data2;
} SDL_DisplayEvent;
typedef struct SDL_WindowEvent {
    Uint32 type; Uint32 reserved; Uint64 timestamp;
    SDL_WindowID windowID; Sint32 data1; Sint32 data2;
} SDL_WindowEvent;
typedef struct SDL_KeyboardEvent {
    Uint32 type; Uint32 reserved; Uint64 timestamp;
    SDL_WindowID windowID; Uint32 which; SDL_Scancode scancode; SDL_Keycode key; SDL_Keymod mod;
    Uint16 raw; bool down; bool repeat;
} SDL_KeyboardEvent;
typedef struct SDL_MouseMotionEvent {
    Uint32 type; Uint32 reserved; Uint64 timestamp;
    SDL_WindowID windowID; SDL_MouseID which; SDL_MouseButtonFlags state;
    float x, y, xrel, yrel;
} SDL_MouseMotionEvent;
typedef struct SDL_MouseButtonEvent {
    Uint32 type; Uint32 reserved; Uint64 timestamp;
    SDL_WindowID windowID; SDL_MouseID which; Uint8 button; bool down; Uint8 clicks; Uint8 padding;
    float x, y;
} SDL_MouseButtonEvent;
typedef struct SDL_MouseWheelEvent {
    Uint32 type; Uint32 reserved; Uint64 timestamp;
    SDL_WindowID windowID; SDL_MouseID which; float x, y; SDL_MouseWheelDirection direction;
    float mouse_x, mouse_y; Sint32 integer_x, integer_y;
} SDL_MouseWheelEvent;
typedef struct SDL_GamepadDeviceEvent {
    Uint32 type; Uint32 reserved; Uint64 timestamp; SDL_JoystickID which;
} SDL_GamepadDeviceEvent;
typedef struct SDL_GamepadButtonEvent {
    Uint32 type; Uint32 reserved; Uint64 timestamp; SDL_JoystickID which; Uint8 button; bool down;
} SDL_GamepadButtonEvent;
typedef struct SDL_GamepadAxisEvent {
    Uint32 type; Uint32 reserved; Uint64 timestamp; SDL_JoystickID which; Uint8 axis; Sint16 value;
} SDL_GamepadAxisEvent;
typedef struct SDL_AudioDeviceEvent {
    Uint32 type; Uint32 reserved; Uint64 timestamp; SDL_AudioDeviceID which; bool recording;
} SDL_AudioDeviceEvent;
typedef struct SDL_UserEvent {
    Uint32 type; Uint32 reserved; Uint64 timestamp;
    SDL_WindowID windowID; Sint32 code; void* data1; void* data2;
} SDL_UserEvent;
typedef union SDL_Event {
    Uint32 type;
    SDL_CommonEvent common;
    SDL_DisplayEvent display;
    SDL_WindowEvent window;
    SDL_KeyboardEvent key;
    SDL_MouseMotionEvent motion;
    SDL_MouseButtonEvent button;
    SDL_MouseWheelEvent wheel;
    SDL_GamepadDeviceEvent gdevice;
    SDL_GamepadButtonEvent gbutton;
    SDL_GamepadAxisEvent gaxis;
    SDL_AudioDeviceEvent adevice;
    SDL_UserEvent user;
    Uint8 padding[128];
} SDL_Event;

typedef bool (SDLCALL* SDL_EventFilter)(void* userdata, SDL_Event* event);
Uint32 SDL_RegisterEvents(int numevents);
bool SDL_PushEvent(SDL_Event* event);
bool SDL_PollEvent(SDL_Event* event);
bool SDL_WaitEventTimeout(SDL_Event* event, Sint32 timeout_ms);
void SDL_PumpEvents(void);
bool SDL_AddEventWatch(SDL_EventFilter filter, void* userdata);
void SDL_RemoveEventWatch(SDL_EventFilter filter, void* userdata);

#ifdef __cplusplus
}
#endif

#endif
