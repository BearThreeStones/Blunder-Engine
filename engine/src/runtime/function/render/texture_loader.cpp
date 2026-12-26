#include "runtime/function/render/texture_loader.h"

#include <atomic>
#include <cctype>
#include <cstring>
#include <fstream>
#include <limits>
#include <vector>

#include <stb_dxt.h>
#include <stb_image.h>
#include <vulkan/vulkan.h>

#include "EASTL/unordered_map.h"
#include "EASTL/vector.h"

#include "runtime/core/base/macro.h"
#include "runtime/function/job/job_system.h"
#include "runtime/function/render/vulkan/vulkan_allocator.h"
#include "runtime/function/render/vulkan/vulkan_buffer.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"
#include "runtime/function/render/vulkan/vulkan_texture.h"
#include "runtime/resource/asset/texture2d_asset.h"

namespace Blunder {

namespace {

constexpr uint32_t k_cpu_pending = 0;
constexpr uint32_t k_cpu_done = 1;
constexpr uint32_t k_cpu_failed = 2;
constexpr VkDeviceSize k_staging_byte_cap = k_texture_staging_pool_cap_bytes;
constexpr VkDeviceSize k_min_staging_capacity = 64ull * 1024ull;

VkFormat toVkFormat(TextureBlockFormat fmt) {
  switch (fmt) {
    case TextureBlockFormat::Rgba8Srgb:
      return VK_FORMAT_R8G8B8A8_SRGB;
    case TextureBlockFormat::Bc1RgbUnorm:
      return VK_FORMAT_BC1_RGB_UNORM_BLOCK;
    case TextureBlockFormat::Bc1RgbSrgb:
      return VK_FORMAT_BC1_RGB_SRGB_BLOCK;
    case TextureBlockFormat::Bc3Unorm:
      return VK_FORMAT_BC3_UNORM_BLOCK;
    case TextureBlockFormat::Bc3Srgb:
      return VK_FORMAT_BC3_SRGB_BLOCK;
    case TextureBlockFormat::Rgba8Unorm:
    default:
      return VK_FORMAT_R8G8B8A8_UNORM;
  }
}

size_t expectedPayloadBytes(uint32_t width, uint32_t height,
                            TextureBlockFormat fmt) {
  if (fmt == TextureBlockFormat::Rgba8Unorm ||
      fmt == TextureBlockFormat::Rgba8Srgb) {
    return static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
  }
  const size_t bx = static_cast<size_t>(width) / 4u;
  const size_t by = static_cast<size_t>(height) / 4u;
  const size_t block_bytes = (fmt == TextureBlockFormat::Bc1RgbUnorm ||
                              fmt == TextureBlockFormat::Bc1RgbSrgb)
                                 ? 8u
                                 : 16u;
  return bx * by * block_bytes;
}

struct RequestRecord {
  eastl::string key;
  uint64_t request_generation{0};
  std::atomic<uint32_t> cpu_state{k_cpu_pending};
  std::filesystem::path absolute_path;
  std::vector<uint8_t> pixels;
  uint32_t width{0};
  uint32_t height{0};
  TextureBlockFormat format{TextureBlockFormat::Rgba8Unorm};
  bool allow_bc{false};
  bool is_srgb{false};
  bool skip_bc{false};
  bool gpu_submitted{false};
  eastl::unique_ptr<VulkanTexture> uploading;
  uint64_t timeline_value{0};
  VkCommandBuffer command_buffer{VK_NULL_HANDLE};
  uint32_t staging_index{UINT32_MAX};
  eastl::unique_ptr<VulkanBuffer> one_off_staging;
};

struct StagingSlot {
  eastl::unique_ptr<VulkanBuffer> buffer;
  VkDeviceSize capacity{0};
  bool in_use{false};
};

VkDeviceSize alignedStagingCapacity(VkDeviceSize size) {
  if (size < k_min_staging_capacity) {
    return k_min_staging_capacity;
  }
  return size;
}

}  // namespace

struct TextureLoaderImpl {
  JobSystem* job_system{nullptr};
  VulkanContext* context{nullptr};
  VulkanAllocator* allocator{nullptr};
  uint64_t generation{1};
  bool accepting{true};
  uint32_t submitted_job_count{0};
  uint32_t gpu_enqueue_count{0};
  bool residency_changed{false};
  bool bc_compression_enabled{false};
  VkDeviceSize outstanding_staging_bytes{0};
  eastl::unordered_map<eastl::string, eastl::unique_ptr<RequestRecord>> requests;
  eastl::vector<StagingSlot> staging;
};

namespace {

void decodeJob(void* job_data) {
  RequestRecord* record = static_cast<RequestRecord*>(job_data);
  try {
    std::ifstream stream(record->absolute_path,
                         std::ios::binary | std::ios::ate);
    if (!stream.is_open()) {
      record->cpu_state.store(k_cpu_failed, std::memory_order_release);
      return;
    }
    const std::streamsize size = stream.tellg();
    if (size <= 0) {
      record->cpu_state.store(k_cpu_failed, std::memory_order_release);
      return;
    }
    stream.seekg(0, std::ios::beg);
    std::vector<uint8_t> file_bytes(static_cast<size_t>(size));
    if (!stream.read(reinterpret_cast<char*>(file_bytes.data()), size)) {
      record->cpu_state.store(k_cpu_failed, std::memory_order_release);
      return;
    }
    if (file_bytes.size() >
        static_cast<size_t>(std::numeric_limits<int>::max())) {
      record->cpu_state.store(k_cpu_failed, std::memory_order_release);
      return;
    }

    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_uc* decoded = stbi_load_from_memory(
        file_bytes.data(), static_cast<int>(file_bytes.size()), &width, &height,
        &channels, STBI_rgb_alpha);
    if (decoded == nullptr || width <= 0 || height <= 0) {
      if (decoded != nullptr) {
        stbi_image_free(decoded);
      }
      record->cpu_state.store(k_cpu_failed, std::memory_order_release);
      return;
    }

    const uint32_t w = static_cast<uint32_t>(width);
    const uint32_t h = static_cast<uint32_t>(height);
    if (record->allow_bc && !record->skip_bc &&
        compressRgbaToBc(decoded, w, h, record->is_srgb, /*skip_bc=*/false,
                         record->pixels, record->format)) {
      // Compressed directly into BC1/BC3 blocks.
    } else {
      const size_t pixel_bytes =
          static_cast<size_t>(w) * static_cast<size_t>(h) * 4u;
      record->pixels.resize(pixel_bytes);
      std::memcpy(record->pixels.data(), decoded, pixel_bytes);
      record->format = record->is_srgb ? TextureBlockFormat::Rgba8Srgb
                                       : TextureBlockFormat::Rgba8Unorm;
    }
    stbi_image_free(decoded);
    record->width = w;
    record->height = h;
    record->cpu_state.store(k_cpu_done, std::memory_order_release);
  } catch (...) {
    record->pixels.clear();
    record->width = 0;
    record->height = 0;
    record->cpu_state.store(k_cpu_failed, std::memory_order_release);
  }
}

int32_t findReusableStagingSlot(const TextureLoaderImpl& impl,
                                VkDeviceSize byte_size) {
  for (uint32_t i = 0; i < impl.staging.size(); ++i) {
    const StagingSlot& slot = impl.staging[i];
    if (!slot.in_use && slot.buffer && slot.capacity >= byte_size) {
      return static_cast<int32_t>(i);
    }
  }
  return -1;
}

int32_t rentStaging(TextureLoaderImpl& impl, VkDeviceSize byte_size) {
  const int32_t free_index = findReusableStagingSlot(impl, byte_size);
  if (free_index >= 0) {
    StagingSlot& slot = impl.staging[static_cast<uint32_t>(free_index)];
    slot.in_use = true;
    impl.outstanding_staging_bytes += slot.capacity;
    return free_index;
  }
  const VkDeviceSize capacity = alignedStagingCapacity(byte_size);
  if (capacity > k_staging_byte_cap ||
      impl.outstanding_staging_bytes > k_staging_byte_cap - capacity) {
    return -1;
  }
  StagingSlot slot{};
  slot.buffer = eastl::make_unique<VulkanBuffer>();
  slot.buffer->create(impl.allocator, capacity, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                      VMA_MEMORY_USAGE_CPU_TO_GPU);
  slot.capacity = capacity;
  slot.in_use = true;
  impl.outstanding_staging_bytes += capacity;
  impl.staging.push_back(eastl::move(slot));
  return static_cast<int32_t>(impl.staging.size() - 1);
}

void returnStaging(TextureLoaderImpl& impl, uint32_t index) {
  if (index >= impl.staging.size()) {
    return;
  }
  StagingSlot& slot = impl.staging[index];
  if (!slot.in_use) {
    return;
  }
  slot.in_use = false;
  if (impl.outstanding_staging_bytes >= slot.capacity) {
    impl.outstanding_staging_bytes -= slot.capacity;
  } else {
    impl.outstanding_staging_bytes = 0;
  }
}

void recycleGpu(TextureLoaderImpl& impl, RequestRecord& record) {
  if (impl.context == nullptr) {
    return;
  }
  if (record.command_buffer != VK_NULL_HANDLE) {
    impl.context->freeImmediateCommandBuffer(record.command_buffer);
    record.command_buffer = VK_NULL_HANDLE;
  }
  record.timeline_value = 0;
  if (record.staging_index != UINT32_MAX) {
    returnStaging(impl, record.staging_index);
    record.staging_index = UINT32_MAX;
  }
  if (record.one_off_staging) {
    record.one_off_staging->destroy();
    record.one_off_staging.reset();
  }
}

void dropCpuPayload(RequestRecord& record) {
  record.pixels.clear();
  record.pixels.shrink_to_fit();
  record.width = 0;
  record.height = 0;
}

void finishRecord(TextureLoaderImpl& impl, const eastl::string& key) {
  auto it = impl.requests.find(key);
  if (it == impl.requests.end()) {
    return;
  }
  if (impl.context != nullptr) {
    impl.context->setAsyncTextureUploadPending(key, false);
  }
  impl.requests.erase(it);
}

void releaseIdleStaging(TextureLoaderImpl& impl) {
  if (!impl.requests.empty() || impl.outstanding_staging_bytes != 0u ||
      impl.staging.empty()) {
    return;
  }
  for (StagingSlot& slot : impl.staging) {
    if (slot.in_use) {
      return;
    }
  }
  for (StagingSlot& slot : impl.staging) {
    if (slot.buffer) {
      slot.buffer->destroy();
      slot.buffer.reset();
    }
  }
  impl.staging.clear();
}

void enqueueGpu(TextureLoaderImpl& impl, RequestRecord& record) {
  if (impl.context == nullptr || impl.allocator == nullptr) {
    dropCpuPayload(record);
    finishRecord(impl, record.key);
    return;
  }
  if (record.request_generation != impl.generation) {
    dropCpuPayload(record);
    finishRecord(impl, record.key);
    return;
  }

  if (record.pixels.empty() || record.width == 0 || record.height == 0) {
    dropCpuPayload(record);
    finishRecord(impl, record.key);
    return;
  }

  const size_t expected_bytes =
      expectedPayloadBytes(record.width, record.height, record.format);
  if (record.pixels.size() != expected_bytes) {
    LOG_ERROR("[TextureLoader] pixel byte size {} != expected {} ({}x{} fmt={})",
              record.pixels.size(), expected_bytes, record.width, record.height,
              static_cast<int>(record.format));
    dropCpuPayload(record);
    finishRecord(impl, record.key);
    return;
  }

  const VkDeviceSize byte_size =
      static_cast<VkDeviceSize>(record.pixels.size());
  const bool has_free_slot =
      byte_size <= k_staging_byte_cap &&
      findReusableStagingSlot(impl, byte_size) >= 0;
  const TextureStagingRoute route = planTextureStagingRoute(
      static_cast<uint64_t>(byte_size),
      static_cast<uint64_t>(impl.outstanding_staging_bytes),
      static_cast<uint64_t>(k_staging_byte_cap), has_free_slot);
  if (route == TextureStagingRoute::Defer) {
    return;
  }

  VulkanBuffer* staging_buffer = nullptr;
  uint32_t staging_index = UINT32_MAX;
  eastl::unique_ptr<VulkanBuffer> one_off_staging;
  if (route == TextureStagingRoute::OneOff) {
    LOG_INFO(
        "[TextureLoader] allocating one-off staging {} bytes (pool cap {}) for {}",
        static_cast<uint64_t>(byte_size),
        static_cast<uint64_t>(k_staging_byte_cap), record.key.c_str());
    one_off_staging = eastl::make_unique<VulkanBuffer>();
    one_off_staging->create(impl.allocator, byte_size,
                            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                            VMA_MEMORY_USAGE_CPU_TO_GPU);
    if (one_off_staging->getBuffer() == VK_NULL_HANDLE) {
      LOG_ERROR("[TextureLoader] one-off staging allocation failed ({} bytes) for {}",
                static_cast<uint64_t>(byte_size), record.key.c_str());
      one_off_staging.reset();
      dropCpuPayload(record);
      finishRecord(impl, record.key);
      return;
    }
    staging_buffer = one_off_staging.get();
  } else {
    const int32_t rented = rentStaging(impl, byte_size);
    if (rented < 0) {
      return;
    }
    staging_index = static_cast<uint32_t>(rented);
    staging_buffer = impl.staging[staging_index].buffer.get();
  }

  staging_buffer->upload(record.pixels.data(), byte_size);

  auto texture = eastl::make_unique<VulkanTexture>();
  texture->createEmpty(impl.context, impl.allocator, record.width,
                       record.height, toVkFormat(record.format));

  VkCommandBuffer command_buffer = impl.context->beginImmediateCommands();
  texture->image().recordCopyFromBuffer(command_buffer,
                                        staging_buffer->getBuffer(),
                                        record.width, record.height);
  record.timeline_value =
      impl.context->submitImmediateCommandsNoWait(command_buffer);

  record.uploading = eastl::move(texture);
  record.command_buffer = command_buffer;
  record.staging_index = staging_index;
  record.one_off_staging = eastl::move(one_off_staging);
  record.gpu_submitted = true;
  ++impl.gpu_enqueue_count;
  dropCpuPayload(record);
}

void completeGpu(TextureLoaderImpl& impl, RequestRecord& record) {
  const bool stale = record.request_generation != impl.generation;
  const eastl::string key = record.key;
  eastl::unique_ptr<VulkanTexture> texture = eastl::move(record.uploading);
  recycleGpu(impl, record);

  if (!stale && texture && impl.context != nullptr) {
    VulkanTexture* resident = texture.get();
    impl.context->adoptUploadedTexture(key, eastl::move(texture));
    impl.context->bindlessTextureTable().acquire(resident);
    impl.residency_changed = true;
    const bool verify =
        impl.context->findUploadedTexture(key) == resident;
    LOG_INFO("[TextureLoader] resident {} enqueue_total={} verify_find={}",
             key.c_str(), impl.gpu_enqueue_count, verify ? 1 : 0);
  } else if (texture) {
    texture->destroy();
    texture.reset();
  }

  finishRecord(impl, key);
}

void abandonGpu(TextureLoaderImpl& impl, RequestRecord& record) {
  record.uploading.reset();
  recycleGpu(impl, record);
  dropCpuPayload(record);
  finishRecord(impl, record.key);
}

void pollFences(TextureLoaderImpl& impl) {
  if (impl.context == nullptr) {
    return;
  }
  eastl::vector<eastl::string> completed;
  for (auto& [key, record] : impl.requests) {
    if (!record || !record->gpu_submitted || record->timeline_value == 0 ||
        impl.context->sync() == nullptr) {
      continue;
    }
    if (!impl.context->sync()->valueReached(record->timeline_value)) {
      continue;
    }
    completed.push_back(key);
  }
  for (const eastl::string& key : completed) {
    auto it = impl.requests.find(key);
    if (it != impl.requests.end() && it->second) {
      completeGpu(impl, *it->second);
    }
  }
  releaseIdleStaging(impl);
}

void pollCpu(TextureLoaderImpl& impl) {
  eastl::vector<eastl::string> ready;
  eastl::vector<eastl::string> drop;
  for (auto& [key, record] : impl.requests) {
    if (!record || record->gpu_submitted) {
      continue;
    }
    const uint32_t state = record->cpu_state.load(std::memory_order_acquire);
    if (state == k_cpu_pending) {
      continue;
    }
    if (state == k_cpu_failed || record->request_generation != impl.generation) {
      if (state == k_cpu_failed) {
        LOG_ERROR("[TextureLoader] CPU decode failed for {}", key.c_str());
      }
      drop.push_back(key);
      continue;
    }
    ready.push_back(key);
  }
  for (const eastl::string& key : drop) {
    auto it = impl.requests.find(key);
    if (it != impl.requests.end() && it->second) {
      dropCpuPayload(*it->second);
    }
    finishRecord(impl, key);
  }
  for (const eastl::string& key : ready) {
    auto it = impl.requests.find(key);
    if (it != impl.requests.end() && it->second) {
      enqueueGpu(impl, *it->second);
    }
  }
}

RequestRecord* beginRequest(TextureLoaderImpl& impl, const eastl::string& key) {
  if (!impl.accepting || key.empty()) {
    return nullptr;
  }
  if (impl.context != nullptr && impl.context->findUploadedTexture(key) != nullptr) {
    return nullptr;
  }
  auto it = impl.requests.find(key);
  if (it != impl.requests.end() && it->second) {
    it->second->request_generation = impl.generation;
    return nullptr;
  }
  auto record = eastl::make_unique<RequestRecord>();
  record->key = key;
  record->request_generation = impl.generation;
  record->allow_bc = impl.bc_compression_enabled;
  record->skip_bc = isLikelyNormalMapPath(key);
  RequestRecord* raw = record.get();
  impl.requests[key] = eastl::move(record);
  if (impl.context != nullptr) {
    impl.context->setAsyncTextureUploadPending(key, true);
  }
  return raw;
}

}  // namespace

TextureStagingRoute planTextureStagingRoute(uint64_t byte_size,
                                            uint64_t outstanding_pool_bytes,
                                            uint64_t pool_cap_bytes,
                                            bool has_reusable_free_slot) {
  if (byte_size > pool_cap_bytes) {
    return TextureStagingRoute::OneOff;
  }
  if (has_reusable_free_slot) {
    return TextureStagingRoute::Pool;
  }
  const uint64_t aligned =
      byte_size < k_min_staging_capacity ? k_min_staging_capacity : byte_size;
  if (aligned > pool_cap_bytes ||
      outstanding_pool_bytes > pool_cap_bytes - aligned) {
    return TextureStagingRoute::Defer;
  }
  return TextureStagingRoute::Pool;
}

bool isLikelyNormalMapPath(const eastl::string& key) {
  if (key.empty()) {
    return false;
  }
  eastl::string lower;
  lower.resize(key.size());
  for (size_t i = 0; i < key.size(); ++i) {
    lower[i] = static_cast<char>(
        std::tolower(static_cast<unsigned char>(key[i])));
  }
  const size_t dot = lower.rfind('.');
  const eastl::string stem_path =
      dot == eastl::string::npos ? lower : lower.substr(0, dot);
  const size_t slash = stem_path.find_last_of("/\\");
  const eastl::string base =
      slash == eastl::string::npos ? stem_path : stem_path.substr(slash + 1);
  auto ends_with = [&](const char* suffix) {
    const size_t len = std::strlen(suffix);
    return base.size() >= len &&
           base.compare(base.size() - len, len, suffix) == 0;
  };
  return base == "normal" || ends_with("_normal") || ends_with("-normal") ||
         ends_with("_normal_dx") || ends_with("-normal-dx") ||
         ends_with("_normal_gl") || ends_with("-normal-gl") ||
         ends_with("_normalmap") || ends_with("-normalmap") ||
         ends_with("_norm") || ends_with("-norm") || ends_with("_nrm") ||
         ends_with("-nrm") || ends_with("_n");
}

bool compressRgbaToBc(const uint8_t* rgba, uint32_t width, uint32_t height,
                      bool srgb, bool skip_bc, std::vector<uint8_t>& out_bytes,
                      TextureBlockFormat& out_format) {
  out_format =
      srgb ? TextureBlockFormat::Rgba8Srgb : TextureBlockFormat::Rgba8Unorm;
  if (rgba == nullptr || skip_bc || width < 4u || height < 4u ||
      (width % 4u) != 0u || (height % 4u) != 0u) {
    return false;
  }
  const size_t pixel_count =
      static_cast<size_t>(width) * static_cast<size_t>(height);
  bool has_alpha = false;
  for (size_t i = 0; i < pixel_count; ++i) {
    if (rgba[i * 4u + 3u] < 255u) {
      has_alpha = true;
      break;
    }
  }
  const uint32_t blocks_x = width / 4u;
  const uint32_t blocks_y = height / 4u;
  const size_t block_bytes = has_alpha ? 16u : 8u;
  out_bytes.resize(static_cast<size_t>(blocks_x) *
                   static_cast<size_t>(blocks_y) * block_bytes);
  unsigned char block_rgba[4 * 4 * 4];
  const size_t row_stride = static_cast<size_t>(width) * 4u;
  for (uint32_t by = 0; by < blocks_y; ++by) {
    for (uint32_t bx = 0; bx < blocks_x; ++bx) {
      for (uint32_t py = 0; py < 4u; ++py) {
        const size_t src_off =
            (static_cast<size_t>(by) * 4u + py) * row_stride +
            static_cast<size_t>(bx) * 16u;
        std::memcpy(block_rgba + py * 16u, rgba + src_off, 16u);
      }
      unsigned char* dst =
          out_bytes.data() +
          (static_cast<size_t>(by) * blocks_x + bx) * block_bytes;
      stb_compress_dxt_block(dst, block_rgba, has_alpha ? 1 : 0,
                             STB_DXT_HIGHQUAL);
    }
  }
  if (has_alpha) {
    out_format =
        srgb ? TextureBlockFormat::Bc3Srgb : TextureBlockFormat::Bc3Unorm;
  } else {
    out_format =
        srgb ? TextureBlockFormat::Bc1RgbSrgb : TextureBlockFormat::Bc1RgbUnorm;
  }
  return true;
}

TextureLoader::TextureLoader() = default;

TextureLoader::~TextureLoader() { shutdown(); }

void TextureLoader::initialize(const InitInfo& info) {
  shutdown();
  m_impl = eastl::make_unique<TextureLoaderImpl>();
  m_impl->job_system = info.job_system;
  if (info.context != nullptr && info.allocator != nullptr &&
      info.context->getDevice() != VK_NULL_HANDLE) {
    m_impl->context = info.context;
    m_impl->allocator = info.allocator;
    m_impl->bc_compression_enabled =
        info.context->textureCompressionBCEnabled();
  }
  m_impl->accepting = true;
}

void TextureLoader::shutdown() {
  if (!m_impl) {
    return;
  }
  stopAndWaitCpu();
  for (auto& [key, record] : m_impl->requests) {
    if (!record) {
      continue;
    }
    if (m_impl->context != nullptr) {
      m_impl->context->setAsyncTextureUploadPending(record->key, false);
      if (record->command_buffer != VK_NULL_HANDLE) {
        m_impl->context->freeImmediateCommandBuffer(record->command_buffer);
        record->command_buffer = VK_NULL_HANDLE;
      }
      record->timeline_value = 0;
    }
    if (record->one_off_staging) {
      record->one_off_staging->destroy();
      record->one_off_staging.reset();
    }
    record->uploading.reset();
    record->pixels.clear();
  }
  m_impl->requests.clear();
  for (StagingSlot& slot : m_impl->staging) {
    if (slot.buffer) {
      slot.buffer->destroy();
      slot.buffer.reset();
    }
  }
  m_impl->staging.clear();
  m_impl->outstanding_staging_bytes = 0;
  m_impl.reset();
}

void TextureLoader::stopAndWaitCpu() {
  if (!m_impl) {
    return;
  }
  m_impl->accepting = false;
  if (m_impl->job_system != nullptr && m_impl->job_system->isInitialized()) {
    m_impl->job_system->wait();
  }
}

void TextureLoader::dropScene() {
  if (!m_impl) {
    return;
  }
  ++m_impl->generation;
}

uint32_t TextureLoader::submittedJobCount() const {
  return m_impl ? m_impl->submitted_job_count : 0;
}

uint32_t TextureLoader::gpuEnqueueCount() const {
  return m_impl ? m_impl->gpu_enqueue_count : 0;
}

uint32_t TextureLoader::inFlightCount() const {
  return m_impl ? static_cast<uint32_t>(m_impl->requests.size()) : 0;
}

size_t TextureLoader::stagingCapacityBytes() const {
  if (!m_impl) {
    return 0;
  }
  size_t total = 0;
  for (const StagingSlot& slot : m_impl->staging) {
    total += static_cast<size_t>(slot.capacity);
  }
  return total;
}

size_t TextureLoader::stagingSlotCount() const {
  return m_impl ? m_impl->staging.size() : 0;
}

size_t TextureLoader::decodedByteSize(const eastl::string& key) const {
  if (!m_impl) {
    return 0;
  }
  auto it = m_impl->requests.find(key);
  if (it == m_impl->requests.end() || !it->second) {
    return 0;
  }
  const RequestRecord& record = *it->second;
  if (record.cpu_state.load(std::memory_order_acquire) != k_cpu_done) {
    return 0;
  }
  return record.pixels.size();
}

uint64_t TextureLoader::generation() const {
  return m_impl ? m_impl->generation : 0;
}

bool TextureLoader::isGpuEnabled() const {
  return m_impl != nullptr && m_impl->context != nullptr &&
         m_impl->allocator != nullptr;
}

void TextureLoader::tick() {
  if (!m_impl) {
    return;
  }
  pollFences(*m_impl);
  pollCpu(*m_impl);
}

bool TextureLoader::consumeResidencyChanged() {
  if (!m_impl) {
    return false;
  }
  const bool changed = m_impl->residency_changed;
  m_impl->residency_changed = false;
  return changed;
}

VulkanTexture* TextureLoader::request(const Texture2DAsset* asset) {
  if (!m_impl || asset == nullptr) {
    return nullptr;
  }
  const eastl::string key = gpuTextureCacheKey(*asset);
  if (m_impl->context != nullptr) {
    if (VulkanTexture* resident = m_impl->context->findUploadedTexture(key)) {
      return resident;
    }
  }
  RequestRecord* record = beginRequest(*m_impl, key);
  if (record == nullptr) {
    if (m_impl->context != nullptr) {
      return m_impl->context->findUploadedTexture(key);
    }
    return nullptr;
  }

  if (asset->getPixelData() != nullptr && asset->getPixelByteSize() > 0 &&
      asset->getWidth() > 0 && asset->getHeight() > 0) {
    record->width = asset->getWidth();
    record->height = asset->getHeight();
    record->is_srgb = asset->isSrgb();
    if (asset->isNormalMap()) {
      record->skip_bc = true;
    }
    record->format = record->is_srgb ? TextureBlockFormat::Rgba8Srgb
                                     : TextureBlockFormat::Rgba8Unorm;
    record->pixels.assign(asset->getPixelData(),
                          asset->getPixelData() + asset->getPixelByteSize());
    record->cpu_state.store(k_cpu_done, std::memory_order_release);
    return nullptr;
  }

  record->is_srgb = asset->isSrgb();
  if (asset->isNormalMap()) {
    record->skip_bc = true;
  }

  if (asset->getAbsolutePath().empty() || m_impl->job_system == nullptr ||
      !m_impl->job_system->isInitialized()) {
    LOG_ERROR(
        "[TextureLoader] cannot decode {}: absolute_path empty={} job_system={}",
        key.c_str(), asset->getAbsolutePath().empty() ? 1 : 0,
        m_impl->job_system != nullptr && m_impl->job_system->isInitialized()
            ? 1
            : 0);
    record->cpu_state.store(k_cpu_failed, std::memory_order_release);
    return nullptr;
  }
  record->absolute_path = asset->getAbsolutePath();
  ++m_impl->submitted_job_count;
  if (m_impl->submitted_job_count <= 8u ||
      (m_impl->submitted_job_count % 64u) == 0u) {
    LOG_INFO("[TextureLoader] request #{} key={} path={}",
             m_impl->submitted_job_count, key.c_str(),
             record->absolute_path.generic_string());
  }
  m_impl->job_system->submit(&decodeJob, record);
  return nullptr;
}

void TextureLoader::requestFile(const eastl::string& key,
                                const std::filesystem::path& absolute_path) {
  if (!m_impl) {
    return;
  }
  RequestRecord* record = beginRequest(*m_impl, key);
  if (record == nullptr) {
    return;
  }
  if (absolute_path.empty() || m_impl->job_system == nullptr ||
      !m_impl->job_system->isInitialized()) {
    record->cpu_state.store(k_cpu_failed, std::memory_order_release);
    return;
  }
  record->absolute_path = absolute_path;
  ++m_impl->submitted_job_count;
  m_impl->job_system->submit(&decodeJob, record);
}

}  // namespace Blunder
