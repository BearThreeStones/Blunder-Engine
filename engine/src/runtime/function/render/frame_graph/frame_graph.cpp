#include "runtime/function/render/frame_graph/frame_graph.h"

#if defined(VK_VERSION_1_0) || defined(VULKAN_H_)
#error "frame_graph core must remain device-free and must not include vulkan.h"
#endif

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <queue>
#include <string_view>
#include <utility>

namespace Blunder {
namespace {

const std::string k_empty_name;

constexpr FrameGraphAccessFlags k_frame_graph_write_access_mask =
    FrameGraphAccess::k_shader_write |
    FrameGraphAccess::k_color_attachment_write |
    FrameGraphAccess::k_depth_stencil_attachment_write |
    FrameGraphAccess::k_transfer_write;

bool isUsageCompatibleWithShape(FrameGraphResourceShape shape,
                                FrameGraphUsage usage) {
  switch (usage) {
    case FrameGraphUsage::IndirectArgs:
      return shape == FrameGraphResourceShape::Buffer;
    case FrameGraphUsage::ColorAttachment:
    case FrameGraphUsage::DepthAttachment:
    case FrameGraphUsage::ShadingRate:
      return shape == FrameGraphResourceShape::Texture;
    case FrameGraphUsage::Sampled:
    case FrameGraphUsage::Storage:
    case FrameGraphUsage::TransferSrc:
    case FrameGraphUsage::TransferDst:
      return true;
  }
  return false;
}

FrameGraphResourceDesc normalizeDescForPool(FrameGraphResourceShape shape,
                                            const FrameGraphResourceDesc& desc) {
  FrameGraphResourceDesc norm{};
  if (shape == FrameGraphResourceShape::Buffer) {
    norm.size = desc.size;
    norm.buffer_stride = desc.buffer_stride;
    norm.usage_flags = desc.usage_flags;
    return norm;
  }
  norm.format = desc.format;
  norm.width = desc.width;
  norm.height = desc.height;
  norm.depth = desc.depth;
  norm.sample_count = desc.sample_count;
  norm.mip_count = desc.mip_count;
  norm.array_layers = desc.array_layers;
  norm.usage_flags = desc.usage_flags;
  return norm;
}

bool descEqualForPool(FrameGraphResourceShape shape,
                      const FrameGraphResourceDesc& a,
                      const FrameGraphResourceDesc& b) {
  if (shape == FrameGraphResourceShape::Buffer) {
    return a.size == b.size && a.buffer_stride == b.buffer_stride &&
           a.usage_flags == b.usage_flags;
  }
  return a.format == b.format && a.width == b.width && a.height == b.height &&
         a.depth == b.depth && a.sample_count == b.sample_count &&
         a.mip_count == b.mip_count && a.array_layers == b.array_layers &&
         a.usage_flags == b.usage_flags;
}

std::string escapeDotString(std::string_view input) {
  std::string out;
  out.reserve(input.size());
  for (unsigned char ch : input) {
    switch (ch) {
      case '\\':
        out += "\\\\";
        break;
      case '"':
        out += "\\\"";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (ch < 0x20 || ch == 0x7f) {
          char buf[16];
          std::snprintf(buf, sizeof(buf), "\\x%02x", static_cast<unsigned>(ch));
          out += buf;
        } else {
          out.push_back(static_cast<char>(ch));
        }
        break;
    }
  }
  return out;
}

std::string escapeJsonString(std::string_view input) {
  std::string out;
  out.reserve(input.size() + 2);
  for (unsigned char ch : input) {
    switch (ch) {
      case '"':
        out += "\\\"";
        break;
      case '\\':
        out += "\\\\";
        break;
      case '\b':
        out += "\\b";
        break;
      case '\f':
        out += "\\f";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (ch < 0x20) {
          char buf[16];
          std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(ch));
          out += buf;
        } else {
          out.push_back(static_cast<char>(ch));
        }
        break;
    }
  }
  return out;
}

void appendJsonQuoted(std::string& out, std::string_view value) {
  out.push_back('"');
  out += escapeJsonString(value);
  out.push_back('"');
}

void appendJsonDesc(std::string& out, const FrameGraphResourceDesc& desc) {
  out += "{\"format\":";
  appendJsonQuoted(out, frameGraphFormatName(desc.format));
  out += ",\"width\":";
  out += std::to_string(desc.width);
  out += ",\"height\":";
  out += std::to_string(desc.height);
  out += ",\"depth\":";
  out += std::to_string(desc.depth);
  out += ",\"sample_count\":";
  out += std::to_string(desc.sample_count);
  out += ",\"mip_count\":";
  out += std::to_string(desc.mip_count);
  out += ",\"array_layers\":";
  out += std::to_string(desc.array_layers);
  out += ",\"size\":";
  out += std::to_string(desc.size);
  out += ",\"buffer_stride\":";
  out += std::to_string(desc.buffer_stride);
  out += ",\"usage_flags\":";
  out += std::to_string(desc.usage_flags);
  out.push_back('}');
}

void appendJsonSyncState(std::string& out,
                         const FrameGraphResourceState& state,
                         const FrameGraphSyncState& sync) {
  out += "{\"undefined\":";
  out += state.undefined ? "true" : "false";
  out += ",\"access\":";
  appendJsonQuoted(out, frameGraphAccessKindName(state.access));
  out += ",\"usage\":";
  appendJsonQuoted(out, frameGraphUsageName(state.usage));
  out += ",\"layout\":";
  appendJsonQuoted(out, frameGraphImageLayoutName(sync.layout));
  out += ",\"stage\":";
  appendJsonQuoted(out, frameGraphStageFlagsName(sync.stage));
  out += ",\"access_mask\":";
  appendJsonQuoted(out, frameGraphAccessFlagsName(sync.access));
  out.push_back('}');
}

FrameGraphStageFlags sanitizeStagesForQueue(FrameGraphStageFlags stages,
                                            FrameGraphQueueKind queue) {
  if (queue != FrameGraphQueueKind::AsyncCompute) {
    return stages;
  }
  const FrameGraphStageFlags masked =
      stages & FrameGraphStage::k_compute_queue_stage_mask;
  return masked != FrameGraphStage::k_none ? masked
                                           : FrameGraphStage::k_compute_shader;
}

uint32_t queueMaskBit(FrameGraphQueueKind queue) {
  return 1u << static_cast<uint32_t>(queue);
}

bool isSingleQueueMask(uint32_t mask) {
  return mask != 0u && (mask & (mask - 1u)) == 0u;
}

void appendFlagName(std::string& out, const char* name) {
  if (!out.empty()) {
    out.push_back('|');
  }
  out += name;
}

}  // namespace

const char* frameGraphFormatName(FrameGraphFormat format) {
  switch (format) {
    case FrameGraphFormat::Undefined:
      return "Undefined";
    case FrameGraphFormat::R8G8B8A8_UNORM:
      return "R8G8B8A8_UNORM";
    case FrameGraphFormat::D32_SFLOAT:
      return "D32_SFLOAT";
    case FrameGraphFormat::R8_UNORM:
      return "R8_UNORM";
    case FrameGraphFormat::R8_UINT:
      return "R8_UINT";
    case FrameGraphFormat::R16_SFLOAT:
      return "R16_SFLOAT";
    case FrameGraphFormat::R32_SFLOAT:
      return "R32_SFLOAT";
    case FrameGraphFormat::R32_UINT:
      return "R32_UINT";
    case FrameGraphFormat::R8G8B8A8_SRGB:
      return "R8G8B8A8_SRGB";
    case FrameGraphFormat::R16G16B16A16_SFLOAT:
      return "R16G16B16A16_SFLOAT";
    case FrameGraphFormat::D24_UNORM_S8_UINT:
      return "D24_UNORM_S8_UINT";
    case FrameGraphFormat::R16_UINT:
      return "R16_UINT";
  }
  return "Unknown";
}

bool isDepthFormat(FrameGraphFormat format) {
  return format == FrameGraphFormat::D32_SFLOAT ||
         format == FrameGraphFormat::D24_UNORM_S8_UINT;
}

const char* frameGraphUsageName(FrameGraphUsage usage) {
  switch (usage) {
    case FrameGraphUsage::Sampled:
      return "Sampled";
    case FrameGraphUsage::ColorAttachment:
      return "ColorAttachment";
    case FrameGraphUsage::DepthAttachment:
      return "DepthAttachment";
    case FrameGraphUsage::Storage:
      return "Storage";
    case FrameGraphUsage::TransferSrc:
      return "TransferSrc";
    case FrameGraphUsage::TransferDst:
      return "TransferDst";
    case FrameGraphUsage::IndirectArgs:
      return "IndirectArgs";
    case FrameGraphUsage::ShadingRate:
      return "ShadingRate";
  }
  return "Unknown";
}

const char* frameGraphQueueKindName(FrameGraphQueueKind queue) {
  switch (queue) {
    case FrameGraphQueueKind::Graphics:
      return "Graphics";
    case FrameGraphQueueKind::AsyncCompute:
      return "AsyncCompute";
  }
  return "Unknown";
}

const char* frameGraphQfotKindName(FrameGraphQfotKind kind) {
  switch (kind) {
    case FrameGraphQfotKind::None:
      return "None";
    case FrameGraphQfotKind::Release:
      return "Release";
    case FrameGraphQfotKind::Acquire:
      return "Acquire";
  }
  return "Unknown";
}

const char* frameGraphAccessKindName(FrameGraphAccessKind access) {
  switch (access) {
    case FrameGraphAccessKind::Read:
      return "Read";
    case FrameGraphAccessKind::Write:
      return "Write";
  }
  return "Unknown";
}

const char* frameGraphResourceKindName(FrameGraphResourceKind kind) {
  switch (kind) {
    case FrameGraphResourceKind::Transient:
      return "Transient";
    case FrameGraphResourceKind::External:
      return "External";
  }
  return "Unknown";
}

const char* frameGraphResourceShapeName(FrameGraphResourceShape shape) {
  switch (shape) {
    case FrameGraphResourceShape::Texture:
      return "Texture";
    case FrameGraphResourceShape::Buffer:
      return "Buffer";
  }
  return "Unknown";
}

const char* frameGraphImageLayoutName(FrameGraphImageLayout layout) {
  switch (layout) {
    case FrameGraphImageLayout::Undefined:
      return "Undefined";
    case FrameGraphImageLayout::General:
      return "General";
    case FrameGraphImageLayout::ColorAttachmentOptimal:
      return "ColorAttachmentOptimal";
    case FrameGraphImageLayout::DepthStencilAttachmentOptimal:
      return "DepthStencilAttachmentOptimal";
    case FrameGraphImageLayout::DepthStencilReadOnlyOptimal:
      return "DepthStencilReadOnlyOptimal";
    case FrameGraphImageLayout::ShaderReadOnlyOptimal:
      return "ShaderReadOnlyOptimal";
    case FrameGraphImageLayout::TransferSrcOptimal:
      return "TransferSrcOptimal";
    case FrameGraphImageLayout::TransferDstOptimal:
      return "TransferDstOptimal";
    case FrameGraphImageLayout::FragmentShadingRateAttachmentOptimal:
      return "FragmentShadingRateAttachmentOptimal";
  }
  return "Unknown";
}

std::string frameGraphStageFlagsName(FrameGraphStageFlags flags) {
  if (flags == FrameGraphStage::k_none) {
    return "None";
  }
  std::string out;
  if ((flags & FrameGraphStage::k_top_of_pipe) != 0) {
    appendFlagName(out, "TopOfPipe");
  }
  if ((flags & FrameGraphStage::k_draw_indirect) != 0) {
    appendFlagName(out, "DrawIndirect");
  }
  if ((flags & FrameGraphStage::k_early_fragment_tests) != 0) {
    appendFlagName(out, "EarlyFragmentTests");
  }
  if ((flags & FrameGraphStage::k_fragment_shader) != 0) {
    appendFlagName(out, "FragmentShader");
  }
  if ((flags & FrameGraphStage::k_late_fragment_tests) != 0) {
    appendFlagName(out, "LateFragmentTests");
  }
  if ((flags & FrameGraphStage::k_color_attachment_output) != 0) {
    appendFlagName(out, "ColorAttachmentOutput");
  }
  if ((flags & FrameGraphStage::k_compute_shader) != 0) {
    appendFlagName(out, "ComputeShader");
  }
  if ((flags & FrameGraphStage::k_transfer) != 0) {
    appendFlagName(out, "Transfer");
  }
  if ((flags & FrameGraphStage::k_fragment_shading_rate_attachment) != 0) {
    appendFlagName(out, "FragmentShadingRateAttachment");
  }
  if ((flags & FrameGraphStage::k_bottom_of_pipe) != 0) {
    appendFlagName(out, "BottomOfPipe");
  }
  return out;
}

std::string frameGraphAccessFlagsName(FrameGraphAccessFlags flags) {
  if (flags == FrameGraphAccess::k_none) {
    return "None";
  }
  std::string out;
  if ((flags & FrameGraphAccess::k_indirect_command_read) != 0) {
    appendFlagName(out, "IndirectCommandRead");
  }
  if ((flags & FrameGraphAccess::k_shader_read) != 0) {
    appendFlagName(out, "ShaderRead");
  }
  if ((flags & FrameGraphAccess::k_shader_write) != 0) {
    appendFlagName(out, "ShaderWrite");
  }
  if ((flags & FrameGraphAccess::k_color_attachment_read) != 0) {
    appendFlagName(out, "ColorAttachmentRead");
  }
  if ((flags & FrameGraphAccess::k_color_attachment_write) != 0) {
    appendFlagName(out, "ColorAttachmentWrite");
  }
  if ((flags & FrameGraphAccess::k_depth_stencil_attachment_read) != 0) {
    appendFlagName(out, "DepthStencilAttachmentRead");
  }
  if ((flags & FrameGraphAccess::k_depth_stencil_attachment_write) != 0) {
    appendFlagName(out, "DepthStencilAttachmentWrite");
  }
  if ((flags & FrameGraphAccess::k_transfer_read) != 0) {
    appendFlagName(out, "TransferRead");
  }
  if ((flags & FrameGraphAccess::k_transfer_write) != 0) {
    appendFlagName(out, "TransferWrite");
  }
  if ((flags & FrameGraphAccess::k_fragment_shading_rate_attachment_read) !=
      0) {
    appendFlagName(out, "FragmentShadingRateAttachmentRead");
  }
  return out;
}

FrameGraphSyncState deriveFrameGraphSyncState(
    const FrameGraphResourceState& state, FrameGraphResourceShape shape) {
  FrameGraphSyncState out{};
  if (state.undefined) {
    out.layout = FrameGraphImageLayout::Undefined;
    out.access = FrameGraphAccess::k_none;
    out.stage = FrameGraphStage::k_top_of_pipe;
    return out;
  }

  const bool write = state.access == FrameGraphAccessKind::Write;
  switch (state.usage) {
    case FrameGraphUsage::Sampled:
      out.layout = write ? FrameGraphImageLayout::General
                         : FrameGraphImageLayout::ShaderReadOnlyOptimal;
      out.access =
          write ? FrameGraphAccess::k_shader_write
                : FrameGraphAccess::k_shader_read;
      out.stage = FrameGraphStage::k_fragment_shader |
                  FrameGraphStage::k_compute_shader;
      break;
    case FrameGraphUsage::ColorAttachment:
      out.layout = FrameGraphImageLayout::ColorAttachmentOptimal;
      out.access = write ? FrameGraphAccess::k_color_attachment_write
                         : FrameGraphAccess::k_color_attachment_read;
      out.stage = FrameGraphStage::k_color_attachment_output;
      break;
    case FrameGraphUsage::DepthAttachment:
      out.layout = write ? FrameGraphImageLayout::DepthStencilAttachmentOptimal
                         : FrameGraphImageLayout::DepthStencilReadOnlyOptimal;
      out.access = write ? FrameGraphAccess::k_depth_stencil_attachment_write
                         : FrameGraphAccess::k_depth_stencil_attachment_read;
      out.stage = FrameGraphStage::k_early_fragment_tests |
                  FrameGraphStage::k_late_fragment_tests;
      if (!write) {
        out.stage |= FrameGraphStage::k_fragment_shader;
      }
      break;
    case FrameGraphUsage::Storage:
      out.layout = FrameGraphImageLayout::General;
      out.access = write ? FrameGraphAccess::k_shader_write
                         : FrameGraphAccess::k_shader_read;
      out.stage = FrameGraphStage::k_fragment_shader |
                  FrameGraphStage::k_compute_shader;
      break;
    case FrameGraphUsage::TransferSrc:
      out.layout = FrameGraphImageLayout::TransferSrcOptimal;
      out.access = FrameGraphAccess::k_transfer_read;
      out.stage = FrameGraphStage::k_transfer;
      break;
    case FrameGraphUsage::TransferDst:
      out.layout = FrameGraphImageLayout::TransferDstOptimal;
      out.access = FrameGraphAccess::k_transfer_write;
      out.stage = FrameGraphStage::k_transfer;
      break;
    case FrameGraphUsage::IndirectArgs:
      out.layout = FrameGraphImageLayout::Undefined;
      out.access = FrameGraphAccess::k_indirect_command_read;
      out.stage = FrameGraphStage::k_draw_indirect;
      break;
    case FrameGraphUsage::ShadingRate:
      out.layout = FrameGraphImageLayout::FragmentShadingRateAttachmentOptimal;
      out.access = FrameGraphAccess::k_fragment_shading_rate_attachment_read;
      out.stage = FrameGraphStage::k_fragment_shading_rate_attachment;
      break;
  }

  if (shape == FrameGraphResourceShape::Buffer) {
    out.layout = FrameGraphImageLayout::Undefined;
  }
  return out;
}

FrameGraphBarrierSync deriveFrameGraphBarrierSync(
    const FrameGraphBarrier& barrier, FrameGraphResourceShape shape) {
  return deriveFrameGraphBarrierSync(barrier, shape,
                                     FrameGraphFormat::Undefined);
}

FrameGraphSyncState deriveFrameGraphSyncState(
    const FrameGraphResourceState& state, FrameGraphResourceShape shape,
    FrameGraphFormat format) {
  FrameGraphSyncState out = deriveFrameGraphSyncState(state, shape);
  if (shape == FrameGraphResourceShape::Texture && isDepthFormat(format) &&
      !state.undefined && state.usage == FrameGraphUsage::Sampled &&
      state.access == FrameGraphAccessKind::Read) {
    out.layout = FrameGraphImageLayout::DepthStencilReadOnlyOptimal;
    out.access = FrameGraphAccess::k_shader_read;
    out.stage = FrameGraphStage::k_fragment_shader |
                FrameGraphStage::k_compute_shader;
  }
  return out;
}

FrameGraphBarrierSync deriveFrameGraphBarrierSync(
    const FrameGraphBarrier& barrier, FrameGraphResourceShape shape,
    FrameGraphFormat format) {
  FrameGraphBarrierSync out{};
  out.is_buffer = shape == FrameGraphResourceShape::Buffer;
  if (barrier.from.undefined && barrier.aliasing) {
    FrameGraphResourceState prev = barrier.from;
    prev.undefined = false;
    out.src = deriveFrameGraphSyncState(prev, shape, format);
    out.src.layout = FrameGraphImageLayout::Undefined;
    out.src.stage |= barrier.aliasing_src_stages;
    out.src.access = (out.src.access | barrier.aliasing_src_access) &
                     k_frame_graph_write_access_mask;
  } else {
    out.src = deriveFrameGraphSyncState(barrier.from, shape, format);
  }
  out.dst = deriveFrameGraphSyncState(barrier.to, shape, format);
  if (barrier.qfot == FrameGraphQfotKind::Release) {
    out.src.stage = sanitizeStagesForQueue(out.src.stage, barrier.src_queue);
    out.dst.stage = FrameGraphStage::k_bottom_of_pipe;
    out.dst.access = FrameGraphAccess::k_none;
  } else if (barrier.qfot == FrameGraphQfotKind::Acquire) {
    out.dst.stage = sanitizeStagesForQueue(out.dst.stage, barrier.dst_queue);
    out.src.stage = out.dst.stage;
    out.src.access = FrameGraphAccess::k_none;
  } else {
    out.src.stage = sanitizeStagesForQueue(out.src.stage, barrier.src_queue);
    out.dst.stage = sanitizeStagesForQueue(out.dst.stage, barrier.dst_queue);
  }
  if (out.is_buffer) {
    out.src.layout = FrameGraphImageLayout::Undefined;
    out.dst.layout = FrameGraphImageLayout::Undefined;
  }
  return out;
}

FrameGraphTransientPool::~FrameGraphTransientPool() { detachBoundGraphs(); }

FrameGraphTransientPool::FrameGraphTransientPool(
    IFrameGraphAllocator& allocator)
    : m_allocator(&allocator) {}

FrameGraphTransientPool::FrameGraphTransientPool(BackendCallbacks callbacks)
    : m_callbacks(std::move(callbacks)) {}

void FrameGraphTransientPool::setAllocator(IFrameGraphAllocator& allocator) {
  m_allocator = &allocator;
  m_callbacks = BackendCallbacks{};
}

void FrameGraphTransientPool::setCallbacks(BackendCallbacks callbacks) {
  m_allocator = nullptr;
  m_callbacks = std::move(callbacks);
}

void FrameGraphTransientPool::beginFrame() {
  detachBoundGraphs();
  ++m_frame_index;
  for (TextureEntry& entry : m_textures) {
    entry.in_use = false;
  }
  for (BufferEntry& entry : m_buffers) {
    entry.in_use = false;
  }
}

void FrameGraphTransientPool::trim(uint32_t max_idle_frames) {
  auto should_erase = [&](bool in_use, uint64_t last_used_frame) {
    if (in_use) {
      return false;
    }
    if (max_idle_frames == 0) {
      return true;
    }
    if (m_frame_index < last_used_frame) {
      return false;
    }
    return (m_frame_index - last_used_frame) >=
           static_cast<uint64_t>(max_idle_frames);
  };

  m_textures.erase(
      std::remove_if(m_textures.begin(), m_textures.end(),
                     [&](const TextureEntry& entry) {
                       return should_erase(entry.in_use, entry.last_used_frame);
                     }),
      m_textures.end());
  m_buffers.erase(
      std::remove_if(m_buffers.begin(), m_buffers.end(),
                     [&](const BufferEntry& entry) {
                       return should_erase(entry.in_use, entry.last_used_frame);
                     }),
      m_buffers.end());
}

void FrameGraphTransientPool::clear() {
  detachBoundGraphs();
  m_textures.clear();
  m_buffers.clear();
  m_frame_index = 0;
  m_cache_hits = 0;
  m_cache_misses = 0;
}

rhi::IGpuTexture* FrameGraphTransientPool::acquireTexture(
    const FrameGraphResourceDesc& desc, uint32_t usage_mask) {
  const FrameGraphResourceDesc norm =
      normalizeDescForPool(FrameGraphResourceShape::Texture, desc);
  for (TextureEntry& entry : m_textures) {
    if (!entry.in_use &&
        descEqualForPool(FrameGraphResourceShape::Texture, entry.desc, norm) &&
        (entry.usage_mask & usage_mask) == usage_mask) {
      entry.in_use = true;
      entry.last_used_frame = m_frame_index;
      ++m_cache_hits;
      return entry.texture.get();
    }
  }

  std::unique_ptr<rhi::IGpuTexture> created;
  if (m_callbacks.create_texture) {
    created = m_callbacks.create_texture(norm, usage_mask);
  } else if (m_allocator != nullptr) {
    created = m_allocator->createTexture(norm);
  }
  if (!created) {
    return nullptr;
  }

  rhi::IGpuTexture* ptr = created.get();
  TextureEntry entry;
  entry.desc = norm;
  entry.usage_mask = usage_mask;
  entry.texture = std::move(created);
  entry.last_used_frame = m_frame_index;
  entry.in_use = true;
  m_textures.push_back(std::move(entry));
  ++m_cache_misses;
  return ptr;
}

rhi::IGpuBuffer* FrameGraphTransientPool::acquireBuffer(
    const FrameGraphResourceDesc& desc, uint32_t usage_mask) {
  const FrameGraphResourceDesc norm =
      normalizeDescForPool(FrameGraphResourceShape::Buffer, desc);
  for (BufferEntry& entry : m_buffers) {
    if (!entry.in_use &&
        descEqualForPool(FrameGraphResourceShape::Buffer, entry.desc, norm) &&
        (entry.usage_mask & usage_mask) == usage_mask) {
      entry.in_use = true;
      entry.last_used_frame = m_frame_index;
      ++m_cache_hits;
      return entry.buffer.get();
    }
  }

  std::unique_ptr<rhi::IGpuBuffer> created;
  if (m_callbacks.create_buffer) {
    created = m_callbacks.create_buffer(norm, usage_mask);
  } else if (m_allocator != nullptr) {
    created = m_allocator->createBuffer(norm);
  }
  if (!created) {
    return nullptr;
  }

  rhi::IGpuBuffer* ptr = created.get();
  BufferEntry entry;
  entry.desc = norm;
  entry.usage_mask = usage_mask;
  entry.buffer = std::move(created);
  entry.last_used_frame = m_frame_index;
  entry.in_use = true;
  m_buffers.push_back(std::move(entry));
  ++m_cache_misses;
  return ptr;
}

FrameGraphTransientPoolStats FrameGraphTransientPool::stats() const {
  FrameGraphTransientPoolStats out{};
  for (const TextureEntry& entry : m_textures) {
    if (entry.in_use) {
      ++out.active_slots;
    }
  }
  for (const BufferEntry& entry : m_buffers) {
    if (entry.in_use) {
      ++out.active_slots;
    }
  }
  out.cached_textures = static_cast<uint32_t>(m_textures.size());
  out.cached_buffers = static_cast<uint32_t>(m_buffers.size());
  out.cache_hits = m_cache_hits;
  out.cache_misses = m_cache_misses;
  return out;
}

void FrameGraphTransientPool::releaseTexturePtr(const rhi::IGpuTexture* ptr) {
  for (TextureEntry& entry : m_textures) {
    if (entry.texture.get() == ptr) {
      entry.in_use = false;
      return;
    }
  }
}

void FrameGraphTransientPool::releaseBufferPtr(const rhi::IGpuBuffer* ptr) {
  for (BufferEntry& entry : m_buffers) {
    if (entry.buffer.get() == ptr) {
      entry.in_use = false;
      return;
    }
  }
}

void FrameGraphTransientPool::bindGraph(FrameGraph* graph) {
  if (graph == nullptr) {
    return;
  }
  for (FrameGraph* existing : m_bound_graphs) {
    if (existing == graph) {
      return;
    }
  }
  m_bound_graphs.push_back(graph);
}

void FrameGraphTransientPool::unbindGraph(FrameGraph* graph) {
  m_bound_graphs.erase(
      std::remove(m_bound_graphs.begin(), m_bound_graphs.end(), graph),
      m_bound_graphs.end());
}

void FrameGraphTransientPool::detachBoundGraphs() {
  while (!m_bound_graphs.empty()) {
    FrameGraph* graph = m_bound_graphs.back();
    m_bound_graphs.pop_back();
    if (graph != nullptr) {
      graph->detachPoolAllocation();
    }
  }
}

GraphBuilder::GraphBuilder(FrameGraph& graph) : m_graph(&graph) {}

FrameGraphHandle GraphBuilder::createTransient(FrameGraphResourceShape shape,
                                               const FrameGraphResourceDesc& desc,
                                               const char* debug_name) {
  m_graph->noteSetupMutation();
  return m_graph->addResource(FrameGraphResourceKind::Transient, shape, desc,
                              debug_name);
}

FrameGraphHandle GraphBuilder::createTransientBuffer(
    const FrameGraphBufferDesc& desc, const char* debug_name) {
  m_graph->noteSetupMutation();
  return m_graph->addResource(FrameGraphResourceKind::Transient,
                              FrameGraphResourceShape::Buffer,
                              desc.toResourceDesc(), debug_name);
}

FrameGraphHandle GraphBuilder::importExternal(const FrameGraphResourceDesc& desc,
                                              rhi::IGpuTexture* texture,
                                              const char* debug_name,
                                              bool concurrent_queues) {
  m_graph->noteSetupMutation();
  return m_graph->addResource(FrameGraphResourceKind::External,
                              FrameGraphResourceShape::Texture, desc,
                              debug_name, texture, nullptr, concurrent_queues);
}

FrameGraphHandle GraphBuilder::importExternal(const FrameGraphResourceDesc& desc,
                                              rhi::IGpuBuffer* buffer,
                                              const char* debug_name,
                                              bool concurrent_queues) {
  m_graph->noteSetupMutation();
  return m_graph->addResource(FrameGraphResourceKind::External,
                              FrameGraphResourceShape::Buffer, desc,
                              debug_name, nullptr, buffer, concurrent_queues);
}

FrameGraphPassHandle GraphBuilder::addPass(const char* debug_name,
                                           FrameGraphQueueKind queue) {
  m_graph->noteSetupMutation();
  FrameGraph::Pass pass;
  pass.queue = queue;
  if (debug_name != nullptr) {
    pass.debug_name = debug_name;
  }
  const uint32_t index = static_cast<uint32_t>(m_graph->m_passes.size());
  m_graph->m_passes.push_back(std::move(pass));
  return FrameGraphPassHandle{index};
}

void GraphBuilder::setQueue(FrameGraphPassHandle pass,
                            FrameGraphQueueKind queue) {
  m_graph->noteSetupMutation();
  if (!m_graph->passIndexOk(pass)) {
    m_graph->m_invalid_pass = true;
    return;
  }
  m_graph->m_passes[pass.index].queue = queue;
}

void GraphBuilder::setAllowParallelRecord(FrameGraphPassHandle pass,
                                          bool allow) {
  m_graph->noteSetupMutation();
  if (!m_graph->passIndexOk(pass)) {
    m_graph->m_invalid_pass = true;
    return;
  }
  m_graph->m_passes[pass.index].allow_parallel_record = allow;
}

void GraphBuilder::markSink(FrameGraphPassHandle pass) {
  m_graph->noteSetupMutation();
  if (!m_graph->passIndexOk(pass)) {
    m_graph->m_invalid_pass = true;
    return;
  }
  m_graph->m_passes[pass.index].sink = true;
}

void GraphBuilder::read(FrameGraphPassHandle pass, FrameGraphHandle resource,
                        FrameGraphUsage usage) {
  m_graph->noteSetupMutation();
  m_graph->addAccess(pass, resource, FrameGraphAccessKind::Read, usage);
}

void GraphBuilder::write(FrameGraphPassHandle pass, FrameGraphHandle resource,
                         FrameGraphUsage usage) {
  m_graph->noteSetupMutation();
  m_graph->addAccess(pass, resource, FrameGraphAccessKind::Write, usage);
}

void GraphBuilder::setExecute(FrameGraphPassHandle pass,
                              std::function<void(IFrameGraphRecorder&)> fn) {
  m_graph->noteSetupMutation();
  if (!m_graph->passIndexOk(pass)) {
    m_graph->m_invalid_pass = true;
    return;
  }
  m_graph->m_passes[pass.index].execute = std::move(fn);
}

FrameGraph::~FrameGraph() { destroyOwnedTransients(); }

void FrameGraph::reset() {
  destroyOwnedTransients();
  m_resources.clear();
  m_passes.clear();
  m_accesses.clear();
  m_live_passes.clear();
  m_pass_live_pos.clear();
  m_pass_submission.clear();
  m_pass_wave.clear();
  m_pass_global_wave.clear();
  m_live_adj.clear();
  m_submissions.clear();
  m_barriers.clear();
  m_pass_barrier_range.clear();
  m_transient_slots.clear();
  m_slot_textures.clear();
  m_slot_buffers.clear();
  m_compile_candidates.clear();
  m_compile_options = FrameGraphCompileOptions{};
  m_invalid_pass = false;
  m_compiled = false;
  m_allocated = false;
  m_barriers_planned = false;
}

FrameGraphHandle FrameGraph::addResource(FrameGraphResourceKind kind,
                                         FrameGraphResourceShape shape,
                                         const FrameGraphResourceDesc& desc,
                                         const char* debug_name,
                                         rhi::IGpuTexture* texture,
                                         rhi::IGpuBuffer* buffer,
                                         bool concurrent_queues) {
  Resource resource;
  resource.kind = kind;
  resource.shape = shape;
  resource.desc = desc;
  resource.texture = texture;
  resource.buffer = buffer;
  resource.concurrent_queues = concurrent_queues;
  if (debug_name != nullptr) {
    resource.debug_name = debug_name;
  }
  const uint32_t index = static_cast<uint32_t>(m_resources.size());
  m_resources.push_back(std::move(resource));
  return FrameGraphHandle{index};
}

bool FrameGraph::descIllegal(const Resource& resource) const {
  const FrameGraphResourceDesc& desc = resource.desc;
  if (resource.shape == FrameGraphResourceShape::Buffer) {
    return desc.size == 0;
  }
  return desc.format == FrameGraphFormat::Undefined || desc.width == 0 ||
         desc.height == 0 || desc.depth == 0 || desc.sample_count == 0 ||
         desc.mip_count == 0 || desc.array_layers == 0;
}

bool FrameGraph::importIllegal(const Resource& resource) const {
  if (resource.kind != FrameGraphResourceKind::External) {
    return false;
  }
  if (resource.shape == FrameGraphResourceShape::Buffer) {
    return resource.buffer == nullptr;
  }
  return resource.texture == nullptr;
}

void FrameGraph::addAccess(FrameGraphPassHandle pass, FrameGraphHandle resource,
                           FrameGraphAccessKind kind, FrameGraphUsage usage) {
  if (!passIndexOk(pass)) {
    m_invalid_pass = true;
    return;
  }
  const uint32_t node_index = static_cast<uint32_t>(m_accesses.size());
  m_accesses.push_back(AccessNode{resource, kind, usage, ~0u});
  Pass& target = m_passes[pass.index];
  if (target.first_access == ~0u) {
    target.first_access = node_index;
  } else {
    m_accesses[target.last_access].next = node_index;
  }
  target.last_access = node_index;
}

bool FrameGraph::resourceIndexOk(FrameGraphHandle resource) const {
  return resource.valid() && resource.index < m_resources.size();
}

bool FrameGraph::passIndexOk(FrameGraphPassHandle pass) const {
  return pass.valid() && pass.index < m_passes.size();
}

void FrameGraph::clearCompileOutput() {
  m_live_passes.clear();
  m_pass_live_pos.clear();
  m_pass_submission.clear();
  m_pass_wave.clear();
  m_pass_global_wave.clear();
  m_live_adj.clear();
  m_submissions.clear();
  m_transient_slots.clear();
  for (Resource& resource : m_resources) {
    resource.live = false;
    resource.lifetime = FrameGraphLifetime{};
    resource.pool_slot = k_invalid_pool_slot;
    resource.usage_mask = 0;
  }
}

void FrameGraph::destroyOwnedTransients() {
  if (m_bound_pool != nullptr) {
    if (m_bound_pool_frame == m_bound_pool->m_frame_index) {
      for (rhi::IGpuTexture* tex : m_slot_textures) {
        if (tex != nullptr) {
          m_bound_pool->releaseTexturePtr(tex);
        }
      }
      for (rhi::IGpuBuffer* buf : m_slot_buffers) {
        if (buf != nullptr) {
          m_bound_pool->releaseBufferPtr(buf);
        }
      }
    }
    m_bound_pool->unbindGraph(this);
    m_bound_pool = nullptr;
    m_bound_pool_frame = 0;
  }
  for (Resource& resource : m_resources) {
    resource.owned_texture.reset();
    resource.owned_buffer.reset();
  }
  m_slot_textures.clear();
  m_slot_buffers.clear();
  m_allocated = false;
}

void FrameGraph::detachPoolAllocation() {
  m_bound_pool = nullptr;
  m_bound_pool_frame = 0;
  m_slot_textures.clear();
  m_slot_buffers.clear();
  m_allocated = false;
}

void FrameGraph::clearBarrierPlan() {
  m_barriers.clear();
  m_pass_barrier_range.clear();
  for (FrameGraphSubmission& sub : m_submissions) {
    sub.waits.clear();
    sub.signal_value = 0;
    sub.release_barriers.clear();
  }
  m_barriers_planned = false;
}

void FrameGraph::noteSetupMutation() {
  m_compiled = false;
  destroyOwnedTransients();
  clearCompileOutput();
  clearBarrierPlan();
}

FrameGraphCompileResult FrameGraph::fail(FrameGraphCompileReason reason) {
  m_compiled = false;
  clearCompileOutput();
  clearBarrierPlan();
  return FrameGraphCompileResult{false, reason};
}

uint32_t FrameGraph::passCount() const {
  return static_cast<uint32_t>(m_passes.size());
}

uint32_t FrameGraph::resourceCount() const {
  return static_cast<uint32_t>(m_resources.size());
}

bool FrameGraph::isPassLive(FrameGraphPassHandle pass) const {
  if (!passIndexOk(pass) || pass.index >= m_pass_live_pos.size()) {
    return false;
  }
  return m_pass_live_pos[pass.index] != ~0u;
}

bool FrameGraph::passAllowsParallelRecord(FrameGraphPassHandle pass) const {
  if (!passIndexOk(pass)) {
    return false;
  }
  return m_passes[pass.index].allow_parallel_record;
}

FrameGraphQueueKind FrameGraph::passQueue(FrameGraphPassHandle pass) const {
  if (!passIndexOk(pass)) {
    return FrameGraphQueueKind::Graphics;
  }
  return m_passes[pass.index].queue;
}

FrameGraphQueueKind FrameGraph::effectivePassQueue(
    FrameGraphPassHandle pass) const {
  if (!passIndexOk(pass) || !m_compile_options.dedicated_async_compute) {
    return FrameGraphQueueKind::Graphics;
  }
  return m_passes[pass.index].queue;
}

uint32_t FrameGraph::passSubmissionIndex(FrameGraphPassHandle pass) const {
  if (!passIndexOk(pass) || pass.index >= m_pass_submission.size()) {
    return ~0u;
  }
  return m_pass_submission[pass.index];
}

uint32_t FrameGraph::passWaveIndex(FrameGraphPassHandle pass) const {
  if (!passIndexOk(pass) || pass.index >= m_pass_wave.size()) {
    return ~0u;
  }
  return m_pass_wave[pass.index];
}

const std::vector<FrameGraphSubmission>& FrameGraph::submissions() const {
  if (!m_compiled) {
    return m_empty_submissions;
  }
  return m_submissions;
}

const std::string& FrameGraph::passName(FrameGraphPassHandle pass) const {
  if (!passIndexOk(pass)) {
    return k_empty_name;
  }
  return m_passes[pass.index].debug_name;
}

const std::string& FrameGraph::resourceName(FrameGraphHandle resource) const {
  if (!resourceIndexOk(resource)) {
    return k_empty_name;
  }
  return m_resources[resource.index].debug_name;
}

void FrameGraph::passResourceAccesses(FrameGraphPassHandle pass,
                                      std::vector<uint32_t>& out_reads,
                                      std::vector<uint32_t>& out_writes) const {
  out_reads.clear();
  out_writes.clear();
  if (!passIndexOk(pass)) {
    return;
  }
  for (uint32_t a = m_passes[pass.index].first_access; a != ~0u;
       a = m_accesses[a].next) {
    const AccessNode& node = m_accesses[a];
    if (!node.resource.valid()) {
      continue;
    }
    if (node.kind == FrameGraphAccessKind::Read) {
      out_reads.push_back(node.resource.index);
    } else {
      out_writes.push_back(node.resource.index);
    }
  }
}

bool FrameGraph::isResourceLive(FrameGraphHandle resource) const {
  if (!resourceIndexOk(resource)) {
    return false;
  }
  return m_resources[resource.index].live;
}

bool FrameGraph::isResourceConcurrent(FrameGraphHandle resource) const {
  if (!resourceIndexOk(resource)) {
    return false;
  }
  return m_resources[resource.index].concurrent_queues;
}

FrameGraphLifetime FrameGraph::lifetime(FrameGraphHandle resource) const {
  if (!resourceIndexOk(resource)) {
    return FrameGraphLifetime{};
  }
  return m_resources[resource.index].lifetime;
}

FrameGraphResourceKind FrameGraph::resourceKind(
    FrameGraphHandle resource) const {
  if (!resourceIndexOk(resource)) {
    return FrameGraphResourceKind::Transient;
  }
  return m_resources[resource.index].kind;
}

FrameGraphResourceShape FrameGraph::resourceShape(
    FrameGraphHandle resource) const {
  if (!resourceIndexOk(resource)) {
    return FrameGraphResourceShape::Texture;
  }
  return m_resources[resource.index].shape;
}

FrameGraphResourceDesc FrameGraph::resourceDesc(
    FrameGraphHandle resource) const {
  if (!resourceIndexOk(resource)) {
    return FrameGraphResourceDesc{};
  }
  return m_resources[resource.index].desc;
}

rhi::IGpuTexture* FrameGraph::resolvedTexture(FrameGraphHandle resource) const {
  if (!resourceIndexOk(resource)) {
    return nullptr;
  }
  const Resource& stored = m_resources[resource.index];
  if (stored.shape != FrameGraphResourceShape::Texture) {
    return nullptr;
  }
  if (stored.kind == FrameGraphResourceKind::External) {
    return stored.texture;
  }
  if (stored.kind == FrameGraphResourceKind::Transient) {
    if (stored.owned_texture) {
      return stored.owned_texture.get();
    }
    if (stored.pool_slot < m_slot_textures.size()) {
      return m_slot_textures[stored.pool_slot];
    }
  }
  return nullptr;
}

rhi::IGpuBuffer* FrameGraph::resolvedBuffer(FrameGraphHandle resource) const {
  if (!resourceIndexOk(resource)) {
    return nullptr;
  }
  const Resource& stored = m_resources[resource.index];
  if (stored.shape != FrameGraphResourceShape::Buffer) {
    return nullptr;
  }
  if (stored.kind == FrameGraphResourceKind::External) {
    return stored.buffer;
  }
  if (stored.kind == FrameGraphResourceKind::Transient) {
    if (stored.owned_buffer) {
      return stored.owned_buffer.get();
    }
    if (stored.pool_slot < m_slot_buffers.size()) {
      return m_slot_buffers[stored.pool_slot];
    }
  }
  return nullptr;
}

uint32_t FrameGraph::transientPoolSlot(FrameGraphHandle resource) const {
  if (!resourceIndexOk(resource)) {
    return k_invalid_pool_slot;
  }
  return m_resources[resource.index].pool_slot;
}

uint32_t FrameGraph::transientPoolSlotCount() const {
  return static_cast<uint32_t>(m_transient_slots.size());
}

const std::vector<FrameGraphTransientSlot>& FrameGraph::transientPoolSlots()
    const {
  return m_transient_slots;
}

FrameGraphCapacityStats FrameGraph::capacityStats() const {
  FrameGraphCapacityStats stats{};
  stats.resources_capacity = m_resources.capacity();
  stats.passes_capacity = m_passes.capacity();
  stats.accesses_capacity = m_accesses.capacity();
  stats.live_passes_capacity = m_live_passes.capacity();
  stats.barriers_capacity = m_barriers.capacity();
  stats.transient_slots_capacity = m_transient_slots.capacity();
  stats.submissions_capacity = m_submissions.capacity();
  stats.pass_wave_capacity = m_pass_wave.capacity();
  return stats;
}

FrameGraphAllocateResult FrameGraph::allocate(IFrameGraphAllocator& allocator) {
  if (!m_compiled) {
    return FrameGraphAllocateResult{false,
                                    FrameGraphAllocateReason::NotCompiled};
  }
  if (m_allocated) {
    return FrameGraphAllocateResult{true, FrameGraphAllocateReason::Ok};
  }
  for (Resource& resource : m_resources) {
    if (resource.kind != FrameGraphResourceKind::Transient || !resource.live) {
      continue;
    }
    if (resource.shape == FrameGraphResourceShape::Texture) {
      resource.owned_texture = allocator.createTexture(resource.desc);
      if (!resource.owned_texture) {
        destroyOwnedTransients();
        return FrameGraphAllocateResult{false,
                                        FrameGraphAllocateReason::AllocFailed};
      }
    } else {
      resource.owned_buffer = allocator.createBuffer(resource.desc);
      if (!resource.owned_buffer) {
        destroyOwnedTransients();
        return FrameGraphAllocateResult{false,
                                        FrameGraphAllocateReason::AllocFailed};
      }
    }
  }
  m_allocated = true;
  return FrameGraphAllocateResult{true, FrameGraphAllocateReason::Ok};
}

FrameGraphAllocateResult FrameGraph::allocate(FrameGraphTransientPool& pool) {
  if (!m_compiled) {
    return FrameGraphAllocateResult{false,
                                    FrameGraphAllocateReason::NotCompiled};
  }
  if (m_allocated) {
    return FrameGraphAllocateResult{true, FrameGraphAllocateReason::Ok};
  }

  const std::size_t slot_count = m_transient_slots.size();
  m_slot_textures.assign(slot_count, nullptr);
  m_slot_buffers.assign(slot_count, nullptr);

  auto rollback = [&]() {
    for (rhi::IGpuTexture* tex : m_slot_textures) {
      if (tex != nullptr) {
        pool.releaseTexturePtr(tex);
      }
    }
    for (rhi::IGpuBuffer* buf : m_slot_buffers) {
      if (buf != nullptr) {
        pool.releaseBufferPtr(buf);
      }
    }
    m_slot_textures.clear();
    m_slot_buffers.clear();
  };

  for (std::size_t i = 0; i < slot_count; ++i) {
    const FrameGraphTransientSlot& slot = m_transient_slots[i];
    if (slot.shape == FrameGraphResourceShape::Texture) {
      rhi::IGpuTexture* tex =
          pool.acquireTexture(slot.desc, slot.combined_usage_mask);
      if (tex == nullptr) {
        rollback();
        return FrameGraphAllocateResult{false,
                                        FrameGraphAllocateReason::AllocFailed};
      }
      m_slot_textures[i] = tex;
    } else {
      rhi::IGpuBuffer* buf =
          pool.acquireBuffer(slot.desc, slot.combined_usage_mask);
      if (buf == nullptr) {
        rollback();
        return FrameGraphAllocateResult{false,
                                        FrameGraphAllocateReason::AllocFailed};
      }
      m_slot_buffers[i] = buf;
    }
  }

  m_bound_pool = &pool;
  m_bound_pool_frame = pool.m_frame_index;
  pool.bindGraph(this);
  m_allocated = true;
  return FrameGraphAllocateResult{true, FrameGraphAllocateReason::Ok};
}

void FrameGraph::planTransientPool() {
  m_transient_slots.clear();
  m_compile_candidates.clear();

  const uint32_t resource_count = static_cast<uint32_t>(m_resources.size());
  std::vector<uint32_t> res_queue_mask(resource_count, 0u);
  if (m_compile_options.dedicated_async_compute) {
    for (const FrameGraphPassHandle& pass_handle : m_live_passes) {
      const uint32_t qbit = queueMaskBit(effectivePassQueue(pass_handle));
      const Pass& pass = m_passes[pass_handle.index];
      for (uint32_t a = pass.first_access; a != ~0u; a = m_accesses[a].next) {
        res_queue_mask[m_accesses[a].resource.index] |= qbit;
      }
    }
  }

  for (uint32_t i = 0; i < resource_count; ++i) {
    Resource& res = m_resources[i];
    res.pool_slot = k_invalid_pool_slot;
    if (res.kind == FrameGraphResourceKind::Transient && res.live) {
      m_compile_candidates.push_back(i);
    }
  }

  std::sort(m_compile_candidates.begin(), m_compile_candidates.end(),
            [&](uint32_t a_idx, uint32_t b_idx) {
              const Resource& a = m_resources[a_idx];
              const Resource& b = m_resources[b_idx];
              if (a.lifetime.first != b.lifetime.first) {
                return a.lifetime.first < b.lifetime.first;
              }
              if (a.lifetime.last != b.lifetime.last) {
                return a.lifetime.last < b.lifetime.last;
              }
              return a_idx < b_idx;
            });

  std::vector<uint32_t> slot_queue_mask;
  slot_queue_mask.reserve(m_compile_candidates.size());
  std::vector<uint32_t> slot_last_global_wave;
  slot_last_global_wave.reserve(m_compile_candidates.size());

  const bool wave_safe_aliasing = m_compile_options.enable_parallel_waves;

  for (uint32_t res_index : m_compile_candidates) {
    Resource& res = m_resources[res_index];
    const FrameGraphResourceDesc norm_desc =
        normalizeDescForPool(res.shape, res.desc);
    const uint32_t rmask = res_queue_mask[res_index];
    const uint32_t first_global_wave =
        wave_safe_aliasing
            ? m_pass_global_wave[m_live_passes[res.lifetime.first].index]
            : 0u;
    const uint32_t last_global_wave =
        wave_safe_aliasing
            ? m_pass_global_wave[m_live_passes[res.lifetime.last].index]
            : 0u;

    uint32_t matched_slot = k_invalid_pool_slot;
    for (uint32_t slot_index = 0;
         slot_index < static_cast<uint32_t>(m_transient_slots.size());
         ++slot_index) {
      FrameGraphTransientSlot& slot = m_transient_slots[slot_index];
      const bool queue_safe =
          !m_compile_options.dedicated_async_compute ||
          (isSingleQueueMask(rmask) && slot_queue_mask[slot_index] == rmask);
      const bool wave_safe =
          !wave_safe_aliasing ||
          (slot_last_global_wave[slot_index] < first_global_wave);
      if (queue_safe && wave_safe && slot.shape == res.shape &&
          descEqualForPool(res.shape, slot.desc, norm_desc) &&
          slot.last_use < res.lifetime.first) {
        matched_slot = slot_index;
        slot.last_use = res.lifetime.last;
        slot_last_global_wave[slot_index] = last_global_wave;
        slot.combined_usage_mask |= res.usage_mask;
        slot.resources.push_back(FrameGraphHandle{res_index});
        break;
      }
    }

    if (matched_slot == k_invalid_pool_slot) {
      matched_slot = static_cast<uint32_t>(m_transient_slots.size());
      FrameGraphTransientSlot slot;
      slot.slot_index = matched_slot;
      slot.shape = res.shape;
      slot.desc = norm_desc;
      slot.combined_usage_mask = res.usage_mask;
      slot.first_use = res.lifetime.first;
      slot.last_use = res.lifetime.last;
      slot.resources.push_back(FrameGraphHandle{res_index});
      m_transient_slots.push_back(std::move(slot));
      slot_queue_mask.push_back(rmask);
      slot_last_global_wave.push_back(last_global_wave);
    }

    res.pool_slot = matched_slot;
  }
}

FrameGraphCompileResult FrameGraph::compile(
    const FrameGraphCompileOptions& options) {
  m_compiled = false;
  m_compile_options = options;
  clearCompileOutput();

  if (m_invalid_pass) {
    return fail(FrameGraphCompileReason::InvalidPass);
  }

  for (const Resource& resource : m_resources) {
    if (descIllegal(resource)) {
      return fail(FrameGraphCompileReason::InvalidDesc);
    }
  }

  for (const Resource& resource : m_resources) {
    if (importIllegal(resource)) {
      return fail(FrameGraphCompileReason::InvalidImport);
    }
  }

  const uint32_t pass_count = static_cast<uint32_t>(m_passes.size());
  bool any_sink = false;
  bool dangling = false;
  for (const Pass& pass : m_passes) {
    if (pass.sink) {
      any_sink = true;
    }
    for (uint32_t a = pass.first_access; a != ~0u; a = m_accesses[a].next) {
      if (!resourceIndexOk(m_accesses[a].resource)) {
        dangling = true;
      }
    }
  }
  if (dangling) {
    return fail(FrameGraphCompileReason::DanglingAccess);
  }
  for (const Pass& pass : m_passes) {
    for (uint32_t a = pass.first_access; a != ~0u; a = m_accesses[a].next) {
      const AccessNode& access = m_accesses[a];
      const Resource& res = m_resources[access.resource.index];
      if (!isUsageCompatibleWithShape(res.shape, access.usage)) {
        return fail(FrameGraphCompileReason::InvalidDesc);
      }
    }
  }
  if (!any_sink) {
    return fail(FrameGraphCompileReason::NoSink);
  }

  std::vector<FrameGraphQueueKind> eff_queue(pass_count,
                                             FrameGraphQueueKind::Graphics);
  if (m_compile_options.dedicated_async_compute) {
    for (uint32_t p = 0; p < pass_count; ++p) {
      eff_queue[p] = m_passes[p].queue;
    }
  }

  std::vector<std::vector<uint32_t>> adj(pass_count);
  std::vector<std::vector<uint32_t>> radj(pass_count);

  auto add_edge = [&](uint32_t from, uint32_t to) {
    if (from == to) {
      return;
    }
    for (uint32_t existing : adj[from]) {
      if (existing == to) {
        return;
      }
    }
    adj[from].push_back(to);
    radj[to].push_back(from);
  };

  const uint32_t resource_count = static_cast<uint32_t>(m_resources.size());
  std::vector<uint32_t> reads_since_write;
  for (uint32_t resource_index = 0; resource_index < resource_count;
       ++resource_index) {
    uint32_t last_write = ~0u;
    reads_since_write.clear();
    for (uint32_t pass_index = 0; pass_index < pass_count; ++pass_index) {
      const Pass& pass = m_passes[pass_index];
      for (uint32_t a = pass.first_access; a != ~0u; a = m_accesses[a].next) {
        const AccessNode& access = m_accesses[a];
        if (access.resource.index != resource_index) {
          continue;
        }
        if (access.kind == FrameGraphAccessKind::Read) {
          if (last_write != ~0u) {
            add_edge(last_write, pass_index);
          }
          reads_since_write.push_back(pass_index);
        } else {
          if (last_write != ~0u) {
            add_edge(last_write, pass_index);
          }
          for (uint32_t reader : reads_since_write) {
            add_edge(reader, pass_index);
          }
          reads_since_write.clear();
          last_write = pass_index;
        }
      }
    }
  }

  std::vector<uint8_t> reach_sink(pass_count, 0);
  std::queue<uint32_t> walk;
  for (uint32_t pass_index = 0; pass_index < pass_count; ++pass_index) {
    if (m_passes[pass_index].sink) {
      walk.push(pass_index);
      reach_sink[pass_index] = 1;
    }
  }
  while (!walk.empty()) {
    const uint32_t pass_index = walk.front();
    walk.pop();
    for (uint32_t pred : radj[pass_index]) {
      if (reach_sink[pred] != 0) {
        continue;
      }
      reach_sink[pred] = 1;
      walk.push(pred);
    }
  }

  // Add Read -> Read serialization edges ONLY between live passes, so dead
  // readers are never resurrected (P1-3):
  // - Cross-queue (when dedicated_async_compute): serialize unless
  //   concurrent_queues && same layout.
  // - Intra-queue: serialize when usage differs (e.g. Sampled vs TransferSrc,
  //   or Buffer Storage vs IndirectArgs) so planBarriers()'s layout/visibility
  //   barrier always separates distinct waves.
  // Same-queue, same-usage Read -> Read emits NO edge and stays parallel.
  {
    struct ReaderState {
      uint32_t pass_index{0};
      FrameGraphUsage usage{FrameGraphUsage::Sampled};
      FrameGraphImageLayout layout{FrameGraphImageLayout::Undefined};
    };
    std::vector<ReaderState> reader_states;
    for (uint32_t resource_index = 0; resource_index < resource_count;
         ++resource_index) {
      const Resource& res = m_resources[resource_index];
      reader_states.clear();
      for (uint32_t pass_index = 0; pass_index < pass_count; ++pass_index) {
        const Pass& pass = m_passes[pass_index];
        for (uint32_t a = pass.first_access; a != ~0u; a = m_accesses[a].next) {
          const AccessNode& access = m_accesses[a];
          if (access.resource.index != resource_index) {
            continue;
          }
          if (access.kind == FrameGraphAccessKind::Read) {
            if (reach_sink[pass_index] == 0) {
              continue;
            }
            FrameGraphResourceState state{};
            state.undefined = false;
            state.access = access.kind;
            state.usage = access.usage;
            const FrameGraphImageLayout layout =
                deriveFrameGraphSyncState(state, res.shape, res.desc.format)
                    .layout;
            for (const ReaderState& prev : reader_states) {
              const bool cross_q =
                  m_compile_options.dedicated_async_compute &&
                  (eff_queue[prev.pass_index] != eff_queue[pass_index]);
              if (cross_q) {
                if (!res.concurrent_queues || prev.layout != layout) {
                  add_edge(prev.pass_index, pass_index);
                }
              } else if (prev.usage != access.usage) {
                add_edge(prev.pass_index, pass_index);
              }
            }
            reader_states.push_back(
                ReaderState{pass_index, access.usage, layout});
          } else {
            reader_states.clear();
          }
        }
      }
    }
  }

  uint32_t live_count = 0;
  std::vector<uint32_t> live_indegree(pass_count, 0);
  for (uint32_t pass_index = 0; pass_index < pass_count; ++pass_index) {
    if (reach_sink[pass_index] == 0) {
      continue;
    }
    ++live_count;
    for (uint32_t next : adj[pass_index]) {
      if (reach_sink[next] != 0) {
        ++live_indegree[next];
      }
    }
  }

  std::vector<uint32_t> topo;
  topo.reserve(live_count);
  m_pass_submission.assign(pass_count, ~0u);
  m_pass_wave.assign(pass_count, ~0u);
  m_pass_global_wave.assign(pass_count, ~0u);
  m_submissions.clear();

  uint32_t next_global_wave = 0u;
  auto emit_level_waves = [&](FrameGraphSubmission& sub,
                              const std::vector<uint32_t>& level_passes) {
    std::vector<FrameGraphPassHandle> parallel_passes;
    std::vector<uint32_t> serial_passes;
    parallel_passes.reserve(level_passes.size());
    for (uint32_t u : level_passes) {
      if (m_passes[u].allow_parallel_record) {
        parallel_passes.push_back(FrameGraphPassHandle{u});
      } else {
        serial_passes.push_back(u);
      }
    }
    if (!parallel_passes.empty()) {
      const uint32_t local_wave = static_cast<uint32_t>(sub.waves.size());
      const uint32_t global_wave = next_global_wave++;
      FrameGraphWave wave{};
      wave.wave_index = local_wave;
      wave.queue = sub.queue;
      wave.allow_parallel = (parallel_passes.size() > 1u);
      wave.passes = std::move(parallel_passes);
      for (const FrameGraphPassHandle h : wave.passes) {
        topo.push_back(h.index);
        sub.passes.push_back(h);
        m_pass_submission[h.index] = sub.submission_index;
        m_pass_wave[h.index] = local_wave;
        m_pass_global_wave[h.index] = global_wave;
      }
      sub.waves.push_back(std::move(wave));
    }
    for (uint32_t u : serial_passes) {
      const uint32_t local_wave = static_cast<uint32_t>(sub.waves.size());
      const uint32_t global_wave = next_global_wave++;
      FrameGraphWave wave{};
      wave.wave_index = local_wave;
      wave.queue = sub.queue;
      wave.allow_parallel = false;
      wave.passes.push_back(FrameGraphPassHandle{u});
      topo.push_back(u);
      sub.passes.push_back(FrameGraphPassHandle{u});
      m_pass_submission[u] = sub.submission_index;
      m_pass_wave[u] = local_wave;
      m_pass_global_wave[u] = global_wave;
      sub.waves.push_back(std::move(wave));
    }
  };

  if (!m_compile_options.dedicated_async_compute) {
    if (!m_compile_options.enable_parallel_waves) {
      std::queue<uint32_t> ready;
      for (uint32_t pass_index = 0; pass_index < pass_count; ++pass_index) {
        if (reach_sink[pass_index] != 0 && live_indegree[pass_index] == 0) {
          ready.push(pass_index);
        }
      }
      std::vector<uint32_t> remaining_indegree = live_indegree;
      while (!ready.empty()) {
        const uint32_t pass_index = ready.front();
        ready.pop();
        topo.push_back(pass_index);
        for (uint32_t next : adj[pass_index]) {
          if (reach_sink[next] == 0) {
            continue;
          }
          --remaining_indegree[next];
          if (remaining_indegree[next] == 0) {
            ready.push(next);
          }
        }
      }
      if (topo.size() != live_count) {
        return fail(FrameGraphCompileReason::Cycle);
      }
      FrameGraphSubmission sub{};
      sub.submission_index = 0;
      sub.queue = FrameGraphQueueKind::Graphics;
      sub.passes.reserve(topo.size());
      for (uint32_t pass_index : topo) {
        sub.passes.push_back(FrameGraphPassHandle{pass_index});
        m_pass_submission[pass_index] = 0;
      }
      m_submissions.push_back(std::move(sub));
    } else {
      using MinHeap = std::priority_queue<uint32_t, std::vector<uint32_t>,
                                          std::greater<uint32_t>>;
      MinHeap ready;
      for (uint32_t pass_index = 0; pass_index < pass_count; ++pass_index) {
        if (reach_sink[pass_index] != 0 && live_indegree[pass_index] == 0) {
          ready.push(pass_index);
        }
      }
      std::vector<uint32_t> remaining_indegree = live_indegree;
      std::vector<uint32_t> level_passes;
      FrameGraphSubmission sub{};
      sub.submission_index = 0;
      sub.queue = FrameGraphQueueKind::Graphics;
      sub.passes.reserve(live_count);
      while (!ready.empty()) {
        MinHeap next_ready;
        level_passes.clear();
        while (!ready.empty()) {
          const uint32_t u = ready.top();
          ready.pop();
          level_passes.push_back(u);
          for (uint32_t next : adj[u]) {
            if (reach_sink[next] == 0) {
              continue;
            }
            --remaining_indegree[next];
            if (remaining_indegree[next] == 0) {
              next_ready.push(next);
            }
          }
        }
        emit_level_waves(sub, level_passes);
        ready = std::move(next_ready);
      }
      if (topo.size() != live_count) {
        return fail(FrameGraphCompileReason::Cycle);
      }
      m_submissions.push_back(std::move(sub));
    }
  } else {
    using MinHeap = std::priority_queue<uint32_t, std::vector<uint32_t>,
                                        std::greater<uint32_t>>;
    MinHeap ready[2];
    for (uint32_t pass_index = 0; pass_index < pass_count; ++pass_index) {
      if (reach_sink[pass_index] != 0 && live_indegree[pass_index] == 0) {
        ready[static_cast<uint32_t>(eff_queue[pass_index])].push(pass_index);
      }
    }
    std::vector<uint32_t> remaining_indegree = live_indegree;
    std::vector<uint8_t> cross_queue_blocked(pass_count, 0);
    std::vector<uint32_t> level_passes;
    const FrameGraphQueueKind wave_order[2] = {
        FrameGraphQueueKind::AsyncCompute, FrameGraphQueueKind::Graphics};
    while (!ready[0].empty() || !ready[1].empty()) {
      MinHeap next_ready[2];
      std::fill(cross_queue_blocked.begin(), cross_queue_blocked.end(), 0);
      for (FrameGraphQueueKind q : wave_order) {
        const uint32_t qi = static_cast<uint32_t>(q);
        if (ready[qi].empty()) {
          continue;
        }
        FrameGraphSubmission sub{};
        sub.submission_index = static_cast<uint32_t>(m_submissions.size());
        sub.queue = q;
        if (!m_compile_options.enable_parallel_waves) {
          while (!ready[qi].empty()) {
            const uint32_t u = ready[qi].top();
            ready[qi].pop();
            topo.push_back(u);
            sub.passes.push_back(FrameGraphPassHandle{u});
            m_pass_submission[u] = sub.submission_index;
            for (uint32_t w : adj[u]) {
              if (reach_sink[w] == 0) {
                continue;
              }
              const uint32_t wi = static_cast<uint32_t>(eff_queue[w]);
              if (wi != qi) {
                // Defer passes with cross-queue predecessors from the current
                // wave into next_ready so the current wave's other queue stays
                // wait-free for Wave 0 overlap (P1-1).
                cross_queue_blocked[w] = 1;
              }
              --remaining_indegree[w];
              if (remaining_indegree[w] == 0) {
                if (wi == qi && cross_queue_blocked[w] == 0) {
                  ready[wi].push(w);
                } else {
                  next_ready[wi].push(w);
                }
              }
            }
          }
        } else {
          while (!ready[qi].empty()) {
            MinHeap next_same_q;
            level_passes.clear();
            while (!ready[qi].empty()) {
              const uint32_t u = ready[qi].top();
              ready[qi].pop();
              level_passes.push_back(u);
              for (uint32_t w : adj[u]) {
                if (reach_sink[w] == 0) {
                  continue;
                }
                const uint32_t wi = static_cast<uint32_t>(eff_queue[w]);
                if (wi != qi) {
                  cross_queue_blocked[w] = 1;
                }
                --remaining_indegree[w];
                if (remaining_indegree[w] == 0) {
                  if (wi == qi && cross_queue_blocked[w] == 0) {
                    next_same_q.push(w);
                  } else {
                    next_ready[wi].push(w);
                  }
                }
              }
            }
            emit_level_waves(sub, level_passes);
            ready[qi] = std::move(next_same_q);
          }
        }
        m_submissions.push_back(std::move(sub));
      }
      ready[0] = std::move(next_ready[0]);
      ready[1] = std::move(next_ready[1]);
    }
    if (topo.size() != live_count) {
      return fail(FrameGraphCompileReason::Cycle);
    }
  }

  m_live_adj.assign(pass_count, {});
  for (uint32_t u : topo) {
    for (uint32_t w : adj[u]) {
      if (reach_sink[w] != 0) {
        m_live_adj[u].push_back(w);
      }
    }
  }

  m_pass_live_pos.assign(pass_count, ~0u);
  for (uint32_t live_i = 0; live_i < static_cast<uint32_t>(topo.size());
       ++live_i) {
    const uint32_t pass_index = topo[live_i];
    m_live_passes.push_back(FrameGraphPassHandle{pass_index});
    m_pass_live_pos[pass_index] = live_i;
  }

  for (uint32_t live_i = 0;
       live_i < static_cast<uint32_t>(m_live_passes.size()); ++live_i) {
    const Pass& pass = m_passes[m_live_passes[live_i].index];
    for (uint32_t a = pass.first_access; a != ~0u; a = m_accesses[a].next) {
      const AccessNode& access = m_accesses[a];
      Resource& resource = m_resources[access.resource.index];
      if (!resource.live) {
        resource.live = true;
        resource.lifetime.first = live_i;
        resource.lifetime.last = live_i;
      } else {
        resource.lifetime.last = live_i;
      }
      resource.usage_mask |= (1u << static_cast<uint32_t>(access.usage));
    }
  }

  planTransientPool();

  if (!m_compile_options.enable_parallel_waves) {
    // Post-aliasing wave grouping preserves 100% Slice 1-3 transient slot
    // aliasing while ensuring sub.waves is always populated and hazard-free.
    std::vector<std::vector<uint32_t>> alias_adj(pass_count);
    for (const FrameGraphTransientSlot& slot : m_transient_slots) {
      for (std::size_t pos = 1; pos < slot.resources.size(); ++pos) {
        const Resource& prev_res = m_resources[slot.resources[pos - 1].index];
        const Resource& curr_res = m_resources[slot.resources[pos].index];
        const uint32_t prev_pass = m_live_passes[prev_res.lifetime.last].index;
        const uint32_t curr_pass = m_live_passes[curr_res.lifetime.first].index;
        if (prev_pass != curr_pass) {
          alias_adj[prev_pass].push_back(curr_pass);
        }
      }
    }

    auto has_edge_between = [&](uint32_t u, uint32_t v) -> bool {
      for (uint32_t w : m_live_adj[u]) {
        if (w == v) {
          return true;
        }
      }
      for (uint32_t w : alias_adj[u]) {
        if (w == v) {
          return true;
        }
      }
      return false;
    };

    for (FrameGraphSubmission& sub : m_submissions) {
      sub.waves.clear();
      FrameGraphWave current{};
      bool has_current = false;
      auto flush_current = [&]() {
        if (!has_current || current.passes.empty()) {
          return;
        }
        current.wave_index = static_cast<uint32_t>(sub.waves.size());
        current.queue = sub.queue;
        current.allow_parallel =
            (current.passes.size() > 1u) &&
            m_passes[current.passes.front().index].allow_parallel_record;
        for (const FrameGraphPassHandle h : current.passes) {
          m_pass_wave[h.index] = current.wave_index;
          m_pass_global_wave[h.index] = next_global_wave;
        }
        ++next_global_wave;
        sub.waves.push_back(std::move(current));
        current = FrameGraphWave{};
        has_current = false;
      };

      for (const FrameGraphPassHandle p_handle : sub.passes) {
        const uint32_t p = p_handle.index;
        bool can_join =
            has_current && m_passes[p].allow_parallel_record &&
            m_passes[current.passes.front().index].allow_parallel_record;
        if (can_join) {
          for (const FrameGraphPassHandle existing : current.passes) {
            if (has_edge_between(existing.index, p) ||
                has_edge_between(p, existing.index)) {
              can_join = false;
              break;
            }
          }
        }
        if (!can_join) {
          flush_current();
        }
        current.passes.push_back(p_handle);
        has_current = true;
      }
      flush_current();
    }
  }

  m_compiled = true;
  return FrameGraphCompileResult{true, FrameGraphCompileReason::Ok};
}

const std::vector<FrameGraphBarrier>& FrameGraph::barriers() const {
  if (!m_compiled || !m_barriers_planned) {
    return m_empty_barriers;
  }
  return m_barriers;
}

FrameGraphPlanBarriersResult FrameGraph::planBarriers() {
  if (!m_compiled) {
    return FrameGraphPlanBarriersResult{
        false, FrameGraphPlanBarriersReason::NotCompiled};
  }
  if (m_barriers_planned) {
    return FrameGraphPlanBarriersResult{true, FrameGraphPlanBarriersReason::Ok};
  }

  m_barriers.clear();
  for (FrameGraphSubmission& sub : m_submissions) {
    sub.waits.clear();
    sub.signal_value = 0;
    sub.release_barriers.clear();
  }
  const uint32_t resource_count = static_cast<uint32_t>(m_resources.size());

  struct ChainPass {
    FrameGraphPassHandle pass{};
    FrameGraphResourceState first{};
    FrameGraphResourceState last{};
    bool has_write{false};
    FrameGraphResourceState last_write{};
    FrameGraphStageFlags all_stages{FrameGraphStage::k_none};
    FrameGraphAccessFlags write_access{FrameGraphAccess::k_none};
  };

  std::vector<std::vector<ChainPass>> chains(resource_count);
  for (uint32_t resource_index = 0; resource_index < resource_count;
       ++resource_index) {
    if (!m_resources[resource_index].live) {
      continue;
    }
    const FrameGraphResourceShape resource_shape =
        m_resources[resource_index].shape;
    std::vector<ChainPass>& chain = chains[resource_index];
    for (const FrameGraphPassHandle& pass_handle : m_live_passes) {
      const Pass& pass = m_passes[pass_handle.index];
      ChainPass entry;
      entry.pass = pass_handle;
      bool any = false;
      for (uint32_t a = pass.first_access; a != ~0u; a = m_accesses[a].next) {
        const AccessNode& access = m_accesses[a];
        if (access.resource.index != resource_index) {
          continue;
        }
        FrameGraphResourceState state;
        state.undefined = false;
        state.access = access.kind;
        state.usage = access.usage;
        if (!any) {
          entry.first = state;
          any = true;
        }
        entry.last = state;
        const FrameGraphSyncState sync =
            deriveFrameGraphSyncState(state, resource_shape);
        entry.all_stages |= sync.stage;
        const FrameGraphAccessFlags write_bits =
            sync.access & k_frame_graph_write_access_mask;
        if (write_bits != 0) {
          entry.has_write = true;
          entry.last_write = state;
          entry.write_access |= write_bits;
        }
      }
      if (any) {
        chain.push_back(entry);
      }
    }
  }

  for (uint32_t resource_index = 0; resource_index < resource_count;
       ++resource_index) {
    const Resource& resource = m_resources[resource_index];
    if (!resource.live) {
      continue;
    }
    const std::vector<ChainPass>& chain = chains[resource_index];
    if (chain.empty()) {
      continue;
    }

    const FrameGraphHandle handle{resource_index};
    if (resource.kind == FrameGraphResourceKind::Transient) {
      const FrameGraphQueueKind q_first = effectivePassQueue(chain.front().pass);
      FrameGraphBarrier row;
      row.resource = handle;
      row.from.undefined = true;
      row.to = chain.front().first;
      row.after = FrameGraphPassHandle{};
      row.before = chain.front().pass;
      row.aliasing = false;
      row.qfot = FrameGraphQfotKind::None;
      row.src_queue = q_first;
      row.dst_queue = q_first;

      if (resource.pool_slot < m_transient_slots.size()) {
        const std::vector<FrameGraphHandle>& slot_resources =
            m_transient_slots[resource.pool_slot].resources;
        for (std::size_t pos = 1; pos < slot_resources.size(); ++pos) {
          if (slot_resources[pos].index == resource_index) {
            const uint32_t prev_index = slot_resources[pos - 1].index;
            if (prev_index < chains.size() && !chains[prev_index].empty()) {
              const ChainPass& prev_last = chains[prev_index].back();
              row.from.undefined = true;
              if (prev_last.has_write) {
                row.from.access = prev_last.last_write.access;
                row.from.usage = prev_last.last_write.usage;
              } else {
                row.from.access = prev_last.last.access;
                row.from.usage = prev_last.last.usage;
              }
              row.aliasing_src_stages = prev_last.all_stages;
              row.aliasing_src_access = prev_last.write_access;
              row.after = prev_last.pass;
              row.src_queue = effectivePassQueue(prev_last.pass);
              row.aliasing = true;
            }
            break;
          }
        }
      }
      m_barriers.push_back(row);
    }

    for (uint32_t i = 1; i < static_cast<uint32_t>(chain.size()); ++i) {
      const FrameGraphResourceState& from = chain[i - 1].last;
      const FrameGraphResourceState& to = chain[i].first;
      const FrameGraphQueueKind q_src = effectivePassQueue(chain[i - 1].pass);
      const FrameGraphQueueKind q_dst = effectivePassQueue(chain[i].pass);
      const bool cross_queue =
          m_compile_options.dedicated_async_compute && (q_src != q_dst);
      const bool use_qfot = cross_queue && !resource.concurrent_queues;
      if (!use_qfot && !from.undefined && !to.undefined &&
          from.access == FrameGraphAccessKind::Read &&
          to.access == FrameGraphAccessKind::Read && from.usage == to.usage) {
        continue;
      }
      if (!use_qfot) {
        FrameGraphBarrier row;
        row.resource = handle;
        row.from = from;
        row.to = to;
        row.after = chain[i - 1].pass;
        row.before = chain[i].pass;
        row.aliasing = false;
        row.qfot = FrameGraphQfotKind::None;
        row.src_queue = q_src;
        row.dst_queue = q_dst;
        m_barriers.push_back(row);
      } else {
        FrameGraphBarrier rel;
        rel.resource = handle;
        rel.from = from;
        rel.to = to;
        rel.after = chain[i - 1].pass;
        rel.before = chain[i].pass;
        rel.aliasing = false;
        rel.qfot = FrameGraphQfotKind::Release;
        rel.src_queue = q_src;
        rel.dst_queue = q_dst;
        m_barriers.push_back(rel);

        const uint32_t sub_src = m_pass_submission[chain[i - 1].pass.index];
        if (sub_src < m_submissions.size()) {
          m_submissions[sub_src].release_barriers.push_back(rel);
        }

        FrameGraphBarrier acq = rel;
        acq.qfot = FrameGraphQfotKind::Acquire;
        m_barriers.push_back(acq);
      }
    }
  }

  std::sort(m_barriers.begin(), m_barriers.end(),
            [&](const FrameGraphBarrier& a, const FrameGraphBarrier& b) {
              const uint32_t a_pos = m_pass_live_pos[a.before.index];
              const uint32_t b_pos = m_pass_live_pos[b.before.index];
              if (a_pos != b_pos) {
                return a_pos < b_pos;
              }
              if (a.resource.index != b.resource.index) {
                return a.resource.index < b.resource.index;
              }
              return static_cast<uint8_t>(a.qfot) <
                     static_cast<uint8_t>(b.qfot);
            });

  for (FrameGraphSubmission& sub : m_submissions) {
    std::sort(sub.release_barriers.begin(), sub.release_barriers.end(),
              [](const FrameGraphBarrier& a, const FrameGraphBarrier& b) {
                if (a.resource.index != b.resource.index) {
                  return a.resource.index < b.resource.index;
                }
                return a.before.index < b.before.index;
              });
  }

  m_pass_barrier_range.assign(m_live_passes.size(), {0u, 0u});
  for (uint32_t bi = 0; bi < static_cast<uint32_t>(m_barriers.size()); ++bi) {
    const uint32_t pos = m_pass_live_pos[m_barriers[bi].before.index];
    if (pos >= m_pass_barrier_range.size()) {
      continue;
    }
    if (m_pass_barrier_range[pos].second == 0u) {
      m_pass_barrier_range[pos].first = bi;
    }
    m_pass_barrier_range[pos].second = bi + 1u;
  }

  if (m_compile_options.dedicated_async_compute && !m_submissions.empty()) {
    const std::size_t sub_count = m_submissions.size();
    struct ReqWait {
      uint32_t src_sub{0};
      FrameGraphQueueKind src_queue{FrameGraphQueueKind::Graphics};
      FrameGraphStageFlags dst_stages{FrameGraphStage::k_none};
    };
    std::vector<std::vector<ReqWait>> req_waits(sub_count);
    std::vector<uint8_t> needs_signal(sub_count, 0);

    auto add_req_wait = [&](uint32_t dst_sub, uint32_t src_sub,
                            FrameGraphQueueKind src_queue,
                            FrameGraphStageFlags stages) {
      if (dst_sub >= sub_count || src_sub >= sub_count || dst_sub == src_sub) {
        return;
      }
      needs_signal[src_sub] = 1;
      for (ReqWait& rw : req_waits[dst_sub]) {
        if (rw.src_sub == src_sub && rw.src_queue == src_queue) {
          rw.dst_stages |= stages;
          return;
        }
      }
      req_waits[dst_sub].push_back(ReqWait{src_sub, src_queue, stages});
    };

    for (const FrameGraphBarrier& b : m_barriers) {
      if (b.qfot != FrameGraphQfotKind::Acquire) {
        continue;
      }
      const uint32_t src_sub = m_pass_submission[b.after.index];
      const uint32_t dst_sub = m_pass_submission[b.before.index];
      const FrameGraphResourceShape shape = m_resources[b.resource.index].shape;
      const FrameGraphFormat format = m_resources[b.resource.index].desc.format;
      const FrameGraphBarrierSync sync =
          deriveFrameGraphBarrierSync(b, shape, format);
      add_req_wait(dst_sub, src_sub, b.src_queue, sync.dst.stage);
    }

    for (const FrameGraphPassHandle& u_handle : m_live_passes) {
      const uint32_t u = u_handle.index;
      const uint32_t src_sub = m_pass_submission[u];
      const FrameGraphQueueKind q_src = effectivePassQueue(u_handle);
      for (uint32_t w : m_live_adj[u]) {
        const FrameGraphQueueKind q_dst =
            effectivePassQueue(FrameGraphPassHandle{w});
        if (q_src == q_dst) {
          continue;
        }
        const uint32_t dst_sub = m_pass_submission[w];
        FrameGraphStageFlags stages = FrameGraphStage::k_none;
        const Pass& pass_u = m_passes[u];
        const Pass& pass_w = m_passes[w];
        for (uint32_t aw = pass_w.first_access; aw != ~0u;
             aw = m_accesses[aw].next) {
          const AccessNode& access_w = m_accesses[aw];
          bool shared = false;
          for (uint32_t au = pass_u.first_access; au != ~0u;
               au = m_accesses[au].next) {
            if (m_accesses[au].resource.index == access_w.resource.index) {
              shared = true;
              break;
            }
          }
          if (!shared) {
            continue;
          }
          FrameGraphResourceState st{};
          st.undefined = false;
          st.access = access_w.kind;
          st.usage = access_w.usage;
          const Resource& res = m_resources[access_w.resource.index];
          const FrameGraphSyncState sync =
              deriveFrameGraphSyncState(st, res.shape, res.desc.format);
          stages |= sanitizeStagesForQueue(sync.stage, q_dst);
        }
        if (stages == FrameGraphStage::k_none) {
          stages = sanitizeStagesForQueue(
              q_dst == FrameGraphQueueKind::AsyncCompute
                  ? FrameGraphStage::k_compute_shader
                  : FrameGraphStage::k_top_of_pipe,
              q_dst);
        }
        add_req_wait(dst_sub, src_sub, q_src, stages);
      }
    }

    // Assign signal_value in strictly ascending submission order so per-queue
    // timeline values are guaranteed monotonic with submission_index (P0-1).
    uint64_t next_signal[2] = {0, 0};
    for (std::size_t s = 0; s < sub_count; ++s) {
      if (needs_signal[s] != 0) {
        const uint32_t sq = static_cast<uint32_t>(m_submissions[s].queue);
        m_submissions[s].signal_value = ++next_signal[sq];
      }
    }

    // Track maximum waited timeline value per individual stage bit so a lower
    // max_val wait cannot falsely mark a higher value covered for a new stage
    // (P0-2).
    static constexpr uint32_t k_stage_bit_count = 10u;
    uint64_t last_waited_by_stage[2][k_stage_bit_count]{};
    for (std::size_t sub_idx = 0; sub_idx < sub_count; ++sub_idx) {
      FrameGraphSubmission& sub = m_submissions[sub_idx];
      const uint32_t qi = static_cast<uint32_t>(sub.queue);
      const FrameGraphQueueKind other_q =
          sub.queue == FrameGraphQueueKind::Graphics
              ? FrameGraphQueueKind::AsyncCompute
              : FrameGraphQueueKind::Graphics;

      uint64_t max_val = 0;
      FrameGraphStageFlags union_stages = FrameGraphStage::k_none;
      for (const ReqWait& rw : req_waits[sub_idx]) {
        if (rw.src_queue != other_q) {
          continue;
        }
        const uint64_t sig = m_submissions[rw.src_sub].signal_value;
        if (sig > max_val) {
          max_val = sig;
        }
        union_stages |= rw.dst_stages;
      }

      if (max_val == 0) {
        continue;
      }
      bool already_covered = (union_stages != FrameGraphStage::k_none);
      for (uint32_t b = 0; b < k_stage_bit_count; ++b) {
        if ((union_stages & (1u << b)) != 0u &&
            last_waited_by_stage[qi][b] < max_val) {
          already_covered = false;
          break;
        }
      }
      if (already_covered) {
        continue;
      }
      sub.waits.push_back(
          FrameGraphSemaphoreWait{max_val, other_q, union_stages});
      for (uint32_t b = 0; b < k_stage_bit_count; ++b) {
        if ((union_stages & (1u << b)) != 0u &&
            max_val > last_waited_by_stage[qi][b]) {
          last_waited_by_stage[qi][b] = max_val;
        }
      }
    }
  }

  m_barriers_planned = true;
  return FrameGraphPlanBarriersResult{true, FrameGraphPlanBarriersReason::Ok};
}

FrameGraphExecuteResult FrameGraph::executePass(
    FrameGraphPassHandle pass, IFrameGraphRecorder& recorder) const {
  if (!m_compiled) {
    return FrameGraphExecuteResult{false, FrameGraphExecuteReason::NotCompiled};
  }
  if (!m_allocated) {
    return FrameGraphExecuteResult{false,
                                   FrameGraphExecuteReason::NotAllocated};
  }
  if (!m_barriers_planned) {
    return FrameGraphExecuteResult{false, FrameGraphExecuteReason::NotPlanned};
  }
  if (!passIndexOk(pass)) {
    return FrameGraphExecuteResult{false, FrameGraphExecuteReason::NotCompiled};
  }
  const Pass& target = m_passes[pass.index];
  if (target.execute) {
    target.execute(recorder);
  }
  return FrameGraphExecuteResult{true, FrameGraphExecuteReason::Ok};
}

bool FrameGraph::waveHasPreBarriers(uint32_t submission_index,
                                    uint32_t wave_index) const {
  if (!m_compiled || !m_barriers_planned ||
      submission_index >= m_submissions.size()) {
    return false;
  }
  const FrameGraphSubmission& sub = m_submissions[submission_index];
  if (wave_index >= sub.waves.size()) {
    return false;
  }
  for (const FrameGraphPassHandle pass : sub.waves[wave_index].passes) {
    if (pass.index >= m_pass_live_pos.size()) {
      continue;
    }
    const uint32_t pos = m_pass_live_pos[pass.index];
    if (pos >= m_pass_barrier_range.size()) {
      continue;
    }
    const auto range = m_pass_barrier_range[pos];
    for (uint32_t bi = range.first; bi < range.second; ++bi) {
      if (m_barriers[bi].qfot != FrameGraphQfotKind::Release) {
        return true;
      }
    }
  }
  return false;
}

void FrameGraph::emitWaveBarriers(uint32_t submission_index,
                                  uint32_t wave_index,
                                  IFrameGraphRecorder& recorder) const {
  if (!m_compiled || !m_barriers_planned ||
      submission_index >= m_submissions.size()) {
    return;
  }
  const FrameGraphSubmission& sub = m_submissions[submission_index];
  if (wave_index >= sub.waves.size()) {
    return;
  }
  for (const FrameGraphPassHandle pass : sub.waves[wave_index].passes) {
    if (pass.index >= m_pass_live_pos.size()) {
      continue;
    }
    const uint32_t pos = m_pass_live_pos[pass.index];
    if (pos >= m_pass_barrier_range.size()) {
      continue;
    }
    const auto range = m_pass_barrier_range[pos];
    for (uint32_t bi = range.first; bi < range.second; ++bi) {
      if (m_barriers[bi].qfot != FrameGraphQfotKind::Release) {
        recorder.pipelineBarrier(m_barriers[bi]);
      }
    }
  }
}

void FrameGraph::emitSubmissionReleaseBarriers(
    uint32_t submission_index, IFrameGraphRecorder& recorder) const {
  if (!m_compiled || !m_barriers_planned ||
      submission_index >= m_submissions.size()) {
    return;
  }
  for (const FrameGraphBarrier& rel :
       m_submissions[submission_index].release_barriers) {
    recorder.pipelineBarrier(rel);
  }
}

FrameGraphExecuteResult FrameGraph::executeSubmission(
    uint32_t submission_index, IFrameGraphRecorder& recorder) {
  if (!m_compiled) {
    return FrameGraphExecuteResult{false, FrameGraphExecuteReason::NotCompiled};
  }
  if (!m_allocated) {
    return FrameGraphExecuteResult{false,
                                   FrameGraphExecuteReason::NotAllocated};
  }
  if (!m_barriers_planned) {
    return FrameGraphExecuteResult{false, FrameGraphExecuteReason::NotPlanned};
  }
  if (submission_index >= m_submissions.size()) {
    return FrameGraphExecuteResult{false, FrameGraphExecuteReason::NotCompiled};
  }

  const FrameGraphSubmission sub = m_submissions[submission_index];
  const std::vector<FrameGraphBarrier> planned = m_barriers;
  std::vector<std::function<void(IFrameGraphRecorder&)>> callbacks;
  callbacks.reserve(sub.passes.size());
  for (const FrameGraphPassHandle& pass : sub.passes) {
    callbacks.push_back(m_passes[pass.index].execute);
  }

  recorder.beginSubmission(sub);
  for (std::size_t i = 0; i < sub.passes.size(); ++i) {
    const uint32_t pass_index = sub.passes[i].index;
    for (const FrameGraphBarrier& barrier : planned) {
      if (barrier.qfot != FrameGraphQfotKind::Release &&
          barrier.before.index == pass_index) {
        recorder.pipelineBarrier(barrier);
      }
    }
    if (callbacks[i]) {
      callbacks[i](recorder);
    }
  }
  for (const FrameGraphBarrier& rel : sub.release_barriers) {
    recorder.pipelineBarrier(rel);
  }
  recorder.endSubmission(sub);
  return FrameGraphExecuteResult{true, FrameGraphExecuteReason::Ok};
}

// Callbacks must not reenter GraphBuilder / compile / execute. Snapshot live
// order, barriers, and callbacks so a forbidden Setup mutation does not UAF;
// remaining Passes still record from that copy and execute still returns Ok.
FrameGraphExecuteResult FrameGraph::execute(IFrameGraphRecorder& recorder) {
  if (!m_compiled) {
    return FrameGraphExecuteResult{false, FrameGraphExecuteReason::NotCompiled};
  }
  if (!m_allocated) {
    return FrameGraphExecuteResult{false,
                                   FrameGraphExecuteReason::NotAllocated};
  }
  if (!m_barriers_planned) {
    return FrameGraphExecuteResult{false, FrameGraphExecuteReason::NotPlanned};
  }
  const std::size_t sub_count = m_submissions.size();
  for (std::size_t i = 0; i < sub_count; ++i) {
    const FrameGraphExecuteResult res =
        executeSubmission(static_cast<uint32_t>(i), recorder);
    if (!res.ok) {
      return res;
    }
  }
  return FrameGraphExecuteResult{true, FrameGraphExecuteReason::Ok};
}

FrameGraphSnapshot FrameGraph::snapshot() const {
  FrameGraphSnapshot snap{};
  snap.compiled = m_compiled;
  snap.barriers_planned = m_barriers_planned;
  snap.dedicated_async_compute = m_compile_options.dedicated_async_compute;
  snap.enable_parallel_waves = m_compile_options.enable_parallel_waves;

  snap.passes.reserve(m_passes.size());
  for (uint32_t i = 0; i < static_cast<uint32_t>(m_passes.size()); ++i) {
    const Pass& pass = m_passes[i];
    FrameGraphSnapshotPass sp{};
    sp.index = i;
    sp.name = pass.debug_name;
    sp.queue = pass.queue;
    sp.effective_queue = effectivePassQueue(FrameGraphPassHandle{i});
    sp.sink = pass.sink;
    sp.allow_parallel_record = pass.allow_parallel_record;
    if (m_compiled && i < m_pass_live_pos.size() &&
        m_pass_live_pos[i] != ~0u) {
      sp.live = true;
      sp.live_order = m_pass_live_pos[i];
      if (i < m_pass_submission.size()) {
        sp.submission_index = m_pass_submission[i];
      }
      if (i < m_pass_wave.size()) {
        sp.wave_index = m_pass_wave[i];
      }
    }
    snap.passes.push_back(std::move(sp));
  }

  snap.live_pass_order.reserve(m_live_passes.size());
  for (const FrameGraphPassHandle& handle : m_live_passes) {
    snap.live_pass_order.push_back(handle.index);
  }

  snap.resources.reserve(m_resources.size());
  for (uint32_t i = 0; i < static_cast<uint32_t>(m_resources.size()); ++i) {
    const Resource& res = m_resources[i];
    FrameGraphSnapshotResource sr{};
    sr.index = i;
    sr.name = res.debug_name;
    sr.kind = res.kind;
    sr.shape = res.shape;
    sr.desc = res.desc;
    sr.live = res.live;
    sr.lifetime = res.lifetime;
    sr.pool_slot = res.pool_slot;
    snap.resources.push_back(std::move(sr));
  }

  snap.transient_slots = m_transient_slots;
  if (m_compiled) {
    snap.submissions = m_submissions;
  }
  if (m_compiled && m_barriers_planned) {
    snap.barriers = m_barriers;
  }
  return snap;
}

std::string FrameGraph::exportDot() const {
  std::string out;
  out += "digraph FrameGraph {\n";
  out += "  rankdir=LR;\n";

  for (uint32_t i = 0; i < static_cast<uint32_t>(m_passes.size()); ++i) {
    const Pass& pass = m_passes[i];
    const bool live =
        m_compiled && i < m_pass_live_pos.size() && m_pass_live_pos[i] != ~0u;
    std::string label = escapeDotString(pass.debug_name);
    label += "\\n[";
    label += live ? "active" : "culled";
    label += " | ";
    label += frameGraphQueueKindName(pass.queue);
    if (pass.sink) {
      label += " | sink";
    }
    if (live) {
      label += " | order=";
      label += std::to_string(m_pass_live_pos[i]);
      if (m_compile_options.dedicated_async_compute &&
          i < m_pass_submission.size() && m_pass_submission[i] != ~0u) {
        label += " | sub=";
        label += std::to_string(m_pass_submission[i]);
      } else if (!m_compile_options.dedicated_async_compute &&
                 pass.queue != FrameGraphQueueKind::Graphics) {
        label += " | eff=Graphics";
      }
      if (m_compile_options.enable_parallel_waves &&
          i < m_pass_wave.size() && m_pass_wave[i] != ~0u) {
        label += " | wave=";
        label += std::to_string(m_pass_wave[i]);
      }
    }
    label += "]";

    out += "  p";
    out += std::to_string(i);
    if (live) {
      out += " [shape=box, style=\"filled\", fillcolor=\"#d9edf7\", label=\"";
    } else {
      out +=
          " [shape=box, style=\"dashed,filled\", fillcolor=\"#eeeeee\", "
          "label=\"";
    }
    out += label;
    out += "\"];\n";
  }

  for (uint32_t i = 0; i < static_cast<uint32_t>(m_resources.size()); ++i) {
    const Resource& res = m_resources[i];
    std::string label = escapeDotString(res.debug_name);
    label += "\\n[";
    label += res.kind == FrameGraphResourceKind::Transient ? "transient"
                                                           : "external";
    if (!res.live) {
      label += " | culled";
    } else if (res.kind == FrameGraphResourceKind::Transient &&
               res.pool_slot != k_invalid_pool_slot) {
      label += " | slot=";
      label += std::to_string(res.pool_slot);
    }
    label += " | ";
    if (res.shape == FrameGraphResourceShape::Buffer) {
      label += "Buffer ";
      label += std::to_string(res.desc.size);
      label += "B";
    } else {
      label += frameGraphFormatName(res.desc.format);
      label += " ";
      label += std::to_string(res.desc.width);
      label += "x";
      label += std::to_string(res.desc.height);
      if (res.desc.depth > 1) {
        label += "x";
        label += std::to_string(res.desc.depth);
      }
    }
    if (res.live) {
      label += " | life=";
      label += std::to_string(res.lifetime.first);
      label += "..";
      label += std::to_string(res.lifetime.last);
    }
    label += "]";

    out += "  r";
    out += std::to_string(i);
    if (!res.live) {
      out +=
          " [shape=ellipse, style=\"dashed,filled\", fillcolor=\"#eeeeee\", "
          "label=\"";
    } else if (res.kind == FrameGraphResourceKind::Transient) {
      out +=
          " [shape=ellipse, style=\"filled\", fillcolor=\"#dff0d8\", label=\"";
    } else {
      out +=
          " [shape=ellipse, style=\"filled\", fillcolor=\"#fcf8e3\", label=\"";
    }
    out += label;
    out += "\"];\n";
  }

  for (uint32_t i = 0; i < static_cast<uint32_t>(m_passes.size()); ++i) {
    const Pass& pass = m_passes[i];
    const bool live =
        m_compiled && i < m_pass_live_pos.size() && m_pass_live_pos[i] != ~0u;
    for (uint32_t a = pass.first_access; a != ~0u; a = m_accesses[a].next) {
      const AccessNode& access = m_accesses[a];
      if (!resourceIndexOk(access.resource)) {
        continue;
      }
      if (access.kind == FrameGraphAccessKind::Write) {
        out += "  p";
        out += std::to_string(i);
        out += " -> r";
        out += std::to_string(access.resource.index);
        out += " [label=\"write:";
        out += frameGraphUsageName(access.usage);
        out += "\", color=\"#c9302c\"";
      } else {
        out += "  r";
        out += std::to_string(access.resource.index);
        out += " -> p";
        out += std::to_string(i);
        out += " [label=\"read:";
        out += frameGraphUsageName(access.usage);
        out += "\", color=\"#286090\"";
      }
      if (!live) {
        out += ", style=dashed";
      }
      out += "];\n";
    }
  }

  if (m_compiled && m_compile_options.dedicated_async_compute) {
    for (const FrameGraphSubmission& sub : m_submissions) {
      if (sub.passes.empty()) {
        continue;
      }
      for (const FrameGraphSemaphoreWait& wait : sub.waits) {
        for (const FrameGraphSubmission& src : m_submissions) {
          if (src.queue == wait.source_queue &&
              src.signal_value == wait.timeline_value && !src.passes.empty()) {
            out += "  p";
            out += std::to_string(src.passes.back().index);
            out += " -> p";
            out += std::to_string(sub.passes.front().index);
            out += " [style=dashed, color=\"#6f42c1\", label=\"timeline:";
            out += frameGraphQueueKindName(wait.source_queue);
            out += "#";
            out += std::to_string(wait.timeline_value);
            out += " | qfot:";
            out += std::to_string(src.release_barriers.size());
            out += "\"];\n";
            break;
          }
        }
      }
    }
  }

  out += "}\n";
  return out;
}

std::string FrameGraph::exportJson() const {
  std::string out;
  out += "{\n";
  out += "  \"schema_version\": 1,\n";
  out += "  \"compiled\": ";
  out += m_compiled ? "true" : "false";
  out += ",\n";
  out += "  \"barriers_planned\": ";
  out += m_barriers_planned ? "true" : "false";
  out += ",\n";
  out += "  \"dedicated_async_compute\": ";
  out += m_compile_options.dedicated_async_compute ? "true" : "false";
  out += ",\n";
  out += "  \"enable_parallel_waves\": ";
  out += m_compile_options.enable_parallel_waves ? "true" : "false";
  out += ",\n";

  out += "  \"passes\": [";
  for (uint32_t i = 0; i < static_cast<uint32_t>(m_passes.size()); ++i) {
    const Pass& pass = m_passes[i];
    const bool live =
        m_compiled && i < m_pass_live_pos.size() && m_pass_live_pos[i] != ~0u;
    if (i > 0) {
      out += ",";
    }
    out += "\n    {\"index\":";
    out += std::to_string(i);
    out += ",\"name\":";
    appendJsonQuoted(out, pass.debug_name);
    out += ",\"queue\":";
    appendJsonQuoted(out, frameGraphQueueKindName(pass.queue));
    out += ",\"effective_queue\":";
    appendJsonQuoted(
        out, frameGraphQueueKindName(effectivePassQueue(FrameGraphPassHandle{i})));
    out += ",\"submission\":";
    if (live && i < m_pass_submission.size() && m_pass_submission[i] != ~0u) {
      out += std::to_string(m_pass_submission[i]);
    } else {
      out += "null";
    }
    out += ",\"sink\":";
    out += pass.sink ? "true" : "false";
    out += ",\"allow_parallel_record\":";
    out += pass.allow_parallel_record ? "true" : "false";
    out += ",\"live\":";
    out += live ? "true" : "false";
    out += ",\"culled\":";
    out += live ? "false" : "true";
    out += ",\"live_order\":";
    if (live) {
      out += std::to_string(m_pass_live_pos[i]);
    } else {
      out += "null";
    }
    out += ",\"wave\":";
    if (live && i < m_pass_wave.size() && m_pass_wave[i] != ~0u) {
      out += std::to_string(m_pass_wave[i]);
    } else {
      out += "null";
    }
    out += ",\"accesses\":[";
    bool first_access = true;
    for (uint32_t a = pass.first_access; a != ~0u; a = m_accesses[a].next) {
      const AccessNode& access = m_accesses[a];
      if (!first_access) {
        out.push_back(',');
      }
      first_access = false;
      out += "{\"resource\":";
      if (access.resource.valid()) {
        out += std::to_string(access.resource.index);
      } else {
        out += "null";
      }
      out += ",\"kind\":";
      appendJsonQuoted(out, frameGraphAccessKindName(access.kind));
      out += ",\"usage\":";
      appendJsonQuoted(out, frameGraphUsageName(access.usage));
      out.push_back('}');
    }
    out += "]}";
  }
  if (!m_passes.empty()) {
    out += "\n  ";
  }
  out += "],\n";

  out += "  \"live_passes\": [";
  for (std::size_t i = 0; i < m_live_passes.size(); ++i) {
    if (i > 0) {
      out += ", ";
    }
    out += std::to_string(m_live_passes[i].index);
  }
  out += "],\n";

  out += "  \"resources\": [";
  for (uint32_t i = 0; i < static_cast<uint32_t>(m_resources.size()); ++i) {
    const Resource& res = m_resources[i];
    if (i > 0) {
      out += ",";
    }
    out += "\n    {\"index\":";
    out += std::to_string(i);
    out += ",\"name\":";
    appendJsonQuoted(out, res.debug_name);
    out += ",\"kind\":";
    appendJsonQuoted(out, frameGraphResourceKindName(res.kind));
    out += ",\"shape\":";
    appendJsonQuoted(out, frameGraphResourceShapeName(res.shape));
    out += ",\"live\":";
    out += res.live ? "true" : "false";
    out += ",\"culled\":";
    out += res.live ? "false" : "true";
    out += ",\"lifetime\":";
    if (res.live) {
      out += "{\"first\":";
      out += std::to_string(res.lifetime.first);
      out += ",\"last\":";
      out += std::to_string(res.lifetime.last);
      out.push_back('}');
    } else {
      out += "null";
    }
    out += ",\"pool_slot\":";
    if (res.kind == FrameGraphResourceKind::Transient && res.live &&
        res.pool_slot != k_invalid_pool_slot) {
      out += std::to_string(res.pool_slot);
    } else {
      out += "null";
    }
    out += ",\"desc\":";
    appendJsonDesc(out, res.desc);
    out.push_back('}');
  }
  if (!m_resources.empty()) {
    out += "\n  ";
  }
  out += "],\n";

  out += "  \"transient_pool\": {\"slot_count\":";
  out += std::to_string(m_transient_slots.size());
  out += ",\"slots\":[";
  for (std::size_t i = 0; i < m_transient_slots.size(); ++i) {
    const FrameGraphTransientSlot& slot = m_transient_slots[i];
    if (i > 0) {
      out.push_back(',');
    }
    out += "\n    {\"slot_index\":";
    out += std::to_string(slot.slot_index);
    out += ",\"shape\":";
    appendJsonQuoted(out, frameGraphResourceShapeName(slot.shape));
    out += ",\"first_use\":";
    out += std::to_string(slot.first_use);
    out += ",\"last_use\":";
    out += std::to_string(slot.last_use);
    out += ",\"combined_usage_mask\":";
    out += std::to_string(slot.combined_usage_mask);
    out += ",\"resources\":[";
    for (std::size_t r = 0; r < slot.resources.size(); ++r) {
      if (r > 0) {
        out.push_back(',');
      }
      out += std::to_string(slot.resources[r].index);
    }
    out += "],\"desc\":";
    appendJsonDesc(out, slot.desc);
    out.push_back('}');
  }
  if (!m_transient_slots.empty()) {
    out += "\n  ";
  }
  out += "]},\n";

  const std::vector<FrameGraphBarrier>& active_barriers = barriers();
  out += "  \"barriers\": [";
  for (std::size_t i = 0; i < active_barriers.size(); ++i) {
    const FrameGraphBarrier& b = active_barriers[i];
    const FrameGraphResourceShape shape =
        resourceIndexOk(b.resource) ? m_resources[b.resource.index].shape
                                    : FrameGraphResourceShape::Texture;
    const FrameGraphFormat format =
        resourceIndexOk(b.resource) ? m_resources[b.resource.index].desc.format
                                    : FrameGraphFormat::Undefined;
    const FrameGraphBarrierSync sync =
        deriveFrameGraphBarrierSync(b, shape, format);
    if (i > 0) {
      out.push_back(',');
    }
    out += "\n    {\"resource\":";
    out += std::to_string(b.resource.index);
    out += ",\"aliasing\":";
    out += b.aliasing ? "true" : "false";
    out += ",\"after\":";
    if (b.after.valid()) {
      out += std::to_string(b.after.index);
    } else {
      out += "null";
    }
    out += ",\"before\":";
    out += std::to_string(b.before.index);
    out += ",\"qfot\":";
    appendJsonQuoted(out, frameGraphQfotKindName(b.qfot));
    out += ",\"src_queue\":";
    appendJsonQuoted(out, frameGraphQueueKindName(b.src_queue));
    out += ",\"dst_queue\":";
    appendJsonQuoted(out, frameGraphQueueKindName(b.dst_queue));
    out += ",\"from\":";
    appendJsonSyncState(out, b.from, sync.src);
    out += ",\"to\":";
    appendJsonSyncState(out, b.to, sync.dst);
    out.push_back('}');
  }
  if (!active_barriers.empty()) {
    out += "\n  ";
  }
  out += "],\n";
  out += "  \"submissions\": [";
  if (m_compiled) {
    for (std::size_t i = 0; i < m_submissions.size(); ++i) {
      const FrameGraphSubmission& sub = m_submissions[i];
      if (i > 0) {
        out.push_back(',');
      }
      out += "\n    {\"index\":";
      out += std::to_string(sub.submission_index);
      out += ",\"queue\":";
      appendJsonQuoted(out, frameGraphQueueKindName(sub.queue));
      out += ",\"signal_value\":";
      out += std::to_string(sub.signal_value);
      out += ",\"release_barrier_count\":";
      out += std::to_string(sub.release_barriers.size());
      out += ",\"passes\":[";
      for (std::size_t p = 0; p < sub.passes.size(); ++p) {
        if (p > 0) {
          out.push_back(',');
        }
        out += std::to_string(sub.passes[p].index);
      }
      out += "],\"waves\":[";
      for (std::size_t wi = 0; wi < sub.waves.size(); ++wi) {
        const FrameGraphWave& wave = sub.waves[wi];
        if (wi > 0) {
          out.push_back(',');
        }
        out += "{\"index\":";
        out += std::to_string(wave.wave_index);
        out += ",\"allow_parallel\":";
        out += wave.allow_parallel ? "true" : "false";
        out += ",\"passes\":[";
        for (std::size_t wp = 0; wp < wave.passes.size(); ++wp) {
          if (wp > 0) {
            out.push_back(',');
          }
          out += std::to_string(wave.passes[wp].index);
        }
        out += "]}";
      }
      out += "],\"waits\":[";
      for (std::size_t w = 0; w < sub.waits.size(); ++w) {
        const FrameGraphSemaphoreWait& wait = sub.waits[w];
        if (w > 0) {
          out.push_back(',');
        }
        out += "{\"timeline_value\":";
        out += std::to_string(wait.timeline_value);
        out += ",\"source_queue\":";
        appendJsonQuoted(out, frameGraphQueueKindName(wait.source_queue));
        out += ",\"dst_stages\":";
        appendJsonQuoted(out, frameGraphStageFlagsName(wait.dst_stages));
        out.push_back('}');
      }
      out += "]}";
    }
    if (!m_submissions.empty()) {
      out += "\n  ";
    }
  }
  out += "]\n";
  out += "}\n";
  return out;
}

}  // namespace Blunder
