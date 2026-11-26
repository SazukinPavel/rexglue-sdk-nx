/**
 * @file        core/platform/process_switch.cpp
 * @brief       rex/platform/process.h on Horizon.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 *
 * One process, started by hbloader. A relaunch asks hbloader to start the same
 * NRO again once this one exits (envSetNextLoad), which only works when it was
 * started from the homebrew menu; the caller then quits as usual.
 */

#include <rex/platform/process.h>

#include <switch.h>

extern "C" {
extern char** __system_argv;
extern int __system_argc;
}

namespace rex::platform::process {

namespace {
RelaunchHandler g_relaunch_handler = nullptr;
}  // namespace

void SetRelaunchHandler(RelaunchHandler handler) {
  g_relaunch_handler = handler;
}

bool Relaunch() {
  if (g_relaunch_handler) {
    return g_relaunch_handler();
  }
  if (!envHasNextLoad() || __system_argc < 1 || !__system_argv || !__system_argv[0]) {
    return false;
  }
  return R_SUCCEEDED(envSetNextLoad(__system_argv[0], __system_argv[0]));
}

// hbloader starts the next program only after this one has exited.
void WaitForPreviousInstanceExit() {}

// No file manager to show it in.
bool OpenFolder(const std::filesystem::path&) {
  return false;
}

}  // namespace rex::platform::process
