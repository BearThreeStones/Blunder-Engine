#pragma once

#include "runtime/core/base/core_export.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

#include "EASTL/string.h"
#include "EASTL/unique_ptr.h"

namespace Blunder {

class JobSystem;
class Texture2DAsset;
class VulkanAllocator;
class VulkanContext;
class VulkanTexture;

struct TextureLoaderImpl;

enum class TextureBlockFormat : uint8_t {
  Rgba8Unorm = 0,
  Rgba8Srgb = 1,
  Bc1RgbUnorm = 2,
  Bc1RgbSrgb = 3,
  Bc3Unorm = 4,
  Bc3Srgb = 5,
};

enum class TextureStagingRoute : uint8_t {
  Pool = 0,
  OneOff = 1,
  Defer = 2,
};

inline constexpr uint64_t k_texture_staging_pool_cap_bytes =
    64ull * 1024ull * 1024ull;

/// Decide whether an upload uses the reusable staging pool, allocates a
/// one-off staging buffer (for payloads larger than the pool cap), or waits
/// for in-flight pooled uploads to drain.
BLUNDER_CORE_API TextureStagingRoute planTextureStagingRoute(uint64_t byte_size,
                                            uint64_t outstanding_pool_bytes,
                                            uint64_t pool_cap_bytes,
                                            bool has_reusable_free_slot);

/// Returns true for common normal-map filename suffixes so tangent-space normal
/// maps stay uncompressed RGBA8 instead of suffering 5:6:5 BC1/BC3 quantization.
BLUNDER_CORE_API bool isLikelyNormalMapPath(const eastl::string& key);

/// Compress an RGBA8 image into BC1 (opaque) or BC3 (alpha) blocks using stb_dxt.
/// Falls back cleanly (returns false, leaves `out_format` as Rgba8*) when
/// dimensions are <4 or not multiples of 4, or when `skip_bc` is true.
BLUNDER_CORE_API bool compressRgbaToBc(const uint8_t* rgba, uint32_t width, uint32_t height,
                      bool srgb, bool skip_bc, std::vector<uint8_t>& out_bytes,
                      TextureBlockFormat& out_format);

/// Render-owned color material texture residency. CPU file+decode is Jobs.
/// GPU copies use a staging pool and timeline poll. Draws keep Bindless fallback
/// until the copy value is reached. Not AssetManager.
class BLUNDER_CORE_API TextureLoader final {
 public:
  struct InitInfo {
    JobSystem* job_system{nullptr};
    VulkanContext* context{nullptr};
    VulkanAllocator* allocator{nullptr};
  };

  TextureLoader();
  ~TextureLoader();

  TextureLoader(const TextureLoader&) = delete;
  TextureLoader& operator=(const TextureLoader&) = delete;

  void initialize(const InitInfo& info);
  void shutdown();

  /// Poll Job data and GPU timeline values. Does not JobSystem::wait().
  void tick();

  /// True if a copy timeline value adopted a resident image since the last consume.
  bool consumeResidencyChanged();

  /// Scene drop / replace: in-flight completions with a stale generation do
  /// not write Bindless slots or keep dropped GPU images.
  void dropScene();

  /// Stop new work, wait remaining CPU Jobs. GPU objects stay until shutdown
  /// after device idle.
  void stopAndWaitCpu();

  VulkanTexture* request(const Texture2DAsset* asset);
  void requestFile(const eastl::string& key,
                   const std::filesystem::path& absolute_path);

  uint32_t submittedJobCount() const;
  uint32_t gpuEnqueueCount() const;
  uint32_t inFlightCount() const;
  size_t stagingCapacityBytes() const;
  size_t stagingSlotCount() const;
  size_t decodedByteSize(const eastl::string& key) const;
  uint64_t generation() const;
  bool isGpuEnabled() const;

 private:
  eastl::unique_ptr<TextureLoaderImpl> m_impl;
};

}  // namespace Blunder
