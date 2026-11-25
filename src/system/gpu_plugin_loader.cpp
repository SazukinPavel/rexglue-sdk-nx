/**
 * @file        system/gpu_plugin_loader.cpp
 * @brief       Host-side loader for GPU emulation plugin DLLs
 *
 * @copyright   Copyright (c) 2026 Tom Clay <tomc@tctechstuff.com>
 *              All rights reserved.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include <rex/system/gpu_plugin.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include <fmt/format.h>

#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/platform.h>
#include <rex/platform/dynlib.h>

namespace rex::system {

namespace {

// Plugin binaries follow the SDK's per-config postfix convention; this TU is
// part of rexruntime, so REXGLUE_BUILD_CONFIG matches the plugin's config.
std::string_view PluginPostfix() {
  constexpr std::string_view kConfig = REXGLUE_BUILD_CONFIG;
  if (kConfig == "Debug") {
    return "d";
  } else if (kConfig == "RelWithDebInfo") {
    return "rd";
  }
  return "";
}

std::string PluginFileName(std::string_view name) {
#if REX_PLATFORM_WIN32
  return fmt::format("rexgpu-{}{}.dll", name, PluginPostfix());
#elif REX_PLATFORM_MAC
  return fmt::format("librexgpu-{}{}.dylib", name, PluginPostfix());
#else
  return fmt::format("librexgpu-{}{}.so", name, PluginPostfix());
#endif
}

// Must stay in sync with PluginFileName above: EnumerateGpuPlugins matches
// files by prefix and extension, so a platform missing from this pair reports
// no plugins at all and a settings UI's backend list comes up empty.
#if REX_PLATFORM_WIN32
constexpr std::string_view kPluginPrefix = "rexgpu-";
constexpr std::string_view kPluginExtension = ".dll";
#elif REX_PLATFORM_MAC
constexpr std::string_view kPluginPrefix = "librexgpu-";
constexpr std::string_view kPluginExtension = ".dylib";
#else
constexpr std::string_view kPluginPrefix = "librexgpu-";
constexpr std::string_view kPluginExtension = ".so";
#endif

// Plugins stay loaded for process lifetime: guest threads may still be in
// plugin code pages at shutdown.
std::vector<platform::DynamicLibrary>& LoadedPlugins() {
  static std::vector<platform::DynamicLibrary> plugins;
  return plugins;
}

}  // namespace

#if REX_PLATFORM_SWITCH && REXGLUE_SWITCH_DEKO3D

// nfsmw: the deko3d build links no GPU plugin; the title brings its graphics system (config.graphics).
std::unique_ptr<IGraphicsSystem> LoadGpuPlugin(std::string_view name, std::string_view backend) {
  (void)backend;
  REXSYS_ERROR("GPU plugin '{}' is not linked into this executable (deko3d build: no GPU plugins)", name);
  return nullptr;
}

#elif REX_PLATFORM_SWITCH
}  // namespace rex::system

// A NRO cannot load code at run time: rexgpu-xenos is linked into the
// executable, and its plugin_main.cpp entry points are called directly.
extern "C" uint32_t rex_gpu_abi_version(void);
extern "C" rex::system::IGraphicsSystem* rex_gpu_create(uint32_t abi_version,
                                                         const rex::system::GpuCreateInfo* info);

namespace rex::system {

std::unique_ptr<IGraphicsSystem> LoadGpuPlugin(std::string_view name, std::string_view backend) {
  if (name != "xenos") {
    REXSYS_ERROR("GPU plugin '{}' is not linked into this executable (only 'xenos' is)", name);
    return nullptr;
  }
  uint32_t plugin_abi = rex_gpu_abi_version();
  if (plugin_abi != kGpuPluginAbiVersion) {
    REXSYS_ERROR("GPU plugin '{}' has ABI version {}, host expects {}", name, plugin_abi,
                 kGpuPluginAbiVersion);
    return nullptr;
  }
  std::string backend_str(backend);
  GpuCreateInfo info{};
  info.struct_size = sizeof(GpuCreateInfo);
  info.backend = backend_str.c_str();
  IGraphicsSystem* graphics_system = rex_gpu_create(kGpuPluginAbiVersion, &info);
  if (!graphics_system) {
    REXSYS_ERROR("GPU plugin '{}' factory returned no graphics system (backend '{}')", name,
                 backend_str);
    return nullptr;
  }
  REXSYS_DEBUG("GPU plugin '{}' linked statically", name);
  return std::unique_ptr<IGraphicsSystem>(graphics_system);
}

#else

std::unique_ptr<IGraphicsSystem> LoadGpuPlugin(std::string_view name, std::string_view backend) {
  auto path = rex::filesystem::GetExecutableFolder() / PluginFileName(name);
  if (!std::filesystem::exists(path)) {
    REXSYS_ERROR(
        "GPU plugin '{}' not found at {}. Stage it next to the executable "
        "(GPU_PLUGINS {} in rexglue_configure_target).",
        name, path.string(), name);
    return nullptr;
  }

  platform::DynamicLibrary library;
  if (!library.Load(path, platform::SymbolResolution::kImmediate)) {
    REXSYS_ERROR("GPU plugin '{}' failed to load: {}", name, path.string());
    return nullptr;
  }

  auto abi_version_fn = library.GetSymbol<GpuAbiVersionFn>(kGpuAbiVersionSymbol);
  auto create_fn = library.GetSymbol<GpuCreateFn>(kGpuCreateSymbol);
  if (!abi_version_fn || !create_fn) {
    REXSYS_ERROR("GPU plugin '{}' is not a rexglue GPU plugin (missing {} / {} exports): {}", name,
                 kGpuAbiVersionSymbol, kGpuCreateSymbol, path.string());
    return nullptr;
  }

  uint32_t plugin_abi = abi_version_fn();
  if (plugin_abi != kGpuPluginAbiVersion) {
    REXSYS_ERROR("GPU plugin '{}' has ABI version {}, host expects {}: {}", name, plugin_abi,
                 kGpuPluginAbiVersion, path.string());
    return nullptr;
  }

  std::string backend_str(backend);
  GpuCreateInfo info{};
  info.struct_size = sizeof(GpuCreateInfo);
  info.backend = backend_str.c_str();

  IGraphicsSystem* graphics_system = create_fn(kGpuPluginAbiVersion, &info);
  if (!graphics_system) {
    REXSYS_ERROR("GPU plugin '{}' factory returned no graphics system (backend '{}')", name,
                 backend_str);
    return nullptr;
  }

  LoadedPlugins().push_back(std::move(library));
  REXSYS_DEBUG("GPU plugin '{}' loaded ({})", name, path.filename().string());
  return std::unique_ptr<IGraphicsSystem>(graphics_system);
}

std::vector<std::string> EnumerateGpuPlugins() {
  std::vector<std::string> names;

  std::error_code ec;
  auto dir = rex::filesystem::GetExecutableFolder();
  std::string_view postfix = PluginPostfix();

  for (const auto& dir_entry : std::filesystem::directory_iterator(dir, ec)) {
    if (!dir_entry.is_regular_file()) {
      continue;
    }
    std::string filename = dir_entry.path().filename().string();
    std::string_view stem(filename);
    if (!stem.starts_with(kPluginPrefix) || !stem.ends_with(kPluginExtension)) {
      continue;
    }
    stem.remove_prefix(kPluginPrefix.size());
    stem.remove_suffix(kPluginExtension.size());

    // The SDK ships every build variant of a plugin side by side (see
    // build.py's copy_runtime_libs), distinguished only by a bare "d"/"rd"
    // suffix; same ambiguity/heuristic as there: only accept the variant
    // matching this build's postfix.
    if (!postfix.empty()) {
      if (!stem.ends_with(postfix)) {
        continue;
      }
      stem.remove_suffix(postfix.size());
    } else if (stem.ends_with("rd") || stem.ends_with("d")) {
      continue;
    }

    names.emplace_back(stem);
  }

  std::sort(names.begin(), names.end());
  return names;
}

std::vector<std::string> QuerySupportedBackends(std::string_view name) {
  std::vector<std::string> backends;

  auto path = rex::filesystem::GetExecutableFolder() / PluginFileName(name);
  if (!std::filesystem::exists(path)) {
    return backends;
  }

  platform::DynamicLibrary library;
  if (!library.Load(path, platform::SymbolResolution::kImmediate)) {
    return backends;
  }

  auto supported_backends_fn =
      library.GetSymbol<GpuSupportedBackendsFn>(kGpuSupportedBackendsSymbol);
  if (!supported_backends_fn) {
    return backends;
  }

  const char* csv = supported_backends_fn();
  if (!csv) {
    return backends;
  }

  // Parsed into `backends` (an independent copy) before `library` unloads at
  // end of scope, invalidating `csv` (a pointer into the plugin's memory).
  std::string_view view(csv);
  size_t start = 0;
  while (start < view.size()) {
    size_t comma = view.find(',', start);
    if (comma == std::string_view::npos) {
      comma = view.size();
    }
    std::string_view token = view.substr(start, comma - start);
    if (!token.empty()) {
      backends.emplace_back(token);
    }
    start = comma + 1;
  }
  return backends;
}
#endif  // REX_PLATFORM_SWITCH

#if REX_PLATFORM_SWITCH
// One statically linked renderer and no plugin files on the Switch.
std::vector<std::string> EnumerateGpuPlugins() { return {}; }
std::vector<std::string> QuerySupportedBackends(std::string_view) { return {}; }
#endif

}  // namespace rex::system
