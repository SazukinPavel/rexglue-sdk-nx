/**
 * @file        core/sdl3_shim_switch.cpp
 * @brief       The SDL3 subset of switch_compat/SDL3/SDL.h, for Horizon.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * What each part does is in the header. Audio streams are real: each keeps
 * its PCM as stereo float at its own rate, and SwitchAudioSystem's output
 * thread mixes every unpaused stream into the audout buffer it is filling
 * (RexSwitchMixHostStreams), resampled to 48 kHz. The queue drains as it is
 * played, so a player that waits on SDL_GetAudioStreamQueued keeps real time.
 * The WMA music player and the JP movies' PCM go through here.
 */

#if defined(__SWITCH__)

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <deque>
#include <vector>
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
  // Stereo frames at spec.freq, interleaved L R, and how far into the first one
  // the resampler is.
  std::deque<float> pcm;
  double position = 0.0;

  size_t Frames() const { return pcm.size() / 2; }

  // Appends len bytes in spec's format as stereo float (mono doubled, channels
  // past the second dropped).
  void Append(const void* buf, int len) {
    const int channels = std::max(spec.channels, 1);
    const int frame_bytes = BytesPerFrame(spec);
    const int frames = len / frame_bytes;
    const auto* bytes = static_cast<const uint8_t*>(buf);
    for (int f = 0; f < frames; ++f) {
      float sample[2] = {0.0f, 0.0f};
      for (int c = 0; c < std::min(channels, 2); ++c) {
        const uint8_t* at = bytes + f * frame_bytes + c * (frame_bytes / channels);
        if (spec.format == SDL_AUDIO_F32LE) {
          std::memcpy(&sample[c], at, 4);
        } else if (spec.format == SDL_AUDIO_S32LE) {
          int32_t v;
          std::memcpy(&v, at, 4);
          sample[c] = float(v) / 2147483648.0f;
        } else {
          int16_t v;
          std::memcpy(&v, at, 2);
          sample[c] = float(v) / 32768.0f;
        }
      }
      if (channels == 1)
        sample[1] = sample[0];
      pcm.push_back(sample[0]);
      pcm.push_back(sample[1]);
    }
  }

  // Adds up to `frames` frames at 48 kHz into out (interleaved stereo).
  void MixInto(float* out, uint32_t frames) {
    if (paused || spec.freq <= 0)
      return;
    const double step = double(spec.freq) / 48000.0;
    for (uint32_t i = 0; i < frames; ++i) {
      const size_t index = size_t(position);
      if (index + 1 >= Frames())
        break;
      const float t = float(position - double(index));
      for (int c = 0; c < 2; ++c) {
        const float a = pcm[index * 2 + c];
        const float b = pcm[(index + 1) * 2 + c];
        out[i * 2 + c] += (a + (b - a) * t) * gain;
      }
      position += step;
    }
    const size_t consumed = std::min(size_t(position), Frames());
    pcm.erase(pcm.begin(), pcm.begin() + consumed * 2);
    position -= double(consumed);
  }
};

namespace {
std::mutex g_streams_mutex;
std::vector<SDL_AudioStream*> g_streams;
}  // namespace

// Called by SwitchAudioSystem for every audout buffer it fills: the open
// streams' PCM, added to the guest's mix.
extern "C" void RexSwitchMixHostStreams(float* stereo, uint32_t frames) {
  std::lock_guard<std::mutex> list_lock(g_streams_mutex);
  for (SDL_AudioStream* stream : g_streams) {
    std::lock_guard<std::mutex> lock(stream->mutex);
    stream->MixInto(stereo, frames);
  }
}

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
  std::lock_guard<std::mutex> lock(g_streams_mutex);
  g_streams.push_back(stream);
  return stream;
}

void SDL_DestroyAudioStream(SDL_AudioStream* stream) {
  if (!stream)
    return;
  {
    std::lock_guard<std::mutex> lock(g_streams_mutex);
    g_streams.erase(std::remove(g_streams.begin(), g_streams.end(), stream), g_streams.end());
  }
  delete stream;
}

bool SDL_PutAudioStreamData(SDL_AudioStream* stream, const void* buf, int len) {
  if (!stream || len < 0 || (len && !buf))
    return SDL_SetError("invalid audio stream");
  std::lock_guard<std::mutex> lock(stream->mutex);
  stream->Append(buf, len);
  return true;
}

bool SDL_FlushAudioStream(SDL_AudioStream* stream) { return stream != nullptr; }

int SDL_GetAudioStreamQueued(SDL_AudioStream* stream) {
  if (!stream)
    return -1;
  std::lock_guard<std::mutex> lock(stream->mutex);
  return int(stream->Frames() * size_t(BytesPerFrame(stream->spec)));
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
  // Already queued PCM is stereo float and stays valid; only its rate would be
  // misread, and the players change the format only between songs.
  if (src_spec)
    stream->spec = *src_spec;
  return true;
}

bool SDL_PauseAudioStreamDevice(SDL_AudioStream* stream) {
  if (!stream)
    return false;
  std::lock_guard<std::mutex> lock(stream->mutex);
  stream->paused = true;
  return true;
}

bool SDL_ResumeAudioStreamDevice(SDL_AudioStream* stream) {
  if (!stream)
    return false;
  std::lock_guard<std::mutex> lock(stream->mutex);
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
