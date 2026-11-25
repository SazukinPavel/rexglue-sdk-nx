/**
 * @file        core/sdl3_shim_switch.cpp
 * @brief       The SDL3 subset of switch_compat/SDL3/SDL.h, for Horizon.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * What each part does is in the header. Audio streams are a paced sink for
 * now: the data is dropped, but the queue drains at the stream's own rate, so a
 * player that waits on SDL_GetAudioStreamQueued keeps real time instead of
 * decoding a whole song at once. Mixing them into the SDK's audout output is a
 * later step.
 */

#if defined(__SWITCH__)

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

#include <rex/filesystem.h>
#include <rex/logging.h>

namespace {

thread_local std::string g_error;
std::mutex g_init_mutex;
SDL_InitFlags g_initialized = 0;

const auto g_start = std::chrono::steady_clock::now();

int BytesPerFrame(const SDL_AudioSpec& spec) {
  int sample = 2;
  if (spec.format == SDL_AUDIO_F32LE || spec.format == SDL_AUDIO_S32LE)
    sample = 4;
  return sample * std::max(spec.channels, 1);
}

}  // namespace

struct SDL_AudioStream {
  std::mutex mutex;
  SDL_AudioSpec spec{};
  float gain = 1.0f;
  bool paused = true;
  double queued = 0.0;  // bytes
  std::chrono::steady_clock::time_point last = std::chrono::steady_clock::now();

  // Drains what the device would have played since the last call.
  void Drain() {
    auto now = std::chrono::steady_clock::now();
    if (!paused && spec.freq > 0) {
      double seconds = std::chrono::duration<double>(now - last).count();
      queued = std::max(0.0, queued - seconds * spec.freq * BytesPerFrame(spec));
    }
    last = now;
  }
};

struct SDL_IOStream {
  FILE* file;
};

extern "C" {

bool SDL_SetError(const char* fmt, ...) {
  char buffer[512];
  va_list args;
  va_start(args, fmt);
  vsnprintf(buffer, sizeof(buffer), fmt, args);
  va_end(args);
  g_error = buffer;
  return false;
}

const char* SDL_GetError(void) { return g_error.c_str(); }

bool SDL_Init(SDL_InitFlags flags) { return SDL_InitSubSystem(flags); }

bool SDL_InitSubSystem(SDL_InitFlags flags) {
  if (flags & SDL_INIT_VIDEO)
    return SDL_SetError("SDL video is not available on the Switch");
  std::lock_guard<std::mutex> lock(g_init_mutex);
  g_initialized |= flags;
  return true;
}

void SDL_QuitSubSystem(SDL_InitFlags flags) {
  std::lock_guard<std::mutex> lock(g_init_mutex);
  g_initialized &= ~flags;
}

SDL_InitFlags SDL_WasInit(SDL_InitFlags flags) {
  std::lock_guard<std::mutex> lock(g_init_mutex);
  return flags ? (g_initialized & flags) : g_initialized;
}

Uint64 SDL_GetTicks(void) {
  return Uint64(std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - g_start)
                    .count());
}

void SDL_Delay(Uint32 ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
void SDL_free(void* mem) { std::free(mem); }
void SDL_PumpEvents(void) {}
bool SDL_SetHint(const char*, const char*) { return true; }
bool SDL_OpenURL(const char*) { return SDL_Unsupported(); }

/* ---- audio ---- */

SDL_AudioStream* SDL_OpenAudioDeviceStream(SDL_AudioDeviceID, const SDL_AudioSpec* spec,
                                           SDL_AudioStreamCallback callback, void*) {
  if (callback)
    return SDL_SetError("callback audio streams are not implemented"), nullptr;
  auto* stream = new SDL_AudioStream();
  if (spec)
    stream->spec = *spec;
  return stream;
}

void SDL_DestroyAudioStream(SDL_AudioStream* stream) { delete stream; }

bool SDL_PutAudioStreamData(SDL_AudioStream* stream, const void*, int len) {
  if (!stream || len < 0)
    return SDL_SetError("invalid audio stream");
  std::lock_guard<std::mutex> lock(stream->mutex);
  stream->Drain();
  stream->queued += len;
  return true;
}

bool SDL_FlushAudioStream(SDL_AudioStream* stream) { return stream != nullptr; }

int SDL_GetAudioStreamQueued(SDL_AudioStream* stream) {
  if (!stream)
    return -1;
  std::lock_guard<std::mutex> lock(stream->mutex);
  stream->Drain();
  return int(stream->queued);
}

bool SDL_SetAudioStreamGain(SDL_AudioStream* stream, float gain) {
  if (!stream)
    return false;
  std::lock_guard<std::mutex> lock(stream->mutex);
  stream->gain = gain;
  return true;
}

bool SDL_GetAudioStreamFormat(SDL_AudioStream* stream, SDL_AudioSpec* src_spec,
                              SDL_AudioSpec* dst_spec) {
  if (!stream)
    return false;
  std::lock_guard<std::mutex> lock(stream->mutex);
  if (src_spec)
    *src_spec = stream->spec;
  if (dst_spec)
    *dst_spec = stream->spec;
  return true;
}

bool SDL_SetAudioStreamFormat(SDL_AudioStream* stream, const SDL_AudioSpec* src_spec,
                              const SDL_AudioSpec*) {
  if (!stream)
    return false;
  std::lock_guard<std::mutex> lock(stream->mutex);
  stream->Drain();
  if (src_spec)
    stream->spec = *src_spec;
  return true;
}

bool SDL_PauseAudioStreamDevice(SDL_AudioStream* stream) {
  if (!stream)
    return false;
  std::lock_guard<std::mutex> lock(stream->mutex);
  stream->Drain();
  stream->paused = true;
  return true;
}

bool SDL_ResumeAudioStreamDevice(SDL_AudioStream* stream) {
  if (!stream)
    return false;
  std::lock_guard<std::mutex> lock(stream->mutex);
  stream->Drain();
  stream->paused = false;
  return true;
}

/* ---- files ---- */

SDL_IOStream* SDL_IOFromFile(const char* file, const char* mode) {
  FILE* f = std::fopen(file, mode);
  if (!f)
    return SDL_SetError("could not open %s", file), nullptr;
  return new SDL_IOStream{f};
}

bool SDL_CloseIO(SDL_IOStream* context) {
  if (!context)
    return false;
  bool ok = std::fclose(context->file) == 0;
  delete context;
  return ok;
}

Sint64 SDL_GetIOSize(SDL_IOStream* context) {
  if (!context)
    return -1;
  long position = std::ftell(context->file);
  std::fseek(context->file, 0, SEEK_END);
  long size = std::ftell(context->file);
  std::fseek(context->file, position, SEEK_SET);
  return size;
}

Sint64 SDL_SeekIO(SDL_IOStream* context, Sint64 offset, SDL_IOWhence whence) {
  if (!context)
    return -1;
  int origin = whence == SDL_IO_SEEK_CUR ? SEEK_CUR : whence == SDL_IO_SEEK_END ? SEEK_END
                                                                                 : SEEK_SET;
  if (fseeko(context->file, off_t(offset), origin) != 0)
    return -1;
  return Sint64(ftello(context->file));
}

size_t SDL_ReadIO(SDL_IOStream* context, void* ptr, size_t size) {
  return context ? std::fread(ptr, 1, size, context->file) : 0;
}

// The folder next to the NRO (where the SDK keeps everything else), with a
// trailing slash as SDL returns it. The org and app names are not used.
char* SDL_GetPrefPath(const char*, const char*) {
  std::string path = rex::filesystem::GetExecutableFolder().string();
  if (path.empty())
    path = "sdmc:/switch";
  if (path.back() != '/')
    path += '/';
  return strdup(path.c_str());
}

/* ---- dialogs ---- */

void SDL_ShowOpenFileDialog(SDL_DialogFileCallback callback, void* userdata, SDL_Window*,
                            const SDL_DialogFileFilter*, int, const char*, bool) {
  // An empty list is "cancelled"; nullptr would be an error.
  static const char* const kNone[] = {nullptr};
  if (callback)
    callback(userdata, kNone, -1);
}

void SDL_ShowSaveFileDialog(SDL_DialogFileCallback callback, void* userdata, SDL_Window* window,
                            const SDL_DialogFileFilter* filters, int nfilters,
                            const char* default_location) {
  SDL_ShowOpenFileDialog(callback, userdata, window, filters, nfilters, default_location, false);
}

void SDL_ShowOpenFolderDialog(SDL_DialogFileCallback callback, void* userdata, SDL_Window* window,
                              const char* default_location, bool) {
  SDL_ShowOpenFileDialog(callback, userdata, window, nullptr, 0, default_location, false);
}

bool SDL_ShowMessageBox(const SDL_MessageBoxData* data, int* buttonid) {
  if (!data)
    return false;
  REXLOG_WARN("[message box] {}: {}", data->title ? data->title : "",
              data->message ? data->message : "");
  int chosen = -1;
  for (int i = 0; i < data->numbuttons; ++i) {
    if (data->buttons[i].flags & SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT) {
      chosen = data->buttons[i].buttonID;
      break;
    }
  }
  if (chosen < 0 && data->numbuttons > 0)
    chosen = data->buttons[0].buttonID;
  if (buttonid)
    *buttonid = chosen;
  return true;
}

bool SDL_ShowSimpleMessageBox(SDL_MessageBoxFlags, const char* title, const char* message,
                              SDL_Window*) {
  REXLOG_WARN("[message box] {}: {}", title ? title : "", message ? message : "");
  return true;
}

/* ---- video: nothing exists ---- */

SDL_Window* SDL_CreateWindow(const char*, int, int, SDL_WindowFlags) {
  return SDL_SetError("no SDL windows on the Switch"), nullptr;
}
void SDL_DestroyWindow(SDL_Window*) {}
SDL_Window** SDL_GetWindows(int* count) {
  if (count)
    *count = 0;
  return static_cast<SDL_Window**>(std::calloc(1, sizeof(SDL_Window*)));
}
SDL_PropertiesID SDL_GetWindowProperties(SDL_Window*) { return 0; }
void* SDL_GetPointerProperty(SDL_PropertiesID, const char*, void* default_value) {
  return default_value;
}
SDL_DisplayID SDL_GetPrimaryDisplay(void) { return 1; }
float SDL_GetDisplayContentScale(SDL_DisplayID) { return 1.0f; }
SDL_DisplayOrientation SDL_GetCurrentDisplayOrientation(SDL_DisplayID) {
  return SDL_ORIENTATION_LANDSCAPE;
}
SDL_DisplayOrientation SDL_GetNaturalDisplayOrientation(SDL_DisplayID) {
  return SDL_ORIENTATION_LANDSCAPE;
}
SDL_Renderer* SDL_CreateRenderer(SDL_Window*, const char*) {
  return SDL_SetError("no SDL renderer on the Switch"), nullptr;
}
void SDL_DestroyRenderer(SDL_Renderer*) {}
const char* SDL_GetRendererName(SDL_Renderer*) { return "none"; }
bool SDL_GetRenderOutputSize(SDL_Renderer*, int* w, int* h) {
  if (w)
    *w = 0;
  if (h)
    *h = 0;
  return false;
}
bool SDL_SetRenderScale(SDL_Renderer*, float, float) { return false; }
bool SDL_SetRenderDrawColor(SDL_Renderer*, Uint8, Uint8, Uint8, Uint8) { return false; }
bool SDL_RenderClear(SDL_Renderer*) { return false; }
bool SDL_RenderFillRect(SDL_Renderer*, const SDL_FRect*) { return false; }
bool SDL_RenderRect(SDL_Renderer*, const SDL_FRect*) { return false; }
bool SDL_RenderTexture(SDL_Renderer*, SDL_Texture*, const SDL_FRect*, const SDL_FRect*) {
  return false;
}
bool SDL_RenderDebugText(SDL_Renderer*, float, float, const char*) { return false; }
bool SDL_RenderPresent(SDL_Renderer*) { return false; }
SDL_Surface* SDL_CreateSurfaceFrom(int, int, SDL_PixelFormat, void*, int) { return nullptr; }
void SDL_DestroySurface(SDL_Surface*) {}
SDL_Texture* SDL_CreateTextureFromSurface(SDL_Renderer*, SDL_Surface*) { return nullptr; }
bool SDL_SetTextureScaleMode(SDL_Texture*, SDL_ScaleMode) { return false; }
void SDL_DestroyTexture(SDL_Texture*) {}

void SDL_SetEventEnabled(Uint32, bool) {}

/* ---- gamepads, sensors, locales: none ---- */

SDL_JoystickID* SDL_GetGamepads(int* count) {
  if (count)
    *count = 0;
  return static_cast<SDL_JoystickID*>(std::calloc(1, sizeof(SDL_JoystickID)));
}
SDL_Gamepad* SDL_OpenGamepad(SDL_JoystickID) { return nullptr; }
void SDL_CloseGamepad(SDL_Gamepad*) {}
bool SDL_GamepadConnected(SDL_Gamepad*) { return false; }
void SDL_UpdateGamepads(void) {}
bool SDL_GetGamepadButton(SDL_Gamepad*, SDL_GamepadButton) { return false; }
Sint16 SDL_GetGamepadAxis(SDL_Gamepad*, SDL_GamepadAxis) { return 0; }

SDL_SensorID* SDL_GetSensors(int* count) {
  if (count)
    *count = 0;
  return static_cast<SDL_SensorID*>(std::calloc(1, sizeof(SDL_SensorID)));
}
SDL_SensorType SDL_GetSensorTypeForID(SDL_SensorID) { return SDL_SENSOR_INVALID; }
SDL_Sensor* SDL_OpenSensor(SDL_SensorID) { return nullptr; }
void SDL_CloseSensor(SDL_Sensor*) {}
const char* SDL_GetSensorName(SDL_Sensor*) { return nullptr; }
bool SDL_GetSensorData(SDL_Sensor*, float*, int) { return false; }

SDL_Locale** SDL_GetPreferredLocales(int* count) {
  if (count)
    *count = 0;
  return static_cast<SDL_Locale**>(std::calloc(1, sizeof(SDL_Locale*)));
}

}  // extern "C"

#endif  // __SWITCH__
