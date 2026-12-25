#include "runtime/function/render/vulkan_backend/vulkan_transient_pool.h"

#include <algorithm>
#include <utility>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/vulkan/vulkan_allocator.h"
#include "runtime/function/render/vulkan/vulkan_context.h"

namespace Blunder::vulkan_backend {
namespace {

constexpr uint32_t fgUsageBit(FrameGraphUsage usage) {
  return 1u << static_cast<uint32_t>(usage);
}

class VmaVulkanTransientBackend final : public IVulkanTransientBackend {
 public:
  VmaVulkanTransientBackend(VulkanContext* context, VulkanAllocator* allocator)
      : m_context(context), m_allocator(allocator) {}

  bool createImage(const FrameGraphResourceDesc& desc, uint32_t fg_usage_mask,
                   VulkanTransientImageAllocation& out) override {
    out = {};
    if (m_context == nullptr || m_allocator == nullptr) {
      return false;
    }
    VkImageCreateInfo image_info{};
    VkImageViewType view_type = VK_IMAGE_VIEW_TYPE_2D;
    if (!buildVkImageCreateInfo(desc, fg_usage_mask, image_info, view_type)) {
      return false;
    }

    VmaAllocationCreateInfo alloc_info{};
    alloc_info.usage = VMA_MEMORY_USAGE_GPU_ONLY;
    const VkResult img_res = vmaCreateImage(
        m_allocator->getAllocator(), &image_info, &alloc_info, &out.image,
        &out.allocation, nullptr);
    if (img_res != VK_SUCCESS || out.image == VK_NULL_HANDLE) {
      out = {};
      return false;
    }

    VkImageViewCreateInfo view_info{};
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = out.image;
    view_info.viewType = view_type;
    view_info.format = image_info.format;
    view_info.subresourceRange.aspectMask = toVkImageViewAspect(desc.format);
    view_info.subresourceRange.baseMipLevel = 0;
    view_info.subresourceRange.levelCount = image_info.mipLevels;
    view_info.subresourceRange.baseArrayLayer = 0;
    view_info.subresourceRange.layerCount = image_info.arrayLayers;

    const VkResult view_res = vkCreateImageView(
        m_context->getDevice(), &view_info, nullptr, &out.view);
    if (view_res != VK_SUCCESS || out.view == VK_NULL_HANDLE) {
      vmaDestroyImage(m_allocator->getAllocator(), out.image, out.allocation);
      out = {};
      return false;
    }

    out.format = image_info.format;
    out.barrier_aspect = toVkImageBarrierAspect(desc.format);
    out.mip_levels = image_info.mipLevels;
    out.array_layers = image_info.arrayLayers;
    return true;
  }

  void destroyImage(const VulkanTransientImageAllocation& alloc) override {
    if (m_context != nullptr && alloc.view != VK_NULL_HANDLE) {
      vkDestroyImageView(m_context->getDevice(), alloc.view, nullptr);
    }
    if (m_allocator != nullptr && alloc.image != VK_NULL_HANDLE) {
      vmaDestroyImage(m_allocator->getAllocator(), alloc.image,
                      alloc.allocation);
    }
  }

  bool createBuffer(const FrameGraphResourceDesc& desc, uint32_t fg_usage_mask,
                    VulkanTransientBufferAllocation& out) override {
    out = {};
    if (m_allocator == nullptr) {
      return false;
    }
    VkBufferCreateInfo buffer_info{};
    if (!buildVkBufferCreateInfo(desc, fg_usage_mask, buffer_info)) {
      return false;
    }
    VmaAllocationCreateInfo alloc_info{};
    alloc_info.usage = VMA_MEMORY_USAGE_GPU_ONLY;
    const VkResult res = vmaCreateBuffer(
        m_allocator->getAllocator(), &buffer_info, &alloc_info, &out.buffer,
        &out.allocation, nullptr);
    if (res != VK_SUCCESS || out.buffer == VK_NULL_HANDLE) {
      out = {};
      return false;
    }
    out.size = desc.size;
    return true;
  }

  void destroyBuffer(const VulkanTransientBufferAllocation& alloc) override {
    if (m_allocator != nullptr && alloc.buffer != VK_NULL_HANDLE) {
      vmaDestroyBuffer(m_allocator->getAllocator(), alloc.buffer,
                       alloc.allocation);
    }
  }

 private:
  VulkanContext* m_context{nullptr};
  VulkanAllocator* m_allocator{nullptr};
};

}  // namespace

VkFormat toVkFormat(FrameGraphFormat format) {
  switch (format) {
    case FrameGraphFormat::Undefined:
      return VK_FORMAT_UNDEFINED;
    case FrameGraphFormat::R8G8B8A8_UNORM:
      return VK_FORMAT_R8G8B8A8_UNORM;
    case FrameGraphFormat::D32_SFLOAT:
      return VK_FORMAT_D32_SFLOAT;
    case FrameGraphFormat::R8_UNORM:
      return VK_FORMAT_R8_UNORM;
    case FrameGraphFormat::R8_UINT:
      return VK_FORMAT_R8_UINT;
    case FrameGraphFormat::R16_SFLOAT:
      return VK_FORMAT_R16_SFLOAT;
    case FrameGraphFormat::R32_SFLOAT:
      return VK_FORMAT_R32_SFLOAT;
    case FrameGraphFormat::R32_UINT:
      return VK_FORMAT_R32_UINT;
    case FrameGraphFormat::R8G8B8A8_SRGB:
      return VK_FORMAT_R8G8B8A8_SRGB;
    case FrameGraphFormat::R16G16B16A16_SFLOAT:
      return VK_FORMAT_R16G16B16A16_SFLOAT;
    case FrameGraphFormat::D24_UNORM_S8_UINT:
      return VK_FORMAT_D24_UNORM_S8_UINT;
    case FrameGraphFormat::R16_UINT:
      return VK_FORMAT_R16_UINT;
  }
  return VK_FORMAT_UNDEFINED;
}

VkImageAspectFlags toVkImageBarrierAspect(FrameGraphFormat format) {
  if (format == FrameGraphFormat::D24_UNORM_S8_UINT) {
    return VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
  }
  if (format == FrameGraphFormat::D32_SFLOAT) {
    return VK_IMAGE_ASPECT_DEPTH_BIT;
  }
  return VK_IMAGE_ASPECT_COLOR_BIT;
}

VkImageAspectFlags toVkImageViewAspect(FrameGraphFormat format) {
  return isDepthFormat(format) ? VK_IMAGE_ASPECT_DEPTH_BIT
                               : VK_IMAGE_ASPECT_COLOR_BIT;
}

VkSampleCountFlagBits toVkSampleCount(uint32_t sample_count) {
  switch (sample_count) {
    case 0:
    case 1:
      return VK_SAMPLE_COUNT_1_BIT;
    case 2:
      return VK_SAMPLE_COUNT_2_BIT;
    case 4:
      return VK_SAMPLE_COUNT_4_BIT;
    case 8:
      return VK_SAMPLE_COUNT_8_BIT;
    case 16:
      return VK_SAMPLE_COUNT_16_BIT;
    case 32:
      return VK_SAMPLE_COUNT_32_BIT;
    case 64:
      return VK_SAMPLE_COUNT_64_BIT;
    default:
      return static_cast<VkSampleCountFlagBits>(0);
  }
}

VkImageUsageFlags toVkImageUsage(uint32_t fg_usage_mask,
                                 FrameGraphFormat format,
                                 uint32_t extra_usage_flags) {
  VkImageUsageFlags flags = static_cast<VkImageUsageFlags>(extra_usage_flags);
  const bool depth = isDepthFormat(format);
  if (fg_usage_mask == 0u) {
    flags |= depth ? (VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                      VK_IMAGE_USAGE_SAMPLED_BIT)
                   : (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                      VK_IMAGE_USAGE_SAMPLED_BIT);
    return flags;
  }
  if ((fg_usage_mask & fgUsageBit(FrameGraphUsage::Sampled)) != 0u) {
    flags |= VK_IMAGE_USAGE_SAMPLED_BIT;
  }
  if ((fg_usage_mask & fgUsageBit(FrameGraphUsage::ColorAttachment)) != 0u &&
      !depth) {
    flags |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
  }
  if ((fg_usage_mask & fgUsageBit(FrameGraphUsage::DepthAttachment)) != 0u &&
      depth) {
    flags |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
  }
  if ((fg_usage_mask & fgUsageBit(FrameGraphUsage::Storage)) != 0u) {
    flags |= VK_IMAGE_USAGE_STORAGE_BIT;
  }
  if ((fg_usage_mask & fgUsageBit(FrameGraphUsage::TransferSrc)) != 0u) {
    flags |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  }
  if ((fg_usage_mask & fgUsageBit(FrameGraphUsage::TransferDst)) != 0u) {
    flags |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  }
  if ((fg_usage_mask & fgUsageBit(FrameGraphUsage::ShadingRate)) != 0u) {
    flags |= VK_IMAGE_USAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR;
  }
  return flags;
}

VkBufferUsageFlags toVkBufferUsage(uint32_t fg_usage_mask,
                                   uint32_t extra_usage_flags) {
  VkBufferUsageFlags flags = static_cast<VkBufferUsageFlags>(extra_usage_flags);
  if (fg_usage_mask == 0u) {
    flags |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
             VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
             VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    return flags;
  }
  if ((fg_usage_mask & fgUsageBit(FrameGraphUsage::Storage)) != 0u) {
    flags |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
  }
  if ((fg_usage_mask & fgUsageBit(FrameGraphUsage::IndirectArgs)) != 0u) {
    flags |= VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
  }
  if ((fg_usage_mask & fgUsageBit(FrameGraphUsage::TransferSrc)) != 0u) {
    flags |= VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
  }
  if ((fg_usage_mask & fgUsageBit(FrameGraphUsage::TransferDst)) != 0u) {
    flags |= VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  }
  return flags;
}

bool buildVkImageCreateInfo(const FrameGraphResourceDesc& desc,
                            uint32_t fg_usage_mask,
                            VkImageCreateInfo& out_image_info,
                            VkImageViewType& out_view_type) {
  out_image_info = {};
  out_view_type = VK_IMAGE_VIEW_TYPE_2D;

  const VkFormat format = toVkFormat(desc.format);
  if (format == VK_FORMAT_UNDEFINED || desc.width == 0u || desc.height == 0u) {
    return false;
  }
  const VkSampleCountFlagBits samples = toVkSampleCount(desc.sample_count);
  if (samples == static_cast<VkSampleCountFlagBits>(0)) {
    return false;
  }
  const uint32_t depth = desc.depth > 0u ? desc.depth : 1u;
  const uint32_t array_layers = desc.array_layers > 0u ? desc.array_layers : 1u;
  const uint32_t mip_levels = desc.mip_count > 0u ? desc.mip_count : 1u;
  if (depth > 1u && array_layers > 1u) {
    return false;
  }

  out_image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
  if (depth > 1u) {
    out_image_info.imageType = VK_IMAGE_TYPE_3D;
    out_view_type = VK_IMAGE_VIEW_TYPE_3D;
  } else {
    out_image_info.imageType = VK_IMAGE_TYPE_2D;
    out_view_type = array_layers > 1u ? VK_IMAGE_VIEW_TYPE_2D_ARRAY
                                      : VK_IMAGE_VIEW_TYPE_2D;
  }
  out_image_info.format = format;
  out_image_info.extent = {desc.width, desc.height, depth};
  out_image_info.mipLevels = mip_levels;
  out_image_info.arrayLayers = array_layers;
  out_image_info.samples = samples;
  out_image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
  out_image_info.usage =
      toVkImageUsage(fg_usage_mask, desc.format, desc.usage_flags);
  out_image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  out_image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  return out_image_info.usage != 0u;
}

bool buildVkBufferCreateInfo(const FrameGraphResourceDesc& desc,
                             uint32_t fg_usage_mask,
                             VkBufferCreateInfo& out_buffer_info) {
  out_buffer_info = {};
  if (desc.size == 0u) {
    return false;
  }
  out_buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
  out_buffer_info.size = static_cast<VkDeviceSize>(desc.size);
  out_buffer_info.usage = toVkBufferUsage(fg_usage_mask, desc.usage_flags);
  out_buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  return out_buffer_info.usage != 0u;
}

VulkanTransientTexture::VulkanTransientTexture(
    VulkanTransientPool* owner, const VulkanTransientImageAllocation& alloc)
    : m_owner(owner), m_alloc(alloc) {}

VulkanTransientTexture::~VulkanTransientTexture() {
  if (m_owner != nullptr && m_alloc.image != VK_NULL_HANDLE) {
    m_owner->enqueueRetireImage(m_alloc);
  }
}

VulkanTransientBuffer::VulkanTransientBuffer(
    VulkanTransientPool* owner, const VulkanTransientBufferAllocation& alloc)
    : m_owner(owner), m_alloc(alloc) {}

VulkanTransientBuffer::~VulkanTransientBuffer() {
  if (m_owner != nullptr && m_alloc.buffer != VK_NULL_HANDLE) {
    m_owner->enqueueRetireBuffer(m_alloc);
  }
}

VulkanTransientPool::~VulkanTransientPool() { shutdown(); }

void VulkanTransientPool::initialize(VulkanContext* context,
                                     VulkanAllocator* allocator,
                                     uint32_t max_frames_in_flight,
                                     uint32_t idle_trim_frames) {
  initializeWithBackend(
      std::make_unique<VmaVulkanTransientBackend>(context, allocator),
      max_frames_in_flight, idle_trim_frames);
}

void VulkanTransientPool::initializeWithBackend(
    std::unique_ptr<IVulkanTransientBackend> backend,
    uint32_t max_frames_in_flight, uint32_t idle_trim_frames) {
  shutdown();
  m_backend = std::move(backend);
  m_idle_trim_frames = idle_trim_frames;
  m_last_submitted_timeline = 0u;
  m_last_completed_timeline = 0u;
  m_next_allocation_id = 1u;
  const uint32_t fif = max_frames_in_flight > 0u ? max_frames_in_flight : 1u;
  m_frame_pools.reserve(fif);
  for (uint32_t i = 0; i < fif; ++i) {
    auto pool = std::make_unique<FrameGraphTransientPool>();
    bindPoolCallbacks(*pool);
    m_frame_pools.push_back(std::move(pool));
  }
}

void VulkanTransientPool::shutdown() {
  m_frame_pools.clear();
  flushRetired(true);
  m_backend.reset();
  m_last_submitted_timeline = 0u;
  m_last_completed_timeline = 0u;
}

void VulkanTransientPool::bindPoolCallbacks(FrameGraphTransientPool& pool) {
  FrameGraphTransientPool::BackendCallbacks callbacks{};
  callbacks.create_texture = [this](const FrameGraphResourceDesc& desc,
                                    uint32_t usage_mask)
      -> std::unique_ptr<rhi::IGpuTexture> {
    if (!m_backend) {
      return nullptr;
    }
    VulkanTransientImageAllocation alloc{};
    if (!m_backend->createImage(desc, usage_mask, alloc)) {
      return nullptr;
    }
    alloc.allocation_id = m_next_allocation_id++;
    return std::make_unique<VulkanTransientTexture>(this, alloc);
  };
  callbacks.create_buffer = [this](const FrameGraphResourceDesc& desc,
                                   uint32_t usage_mask)
      -> std::unique_ptr<rhi::IGpuBuffer> {
    if (!m_backend) {
      return nullptr;
    }
    VulkanTransientBufferAllocation alloc{};
    if (!m_backend->createBuffer(desc, usage_mask, alloc)) {
      return nullptr;
    }
    return std::make_unique<VulkanTransientBuffer>(this, alloc);
  };
  pool.setCallbacks(std::move(callbacks));
}

void VulkanTransientPool::beginFrame(
    uint32_t frame_slot, uint64_t completed_timeline_value,
    uint64_t completed_compute_timeline_value) {
  collectGarbage(completed_timeline_value, completed_compute_timeline_value);
  if (m_frame_pools.empty()) {
    return;
  }
  const uint32_t slot = frame_slot % static_cast<uint32_t>(m_frame_pools.size());
  FrameGraphTransientPool& pool = *m_frame_pools[slot];
  pool.beginFrame();
  if (m_idle_trim_frames > 0u) {
    pool.trim(m_idle_trim_frames);
  }
}

FrameGraphTransientPool& VulkanTransientPool::poolForFrame(
    uint32_t frame_slot) {
  ASSERT(!m_frame_pools.empty());
  const uint32_t slot = frame_slot % static_cast<uint32_t>(m_frame_pools.size());
  return *m_frame_pools[slot];
}

FrameGraphAllocateResult VulkanTransientPool::allocateGraph(
    FrameGraph& graph, uint32_t frame_slot) {
  if (m_frame_pools.empty()) {
    return FrameGraphAllocateResult{false,
                                    FrameGraphAllocateReason::AllocFailed};
  }
  return graph.allocate(poolForFrame(frame_slot));
}

void VulkanTransientPool::notifySubmitted(
    uint64_t submitted_timeline_value,
    uint64_t submitted_compute_timeline_value) {
  if (submitted_timeline_value > m_last_submitted_timeline) {
    m_last_submitted_timeline = submitted_timeline_value;
  }
  if (submitted_compute_timeline_value > m_last_submitted_compute_timeline) {
    m_last_submitted_compute_timeline = submitted_compute_timeline_value;
  }
}

void VulkanTransientPool::onResize(bool wait_idle_done) {
  ++m_pool_generation;
  for (std::unique_ptr<FrameGraphTransientPool>& pool : m_frame_pools) {
    if (pool) {
      pool->clear();
    }
  }
  if (wait_idle_done) {
    flushRetired(true);
  }
}

void VulkanTransientPool::collectGarbage(
    uint64_t completed_timeline_value,
    uint64_t completed_compute_timeline_value) {
  if (completed_timeline_value > m_last_completed_timeline) {
    m_last_completed_timeline = completed_timeline_value;
  }
  if (completed_compute_timeline_value > m_last_completed_compute_timeline) {
    m_last_completed_compute_timeline = completed_compute_timeline_value;
  }
  if (!m_backend) {
    m_retired_images.clear();
    m_retired_buffers.clear();
    return;
  }
  auto img_it = std::remove_if(
      m_retired_images.begin(), m_retired_images.end(),
      [&](const RetiredImage& entry) {
        if (entry.retire_timeline <= m_last_completed_timeline &&
            entry.retire_compute_timeline <=
                m_last_completed_compute_timeline) {
          m_backend->destroyImage(entry.alloc);
          return true;
        }
        return false;
      });
  m_retired_images.erase(img_it, m_retired_images.end());

  auto buf_it = std::remove_if(
      m_retired_buffers.begin(), m_retired_buffers.end(),
      [&](const RetiredBuffer& entry) {
        if (entry.retire_timeline <= m_last_completed_timeline &&
            entry.retire_compute_timeline <=
                m_last_completed_compute_timeline) {
          m_backend->destroyBuffer(entry.alloc);
          return true;
        }
        return false;
      });
  m_retired_buffers.erase(buf_it, m_retired_buffers.end());
}

void VulkanTransientPool::flushRetired(bool immediate) {
  if (!immediate) {
    collectGarbage(m_last_completed_timeline,
                   m_last_completed_compute_timeline);
    return;
  }
  if (m_backend) {
    for (const RetiredImage& entry : m_retired_images) {
      m_backend->destroyImage(entry.alloc);
    }
    for (const RetiredBuffer& entry : m_retired_buffers) {
      m_backend->destroyBuffer(entry.alloc);
    }
  }
  m_retired_images.clear();
  m_retired_buffers.clear();
}

void VulkanTransientPool::enqueueRetireImage(
    const VulkanTransientImageAllocation& alloc) {
  m_retired_images.push_back(RetiredImage{
      alloc, m_last_submitted_timeline, m_last_submitted_compute_timeline});
}

void VulkanTransientPool::enqueueRetireBuffer(
    const VulkanTransientBufferAllocation& alloc) {
  m_retired_buffers.push_back(RetiredBuffer{
      alloc, m_last_submitted_timeline, m_last_submitted_compute_timeline});
}

VulkanTransientPoolStats VulkanTransientPool::stats() const {
  VulkanTransientPoolStats out{};
  out.frames_in_flight = static_cast<uint32_t>(m_frame_pools.size());
  out.pending_retired_images = static_cast<uint32_t>(m_retired_images.size());
  out.pending_retired_buffers = static_cast<uint32_t>(m_retired_buffers.size());
  out.pool_generation = m_pool_generation;
  for (const std::unique_ptr<FrameGraphTransientPool>& pool : m_frame_pools) {
    if (!pool) {
      continue;
    }
    const FrameGraphTransientPoolStats s = pool->stats();
    out.total_active_slots += s.active_slots;
    out.total_cached_textures += s.cached_textures;
    out.total_cached_buffers += s.cached_buffers;
    out.total_cache_hits += s.cache_hits;
    out.total_cache_misses += s.cache_misses;
  }
  return out;
}

}  // namespace Blunder::vulkan_backend
