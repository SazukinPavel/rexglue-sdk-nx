/**
 * @file        system/auto_updater_switch.cpp
 * @brief       No self-update on the Switch (SupportsSelfUpdate() is false).
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include <rex/system/auto_updater.h>

namespace rex::system {

bool AutoUpdater::ApplyAndRestart(const std::filesystem::path&, const std::filesystem::path&) {
  return false;
}

}  // namespace rex::system
