#pragma once

#include <cstdint>
#include <cstdlib>

#include "runtime/function/render/render_system.h"
#include "runtime/function/render/scene_thumbnail/scene_still.h"
#include "runtime/function/render/vulkan_backend/vulkan_offscreen_target.h"
#include "runtime/function/render/vulkan_backend/vulkan_render_backend.h"

namespace Blunder {
namespace render_system_detail {

inline constexpr uint32_t k_default_viewport_w = 1024;
inline constexpr uint32_t k_default_viewport_h = 720;

inline void defaultOffscreenExtent(const RenderSystemInitInfo& info,
                                   uint32_t& width, uint32_t& height) {
  if (info.window_system == nullptr) {
    const SceneStillExtent cap = captureStillExtent();
    width = cap.width;
    height = cap.height;
    return;
  }
  width = k_default_viewport_w;
  height = k_default_viewport_h;
}

inline bool parallelRecordingDisabled() {
  const char* env = std::getenv("BLUNDER_DISABLE_PARALLEL_RECORDING");
  return env != nullptr && (env[0] == '1' || env[0] == 't' || env[0] == 'T');
}

inline vulkan_backend::VulkanRenderBackend* vkBackend(RenderSystem* self) {
  return static_cast<vulkan_backend::VulkanRenderBackend*>(
      self->getRenderBackend());
}

inline VulkanContext* vkCtx(RenderSystem* self) {
  return vkBackend(self)->nativeVulkanContext();
}

inline VulkanAllocator* vkAlloc(RenderSystem* self) {
  return vkBackend(self)->nativeAllocator();
}

inline VulkanSync* vkSync(RenderSystem* self) {
  return vkBackend(self)->nativeSync();
}

inline OffscreenRenderTarget* vkOffscreenRt(RenderSystem* self) {
  auto* target = static_cast<vulkan_backend::VulkanOffscreenTarget*>(
      self->getOffscreenTarget());
  return target ? target->nativeTarget() : nullptr;
}

}  // namespace render_system_detail
}  // namespace Blunder
