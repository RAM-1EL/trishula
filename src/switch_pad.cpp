// The Switch controller as the 360's player-one pad (an InputDriver for ReXGlue).
//
// The main thread reads the pad (libnx's pad API is not thread-safe) and publishes a
// snapshot; the game's input thread reads the snapshot. Positions follow the 360 pad:
// the Switch's bottom face button is the 360's A, its right one B, and so on.

#include <atomic>
#include <cstring>

#include <switch.h>

#include <rex/input/device_assignment.h>
#include <rex/input/input_driver.h>
#include <rex/input/input_system.h>
#include <rex/system/xtypes.h>

namespace aw360 {

using namespace rex;  // X_STATUS, X_RESULT, X_ERROR_*

namespace {

constexpr rex::input::DeviceId kPad = static_cast<rex::input::DeviceId>(0x53573200);

struct Snapshot {
  uint16_t buttons;
  uint8_t lt, rt;
  int16_t lx, ly, rx, ry;
};
std::atomic<uint64_t> g_lo{0}, g_hi{0};  // Snapshot, published as two words
std::atomic<uint32_t> g_packet{0};

int16_t clamp16(int32_t v) { return int16_t(v < -32768 ? -32768 : v > 32767 ? 32767 : v); }

}  // namespace

// Called from the main loop with the current pad.
void PublishPad(PadState* pad) {
  const uint64_t held = padGetButtons(pad);
  const HidAnalogStickState l = padGetStickPos(pad, 0);
  const HidAnalogStickState r = padGetStickPos(pad, 1);
  uint16_t b = 0;
  if (held & HidNpadButton_Up) b |= 0x0001;
  if (held & HidNpadButton_Down) b |= 0x0002;
  if (held & HidNpadButton_Left) b |= 0x0004;
  if (held & HidNpadButton_Right) b |= 0x0008;
  if (held & HidNpadButton_Plus) b |= 0x0010;   // Start
  if (held & HidNpadButton_Minus) b |= 0x0020;  // Back
  if (held & HidNpadButton_StickL) b |= 0x0040;
  if (held & HidNpadButton_StickR) b |= 0x0080;
  if (held & HidNpadButton_L) b |= 0x0100;
  if (held & HidNpadButton_R) b |= 0x0200;
  if (held & HidNpadButton_B) b |= 0x1000;  // bottom: 360 A
  if (held & HidNpadButton_A) b |= 0x2000;  // right: 360 B
  if (held & HidNpadButton_Y) b |= 0x4000;  // left: 360 X
  if (held & HidNpadButton_X) b |= 0x8000;  // top: 360 Y
  Snapshot s{b,
             uint8_t((held & HidNpadButton_ZL) ? 255 : 0),
             uint8_t((held & HidNpadButton_ZR) ? 255 : 0),
             clamp16(l.x), clamp16(l.y), clamp16(r.x), clamp16(r.y)};
  uint64_t w[2];
  std::memcpy(w, &s, sizeof s);
  g_lo.store(w[0], std::memory_order_relaxed);
  g_hi.store(w[1], std::memory_order_relaxed);
  g_packet.fetch_add(1, std::memory_order_release);
}

class SwitchPadDriver final : public rex::input::InputDriver {
 public:
  SwitchPadDriver() : InputDriver(nullptr, 0) {}

  X_STATUS Setup() override { return X_STATUS_SUCCESS; }

  void EnumerateDevices(std::vector<rex::input::DeviceInfo>& out) override {
    rex::input::DeviceInfo info;
    info.id = kPad;
    info.name = "Switch controller";
    out.push_back(info);
  }

  X_RESULT GetDeviceState(rex::input::DeviceId id, rex::input::X_INPUT_STATE* out) override {
    if (id != kPad) return X_ERROR_DEVICE_NOT_CONNECTED;
    if (out) {
      uint32_t packet = g_packet.load(std::memory_order_acquire);
      uint64_t w[2] = {g_lo.load(std::memory_order_relaxed), g_hi.load(std::memory_order_relaxed)};
      Snapshot s;
      std::memcpy(&s, w, sizeof s);
      std::memset(out, 0, sizeof(*out));
      out->packet_number = packet;
      out->gamepad.buttons = s.buttons;
      out->gamepad.left_trigger = s.lt;
      out->gamepad.right_trigger = s.rt;
      out->gamepad.thumb_lx = s.lx;
      out->gamepad.thumb_ly = s.ly;
      out->gamepad.thumb_rx = s.rx;
      out->gamepad.thumb_ry = s.ry;
    }
    return X_ERROR_SUCCESS;
  }

  X_RESULT GetDeviceCapabilities(rex::input::DeviceId id, uint32_t,
                                 rex::input::X_INPUT_CAPABILITIES* caps) override {
    if (id != kPad) return X_ERROR_DEVICE_NOT_CONNECTED;
    if (caps) {
      std::memset(caps, 0, sizeof(*caps));
      caps->type = 0x01;
      caps->sub_type = 0x01;
      caps->gamepad.buttons = 0xFFFF;
      caps->gamepad.left_trigger = 0xFF;
      caps->gamepad.right_trigger = 0xFF;
      caps->gamepad.thumb_lx = int16_t(0x7FFF);
      caps->gamepad.thumb_ly = int16_t(0x7FFF);
      caps->gamepad.thumb_rx = int16_t(0x7FFF);
      caps->gamepad.thumb_ry = int16_t(0x7FFF);
    }
    return X_ERROR_SUCCESS;
  }

  X_RESULT SetDeviceVibration(rex::input::DeviceId id, rex::input::X_INPUT_VIBRATION*) override {
    return id == kPad ? X_ERROR_SUCCESS : X_ERROR_DEVICE_NOT_CONNECTED;
  }

  X_RESULT GetDeviceKeystroke(rex::input::DeviceId id, uint32_t,
                              rex::input::X_INPUT_KEYSTROKE*) override {
    return id == kPad ? X_ERROR_EMPTY : X_ERROR_DEVICE_NOT_CONNECTED;
  }
};

std::unique_ptr<rex::system::IInputSystem> CreateSwitchInput(bool /*tool_mode*/) {
  auto input = std::make_unique<rex::input::InputSystem>(nullptr);
  input->AddDriver(std::make_unique<SwitchPadDriver>());
  // As ReXGlue's own factory: without an assignment no device maps to a guest user and
  // every XInput call reports "not connected" (the game sat on its title screen).
  input->SetDeviceAssignment(std::make_unique<rex::input::SlotAssignment>());
  return input;
}

}  // namespace aw360
