// A GPU that reads the game's command stream and draws nothing.
//
// ReXGlue's CommandProcessor already walks the Xenos ring buffer, writes the fences and
// memory the guest waits on, and raises the swap interrupts; GraphicsSystem runs the
// vblank interrupts. Drawing, copies and shaders are accepted and dropped. The game runs
// its logic as with a real GPU: enough to measure the CPU side on the Switch 2 before
// porting a renderer.

#include <atomic>
#include <memory>
#include <unordered_map>

#include <xxhash.h>

#include <rex/graphics/command_processor.h>
#include <rex/graphics/graphics_system.h>
#include <rex/graphics/pipeline/shader/shader.h>

namespace aw360 {

using namespace rex::graphics;

namespace {
std::atomic<uint64_t> g_swaps{0};
}  // namespace

// Frames the game finished (its swaps), for the frame rate on screen.
uint64_t SwapCount() { return g_swaps.load(std::memory_order_relaxed); }

class NullCommandProcessor : public CommandProcessor {
 public:
  NullCommandProcessor(GraphicsSystem* gs, rex::system::KernelState* ks) : CommandProcessor(gs, ks) {}

  uint64_t draws() const { return draws_; }

 protected:
  bool SetupContext() override { return CommandProcessor::SetupContext(); }
  void ShutdownContext() override {
    shaders_.clear();
    CommandProcessor::ShutdownContext();
  }

  Shader* LoadShader(xenos::ShaderType shader_type, uint32_t /*guest_address*/,
                     const uint32_t* host_address, uint32_t dword_count) override {
    uint64_t hash = XXH3_64bits(host_address, dword_count * sizeof(uint32_t));
    auto it = shaders_.find(hash);
    if (it != shaders_.end()) return it->second.get();
    auto shader = std::make_unique<Shader>(shader_type, hash, host_address, dword_count);
    Shader* raw = shader.get();
    shaders_.emplace(hash, std::move(shader));
    return raw;
  }

  bool IssueDraw(xenos::PrimitiveType, uint32_t, IndexBufferInfo*, bool) override {
    draws_++;
    return true;
  }

  bool IssueCopy() override { return true; }

  void IssueSwap(uint32_t, uint32_t, uint32_t) override {
    g_swaps.fetch_add(1, std::memory_order_relaxed);
  }

 private:
  std::unordered_map<uint64_t, std::unique_ptr<Shader>> shaders_;
  uint64_t draws_ = 0;
};

class NullGraphicsSystem : public GraphicsSystem {
 public:
  std::string name() const override { return "null (Switch 2 CPU probe)"; }

 protected:
  void CreateProvider(bool /*with_presentation*/) override {}  // no host GPU at all
  std::unique_ptr<CommandProcessor> CreateCommandProcessor() override {
    return std::make_unique<NullCommandProcessor>(this, kernel_state_);
  }
};

std::unique_ptr<rex::system::IGraphicsSystem> CreateNullGraphics() {
  return std::make_unique<NullGraphicsSystem>();
}

}  // namespace aw360
