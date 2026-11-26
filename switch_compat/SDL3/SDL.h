/*
 * A small stand-in for SDL3 on the Nintendo Switch.
 *
 * SDL3 has no Horizon backend, and the Switch layer of the SDK does its own
 * window, input and audio. A few files shared with the desktop build still call
 * SDL for side jobs: the WMA/PCM players, file and message dialogs, a startup
 * progress window, and (in titles) gamepads, sensors and locales. This header
 * declares only that subset, with SDL3's names and signatures, and
 * sdl3_shim_switch.cpp implements it:
 *
 *   - audio streams are real (audout, see the .cpp);
 *   - dialogs report "cancelled", message boxes go to the log and pick the
 *     default button;
 *   - one gamepad (player 1, read from HID, face buttons by letter);
 *   - windows, renderers and sensors do not exist (creation fails,
 *     enumerations are empty);
 *   - files are stdio.
 *
 * Callers already handle each of those failures, since SDL can fail the same
 * way on desktop.
 */
#pragma once

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SDLCALL
#define SDL_PLATFORM_HORIZON 1

typedef uint8_t Uint8;
typedef int16_t Sint16;
typedef uint16_t Uint16;
typedef int32_t Sint32;
typedef uint32_t Uint32;
typedef int64_t Sint64;
typedef uint64_t Uint64;

/* ---- init, errors, time --------------------------------------------- */
typedef Uint32 SDL_InitFlags;
#define SDL_INIT_AUDIO 0x00000010u
#define SDL_INIT_VIDEO 0x00000020u
#define SDL_INIT_JOYSTICK 0x00000200u
#define SDL_INIT_HAPTIC 0x00001000u
#define SDL_INIT_GAMEPAD 0x00002000u
#define SDL_INIT_EVENTS 0x00004000u
#define SDL_INIT_SENSOR 0x00008000u

bool SDL_Init(SDL_InitFlags flags);
bool SDL_InitSubSystem(SDL_InitFlags flags);
void SDL_QuitSubSystem(SDL_InitFlags flags);
SDL_InitFlags SDL_WasInit(SDL_InitFlags flags);
const char* SDL_GetError(void);
bool SDL_SetError(const char* fmt, ...);
#define SDL_Unsupported() SDL_SetError("That operation is not supported")
Uint64 SDL_GetTicks(void);
void SDL_Delay(Uint32 ms);
void SDL_free(void* mem);
void SDL_PumpEvents(void);
bool SDL_SetHint(const char* name, const char* value);
#define SDL_HINT_ANDROID_TRAP_BACK_BUTTON "SDL_ANDROID_TRAP_BACK_BUTTON"
bool SDL_OpenURL(const char* url);

/* ---- audio ------------------------------------------------------------- */
typedef Uint32 SDL_AudioDeviceID;
#define SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK ((SDL_AudioDeviceID)0xFFFFFFFFu)
typedef enum SDL_AudioFormat {
  SDL_AUDIO_UNKNOWN = 0x0000u,
  SDL_AUDIO_S16LE = 0x8010u,
  SDL_AUDIO_S32LE = 0x8020u,
  SDL_AUDIO_F32LE = 0x8120u,
} SDL_AudioFormat;
typedef struct SDL_AudioSpec {
  SDL_AudioFormat format;
  int channels;
  int freq;
} SDL_AudioSpec;
typedef struct SDL_AudioStream SDL_AudioStream;
typedef void(* SDL_AudioStreamCallback)(void* userdata, SDL_AudioStream* stream,
                                        int additional_amount, int total_amount);
SDL_AudioStream* SDL_OpenAudioDeviceStream(SDL_AudioDeviceID devid, const SDL_AudioSpec* spec,
                                           SDL_AudioStreamCallback callback, void* userdata);
void SDL_DestroyAudioStream(SDL_AudioStream* stream);
bool SDL_PutAudioStreamData(SDL_AudioStream* stream, const void* buf, int len);
bool SDL_FlushAudioStream(SDL_AudioStream* stream);
int SDL_GetAudioStreamQueued(SDL_AudioStream* stream);
bool SDL_SetAudioStreamGain(SDL_AudioStream* stream, float gain);
bool SDL_GetAudioStreamFormat(SDL_AudioStream* stream, SDL_AudioSpec* src_spec,
                              SDL_AudioSpec* dst_spec);
bool SDL_SetAudioStreamFormat(SDL_AudioStream* stream, const SDL_AudioSpec* src_spec,
                              const SDL_AudioSpec* dst_spec);
bool SDL_PauseAudioStreamDevice(SDL_AudioStream* stream);
bool SDL_ResumeAudioStreamDevice(SDL_AudioStream* stream);

/* ---- files (IOStream over stdio) -------------------------------------- */
typedef struct SDL_IOStream SDL_IOStream;
typedef enum SDL_IOWhence { SDL_IO_SEEK_SET, SDL_IO_SEEK_CUR, SDL_IO_SEEK_END } SDL_IOWhence;
SDL_IOStream* SDL_IOFromFile(const char* file, const char* mode);
bool SDL_CloseIO(SDL_IOStream* context);
Sint64 SDL_GetIOSize(SDL_IOStream* context);
Sint64 SDL_SeekIO(SDL_IOStream* context, Sint64 offset, SDL_IOWhence whence);
size_t SDL_ReadIO(SDL_IOStream* context, void* ptr, size_t size);
char* SDL_GetPrefPath(const char* org, const char* app);

/* ---- dialogs and message boxes ---------------------------------------- */
typedef struct SDL_Window SDL_Window;
typedef struct SDL_DialogFileFilter {
  const char* name;
  const char* pattern;
} SDL_DialogFileFilter;
typedef void(* SDL_DialogFileCallback)(void* userdata, const char* const* filelist, int filter);
typedef enum SDL_FileDialogType {
  SDL_FILEDIALOG_OPENFILE,
  SDL_FILEDIALOG_SAVEFILE,
  SDL_FILEDIALOG_OPENFOLDER
} SDL_FileDialogType;
void SDL_ShowOpenFileDialog(SDL_DialogFileCallback callback, void* userdata, SDL_Window* window,
                            const SDL_DialogFileFilter* filters, int nfilters,
                            const char* default_location, bool allow_many);
void SDL_ShowSaveFileDialog(SDL_DialogFileCallback callback, void* userdata, SDL_Window* window,
                            const SDL_DialogFileFilter* filters, int nfilters,
                            const char* default_location);
void SDL_ShowOpenFolderDialog(SDL_DialogFileCallback callback, void* userdata, SDL_Window* window,
                              const char* default_location, bool allow_many);

typedef Uint32 SDL_MessageBoxFlags;
#define SDL_MESSAGEBOX_ERROR 0x00000010u
#define SDL_MESSAGEBOX_WARNING 0x00000020u
#define SDL_MESSAGEBOX_INFORMATION 0x00000040u
typedef Uint32 SDL_MessageBoxButtonFlags;
#define SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT 0x00000001u
#define SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT 0x00000002u
typedef struct SDL_MessageBoxButtonData {
  SDL_MessageBoxButtonFlags flags;
  int buttonID;
  const char* text;
} SDL_MessageBoxButtonData;
typedef struct SDL_MessageBoxColorScheme SDL_MessageBoxColorScheme;
typedef struct SDL_MessageBoxData {
  SDL_MessageBoxFlags flags;
  SDL_Window* window;
  const char* title;
  const char* message;
  int numbuttons;
  const SDL_MessageBoxButtonData* buttons;
  const SDL_MessageBoxColorScheme* colorScheme;
} SDL_MessageBoxData;
bool SDL_ShowMessageBox(const SDL_MessageBoxData* messageboxdata, int* buttonid);
bool SDL_ShowSimpleMessageBox(SDL_MessageBoxFlags flags, const char* title, const char* message,
                              SDL_Window* window);

/* ---- video (no windows exist) ----------------------------------------- */
typedef Uint32 SDL_DisplayID;
typedef Uint32 SDL_PropertiesID;
typedef Uint64 SDL_WindowFlags;
#define SDL_WINDOW_FULLSCREEN 0x0000000000000001ull
#define SDL_WINDOW_RESIZABLE 0x0000000000000020ull
#define SDL_WINDOW_HIGH_PIXEL_DENSITY 0x0000000000002000ull
typedef enum SDL_DisplayOrientation {
  SDL_ORIENTATION_UNKNOWN,
  SDL_ORIENTATION_LANDSCAPE,
  SDL_ORIENTATION_LANDSCAPE_FLIPPED,
  SDL_ORIENTATION_PORTRAIT,
  SDL_ORIENTATION_PORTRAIT_FLIPPED
} SDL_DisplayOrientation;
typedef struct SDL_Renderer SDL_Renderer;
typedef struct SDL_Texture SDL_Texture;
typedef struct SDL_Surface SDL_Surface;
typedef struct SDL_FRect {
  float x, y, w, h;
} SDL_FRect;
typedef enum SDL_PixelFormat { SDL_PIXELFORMAT_RGBA32 = 0x16762004u } SDL_PixelFormat;
typedef enum SDL_ScaleMode { SDL_SCALEMODE_NEAREST, SDL_SCALEMODE_LINEAR } SDL_ScaleMode;

SDL_Window* SDL_CreateWindow(const char* title, int w, int h, SDL_WindowFlags flags);
void SDL_DestroyWindow(SDL_Window* window);
SDL_Window** SDL_GetWindows(int* count);
SDL_PropertiesID SDL_GetWindowProperties(SDL_Window* window);
void* SDL_GetPointerProperty(SDL_PropertiesID props, const char* name, void* default_value);
SDL_DisplayID SDL_GetPrimaryDisplay(void);
float SDL_GetDisplayContentScale(SDL_DisplayID displayID);
SDL_DisplayOrientation SDL_GetCurrentDisplayOrientation(SDL_DisplayID displayID);
SDL_DisplayOrientation SDL_GetNaturalDisplayOrientation(SDL_DisplayID displayID);
SDL_Renderer* SDL_CreateRenderer(SDL_Window* window, const char* name);
void SDL_DestroyRenderer(SDL_Renderer* renderer);
const char* SDL_GetRendererName(SDL_Renderer* renderer);
bool SDL_GetRenderOutputSize(SDL_Renderer* renderer, int* w, int* h);
bool SDL_SetRenderScale(SDL_Renderer* renderer, float scaleX, float scaleY);
bool SDL_SetRenderDrawColor(SDL_Renderer* renderer, Uint8 r, Uint8 g, Uint8 b, Uint8 a);
bool SDL_RenderClear(SDL_Renderer* renderer);
bool SDL_RenderFillRect(SDL_Renderer* renderer, const SDL_FRect* rect);
bool SDL_RenderRect(SDL_Renderer* renderer, const SDL_FRect* rect);
bool SDL_RenderTexture(SDL_Renderer* renderer, SDL_Texture* texture, const SDL_FRect* srcrect,
                       const SDL_FRect* dstrect);
bool SDL_RenderDebugText(SDL_Renderer* renderer, float x, float y, const char* str);
bool SDL_RenderPresent(SDL_Renderer* renderer);
SDL_Surface* SDL_CreateSurfaceFrom(int width, int height, SDL_PixelFormat format, void* pixels,
                                   int pitch);
void SDL_DestroySurface(SDL_Surface* surface);
SDL_Texture* SDL_CreateTextureFromSurface(SDL_Renderer* renderer, SDL_Surface* surface);
bool SDL_SetTextureScaleMode(SDL_Texture* texture, SDL_ScaleMode scaleMode);
void SDL_DestroyTexture(SDL_Texture* texture);

/* ---- events ------------------------------------------------------------ */
typedef Uint32 SDL_EventType;
#define SDL_EVENT_SENSOR_UPDATE 0x1200u
void SDL_SetEventEnabled(Uint32 type, bool enabled);

/* ---- gamepads and sensors (none: the SDK reads the controllers) ------ */
typedef Uint32 SDL_JoystickID;
typedef struct SDL_Gamepad SDL_Gamepad;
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
  SDL_GAMEPAD_BUTTON_DPAD_RIGHT
} SDL_GamepadButton;
typedef enum SDL_GamepadAxis {
  SDL_GAMEPAD_AXIS_INVALID = -1,
  SDL_GAMEPAD_AXIS_LEFTX,
  SDL_GAMEPAD_AXIS_LEFTY,
  SDL_GAMEPAD_AXIS_RIGHTX,
  SDL_GAMEPAD_AXIS_RIGHTY,
  SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
  SDL_GAMEPAD_AXIS_RIGHT_TRIGGER
} SDL_GamepadAxis;
SDL_JoystickID* SDL_GetGamepads(int* count);
SDL_Gamepad* SDL_OpenGamepad(SDL_JoystickID instance_id);
void SDL_CloseGamepad(SDL_Gamepad* gamepad);
bool SDL_GamepadConnected(SDL_Gamepad* gamepad);
void SDL_UpdateGamepads(void);
bool SDL_GetGamepadButton(SDL_Gamepad* gamepad, SDL_GamepadButton button);
Sint16 SDL_GetGamepadAxis(SDL_Gamepad* gamepad, SDL_GamepadAxis axis);

typedef Uint32 SDL_SensorID;
typedef struct SDL_Sensor SDL_Sensor;
typedef enum SDL_SensorType {
  SDL_SENSOR_INVALID = -1,
  SDL_SENSOR_UNKNOWN,
  SDL_SENSOR_ACCEL,
  SDL_SENSOR_GYRO
} SDL_SensorType;
SDL_SensorID* SDL_GetSensors(int* count);
SDL_SensorType SDL_GetSensorTypeForID(SDL_SensorID instance_id);
SDL_Sensor* SDL_OpenSensor(SDL_SensorID instance_id);
void SDL_CloseSensor(SDL_Sensor* sensor);
const char* SDL_GetSensorName(SDL_Sensor* sensor);
bool SDL_GetSensorData(SDL_Sensor* sensor, float* data, int num_values);

/* ---- locale ------------------------------------------------------------ */
typedef struct SDL_Locale {
  const char* language;
  const char* country;
} SDL_Locale;
SDL_Locale** SDL_GetPreferredLocales(int* count);

#ifdef __cplusplus
}
#endif
