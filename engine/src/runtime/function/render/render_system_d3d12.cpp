#include "runtime/function/render/render_system.h"

#include "EASTL/vector.h"
#include "runtime/core/base/macro.h"
#include "runtime/function/render/render_system_internal.h"
#include "runtime/function/render/rhi/i_offscreen_render_target.h"
#include "runtime/function/render/rhi/i_render_backend.h"
#include "runtime/function/render/rhi/i_render_device.h"
#include "runtime/function/render/rhi/rhi_desc.h"
#include "runtime/function/ui/viewport/i_viewport_sink.h"
#include "runtime/function/ui/viewport/viewport_cpu_frame.h"

namespace Blunder {

void RenderSystem::initializeD3D12SkeletonPath(
    const RenderSystemInitInfo& info) {
  LOG_WARN(
      "[RenderSystem] D3D12 skeleton backend: scene pipelines are not "
      "implemented in P0");

  rhi::OffscreenTargetDesc offscreen_desc{};
  render_system_detail::defaultOffscreenExtent(info, offscreen_desc.width,
                                               offscreen_desc.height);
  m_offscreen = m_backend->device().createOffscreenTarget(offscreen_desc);
  initializeTextureLoader();
}

void RenderSystem::tickD3D12Skeleton(float delta_time, uint32_t target_width,
                                     uint32_t target_height) {
  (void)delta_time;
  resizeOffscreenIfNeeded(target_width, target_height);
  flushOffscreenResizeToTarget(target_width, target_height);
  applyDeferredOffscreenResize();
  const rhi::Extent2D extent = m_offscreen->extent();
  if (extent.width == 0 || extent.height == 0) {
    return;
  }
  if (m_viewport_sink) {
    eastl::vector<uint8_t> black_pixels(
        static_cast<size_t>(extent.width) * extent.height * 4u, 0u);
    ViewportCpuFrame frame{};
    frame.pixels_rgba = black_pixels.data();
    frame.width = extent.width;
    frame.height = extent.height;
    frame.stride_bytes = extent.width * 4u;
    m_viewport_sink->presentViewportCpuFrame(frame);
  }
}

}  // namespace Blunder
