// XMA contexts without a decoder (stage 1, no FFmpeg). The guest's audio code still sees
// its contexts allocated, enabled and fed; every input buffer it hands in is consumed at
// once and no sample comes out, so the game runs silent. Replaces ReXGlue's
// xma_context.cpp, whose Decode is FFmpeg.

#include <cstring>
#include <mutex>

#include <rex/audio/xma/context.h>

namespace rex::audio {

XmaContext::XmaContext() : work_completion_event_(rex::thread::Event::CreateAutoResetEvent(false)) {}
XmaContext::~XmaContext() = default;

int XmaContext::Setup(uint32_t id, memory::Memory* memory, uint32_t guest_ptr) {
  id_ = id;
  memory_ = memory;
  guest_ptr_ = guest_ptr;
  return 0;
}

bool XmaContext::Work() {
  if (!is_allocated() || !is_enabled()) return false;
  std::lock_guard<std::mutex> lock(lock_);
  set_is_enabled(false);
  uint8_t* ptr = memory()->TranslateVirtual(guest_ptr());
  XMA_CONTEXT_DATA data(ptr);
  if (!data.output_buffer_valid) return true;
  data.input_buffer_0_valid = 0;
  data.input_buffer_1_valid = 0;
  data.input_buffer_read_offset = kBitsPerPacketHeader;
  data.output_buffer_valid = 0;  // nothing decoded: the stream reads as finished
  data.Store(ptr);
  return true;
}

void XmaContext::Enable() {
  std::lock_guard<std::mutex> lock(lock_);
  set_is_enabled(true);
}

bool XmaContext::Block(bool poll) {
  if (!lock_.try_lock()) {
    if (poll) return false;
    lock_.lock();
  }
  lock_.unlock();
  return true;
}

void XmaContext::Clear() {
  std::lock_guard<std::mutex> lock(lock_);
  uint8_t* ptr = memory()->TranslateVirtual(guest_ptr());
  XMA_CONTEXT_DATA data(ptr);
  data.input_buffer_0_valid = 0;
  data.input_buffer_1_valid = 0;
  data.output_buffer_valid = 0;
  data.input_buffer_read_offset = kBitsPerPacketHeader;
  data.output_buffer_read_offset = 0;
  data.output_buffer_write_offset = 0;
  data.Store(ptr);
}

void XmaContext::Disable() {
  std::lock_guard<std::mutex> lock(lock_);
  set_is_enabled(false);
}

void XmaContext::Release() {
  std::lock_guard<std::mutex> lock(lock_);
  set_is_allocated(false);
  std::memset(memory()->TranslateVirtual(guest_ptr()), 0, sizeof(XMA_CONTEXT_DATA));
}

}  // namespace rex::audio
