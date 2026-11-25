#pragma once
/**
 ******************************************************************************
 * Xenia : Xbox 360 Emulator Research Project                                 *
 ******************************************************************************
 * Copyright 2013 Ben Vanik. All rights reserved.                             *
 * Released under the BSD license - see LICENSE in the root for more details. *
 ******************************************************************************
 *
 * @modified    Tom Clay, 2026 - Adapted for ReXGlue runtime
 */

#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

#include <rex/input/device_assignment.h>
#include <rex/input/input.h>
#include <rex/input/input_driver.h>
#include <rex/input/state_merge.h>
#include <rex/system/interfaces/input.h>

namespace rex::ui {
class Window;
}

namespace rex::input {

class InputSystem : public system::IInputSystem {
 public:
  struct DeviceView {
    DeviceInfo device;
    uint32_t guest_user_mask = 0;
  };

  explicit InputSystem(rex::ui::Window* window);
  ~InputSystem() override;

  rex::ui::Window* window() const { return window_; }

  X_STATUS Setup() override;
  void Shutdown() override;

  void AddDriver(std::unique_ptr<InputDriver> driver);
  void AttachWindow(rex::ui::Window* window);
  void SetActiveCallback(std::function<bool()> callback);

  /// Replaces any previous assignment. Call before the guest starts polling.
  void SetDeviceAssignment(std::unique_ptr<DeviceAssignment> assignment);

  // Finds the first driver of concrete type T (e.g. mnk::MnkInputDriver) so
  // game-specific host code can reach driver functionality beyond the
  // generic InputDriver interface (e.g. raw un-decayed mouse deltas for a
  // mid-asm hook wired directly into a guest camera-look routine). Returns
  // nullptr if no driver of that type is registered.
  template <typename T>
  T* GetDriver() const {
    for (auto& driver : drivers_) {
      if (T* typed = dynamic_cast<T*>(driver.get())) {
        return typed;
      }
    }
    return nullptr;
  }

  // Forces every driver's is_active() to report true regardless of the
  // active callback, so raw device state (e.g. gamepad buttons) is still
  // readable while an overlay would normally gate input off (mouse hovering
  // the overlay). Used by the settings overlay's keybind capture.
  void SetForceActive(bool force);

  // When set, the guest-facing XAM input layer (xam_input.cpp) reports a
  // neutral controller (XamInputGetState) and no keystrokes
  // (XamInputGetKeystroke(Ex) returns X_ERROR_EMPTY) regardless of what the
  // physical controller is doing. Does not affect InputSystem::GetState
  // itself, so host-side UI code (e.g. rex::ui::GamepadUiController, see
  // gamepad_ui.h) keeps reading the real controller. Used to fully hand the
  // gamepad to the overlays while in UI mode.
  void SetGuestInputSuppressed(bool suppressed) { guest_input_suppressed_ = suppressed; }
  bool IsGuestInputSuppressed() const { return guest_input_suppressed_; }

  // Buttons the host keeps for itself (the UI mode toggle). Once all of them
  // are held, they are hidden from the guest until every one is released, so
  // the press that toggles a mode never reaches the game.
  void SetGuestReservedButtons(uint16_t mask) { guest_reserved_buttons_ = mask; }
  uint16_t FilterGuestButtons(uint16_t buttons);

  /// Returns the currently connected host input devices and the guest users
  /// each one feeds. Safe for host UI and diagnostics to call while the guest
  /// is polling input.
  std::vector<DeviceView> SnapshotDevices();

  /// Routes a connected host device to one guest controller slot. Pass
  /// kGuestUserUnassigned to keep the device connected but ignore its input.
  bool AssignDeviceToUser(DeviceId id, uint32_t user_index);

  X_RESULT GetCapabilities(uint32_t user_index, uint32_t flags, X_INPUT_CAPABILITIES* out_caps);
  X_RESULT GetState(uint32_t user_index, X_INPUT_STATE* out_state);
  X_RESULT SetState(uint32_t user_index, X_INPUT_VIBRATION* vibration);
  X_RESULT GetKeystroke(uint32_t user_index, uint32_t flags, X_INPUT_KEYSTROKE* out_keystroke);

 private:
  /// Re-enumerates every driver and notifies the assignment when the set
  /// changed.
  void RefreshDevices();
  InputDriver* DriverForDevice(DeviceId id);
  const DeviceInfo* DeviceInfoFor(DeviceId id) const;

  rex::ui::Window* window_ = nullptr;

  std::vector<std::unique_ptr<InputDriver>> drivers_;
  std::function<bool()> active_callback_;
  bool force_active_ = false;

  std::unique_ptr<DeviceAssignment> assignment_;
  ActiveDeviceTracker active_devices_;

  // Ordered by ordinal. Ordinals are never recycled, so unplugging pad one
  // does not renumber pad two.
  std::vector<DeviceInfo> devices_;
  std::vector<InputDriver*> device_owners_;

  bool guest_input_suppressed_ = false;
  std::atomic<uint16_t> guest_reserved_buttons_ = 0;
  std::atomic<bool> guest_reserved_latched_ = false;
  std::mutex devices_mutex_;
  // nfsmw: when the controllers were last enumerated, in steady_clock nanoseconds. RefreshDevices used
  // to be called on every GetState, SetState and GetCapabilities from the game (several per frame),
  // allocating memory and querying every driver each time. See RefreshDevices.
  std::atomic<int64_t> ultimo_refresco_ns_{0};
};

/// Create a default InputSystem with SDL + NOP drivers.
/// In tool mode, only the NOP driver is added.
std::unique_ptr<InputSystem> CreateDefaultInputSystem(bool tool_mode);

}  // namespace rex::input
