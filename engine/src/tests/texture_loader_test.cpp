#include "runtime/function/job/job_system.h"
#include "runtime/function/render/texture_loader.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <vector>

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/resource/asset/asset.h"
#include "runtime/resource/asset/texture2d_asset.h"

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

bool writeBmp1x1(const std::filesystem::path& path) {
  unsigned char bmp[58]{};
  bmp[0] = 'B';
  bmp[1] = 'M';
  const uint32_t file_size = 58;
  std::memcpy(bmp + 2, &file_size, 4);
  const uint32_t pixel_offset = 54;
  std::memcpy(bmp + 10, &pixel_offset, 4);
  const uint32_t dib_size = 40;
  std::memcpy(bmp + 14, &dib_size, 4);
  const int32_t width = 1;
  const int32_t height = 1;
  std::memcpy(bmp + 18, &width, 4);
  std::memcpy(bmp + 22, &height, 4);
  const uint16_t planes = 1;
  const uint16_t bits = 24;
  std::memcpy(bmp + 26, &planes, 2);
  std::memcpy(bmp + 28, &bits, 2);
  bmp[54] = 0;
  bmp[55] = 0;
  bmp[56] = 255;
  bmp[57] = 0;

  std::ofstream out(path, std::ios::binary);
  if (!out.is_open()) {
    return false;
  }
  out.write(reinterpret_cast<const char*>(bmp), sizeof(bmp));
  return static_cast<bool>(out);
}

}  // namespace

int main() {
  using namespace Blunder;

  const std::filesystem::path bmp_path =
      std::filesystem::temp_directory_path() / "blunder_texture_loader_test.bmp";
  expect_true("write fixture bmp", writeBmp1x1(bmp_path));

  JobSystem jobs;
  jobs.initialize();

  {
    TextureLoader loader;
    TextureLoader::InitInfo info;
    info.job_system = &jobs;
    loader.initialize(info);
    expect_true("cpu-only loader skips GPU", !loader.isGpuEnabled());

    const eastl::string path_a("assets/Textures/coalesce.bmp");
    loader.requestFile(path_a, bmp_path);
    loader.requestFile(path_a, bmp_path);
    expect_true("duplicate path submits one Job",
                loader.submittedJobCount() == 1u);
    expect_true("one in-flight record", loader.inFlightCount() == 1u);

    jobs.wait();
    expect_true("Job decode wrote pixels",
                loader.decodedByteSize(path_a) == 4u);

    loader.tick();
    expect_true("headless tick does not enqueue GPU",
                loader.gpuEnqueueCount() == 0u);
    expect_true("cpu buffer dropped without device",
                loader.decodedByteSize(path_a) == 0u);
    expect_true("record cleared after cpu-only complete",
                loader.inFlightCount() == 0u);
    loader.shutdown();
  }

  {
    TextureLoader loader;
    TextureLoader::InitInfo info;
    info.job_system = &jobs;
    loader.initialize(info);

    Asset::Meta meta;
    meta.virtual_path = "assets/Textures/preloaded.bmp";
    eastl::vector<uint8_t> pixels{255, 0, 0, 255};
    Texture2DAsset asset(eastl::move(meta), 1, 1, 4, eastl::move(pixels));
    expect_true("null asset is no-op", loader.request(nullptr) == nullptr);
    loader.request(&asset);
    expect_true("preload skips Job", loader.submittedJobCount() == 0u);
    expect_true("preload wrote pixels",
                loader.decodedByteSize(asset.getVirtualPath()) == 4u);
    loader.tick();
    expect_true("headless dropped preload",
                loader.decodedByteSize(asset.getVirtualPath()) == 0u);
    expect_true("preload record drained", loader.inFlightCount() == 0u);
    loader.shutdown();
  }

  // Stage 2 Track C1 BC1/BC3 compression & normal-map protection tests.
  // Run before the pre-existing missing-file subtest (which calls LOG_ERROR
  // without initializing LogSystem on origin/main).
  {
    auto decode_rgb565 = [](uint16_t c, int& r, int& g, int& b) {
      r = ((c >> 11) & 31) * 255 / 31;
      g = ((c >> 5) & 63) * 255 / 63;
      b = (c & 31) * 255 / 31;
    };

    std::vector<uint8_t> opaque(8u * 8u * 4u);
    for (size_t i = 0; i < 64u; ++i) {
      opaque[i * 4u + 0u] = 200u;
      opaque[i * 4u + 1u] = 100u;
      opaque[i * 4u + 2u] = 50u;
      opaque[i * 4u + 3u] = 255u;
    }
    std::vector<uint8_t> bc_out;
    TextureBlockFormat fmt = TextureBlockFormat::Rgba8Unorm;
    expect_true("opaque 8x8 compresses to BC1 UNORM",
                compressRgbaToBc(opaque.data(), 8u, 8u, /*srgb=*/false,
                                 /*skip_bc=*/false, bc_out, fmt) &&
                    fmt == TextureBlockFormat::Bc1RgbUnorm &&
                    bc_out.size() == 32u);
    {
      uint16_t c0 = 0u;
      std::memcpy(&c0, bc_out.data(), sizeof(c0));
      int r = 0, g = 0, b = 0;
      decode_rgb565(c0, r, g, b);
      expect_true("BC1 constant color endpoint within +-10",
                  std::abs(r - 200) <= 10 && std::abs(g - 100) <= 10 &&
                      std::abs(b - 50) <= 10);
    }
    expect_true("opaque 8x8 sRGB preserves SRGB BC1 format",
                compressRgbaToBc(opaque.data(), 8u, 8u, /*srgb=*/true,
                                 /*skip_bc=*/false, bc_out, fmt) &&
                    fmt == TextureBlockFormat::Bc1RgbSrgb &&
                    bc_out.size() == 32u);

    std::vector<uint8_t> alpha_img = opaque;
    alpha_img[3u] = 128u;
    expect_true("alpha 8x8 compresses to BC3 UNORM",
                compressRgbaToBc(alpha_img.data(), 8u, 8u, /*srgb=*/false,
                                 /*skip_bc=*/false, bc_out, fmt) &&
                    fmt == TextureBlockFormat::Bc3Unorm &&
                    bc_out.size() == 64u);
    expect_true("alpha 8x8 sRGB preserves SRGB BC3 format",
                compressRgbaToBc(alpha_img.data(), 8u, 8u, /*srgb=*/true,
                                 /*skip_bc=*/false, bc_out, fmt) &&
                    fmt == TextureBlockFormat::Bc3Srgb &&
                    bc_out.size() == 64u);

    std::vector<uint8_t> non_mul(5u * 7u * 4u, 255u);
    expect_true("5x7 falls back to RGBA8",
                !compressRgbaToBc(non_mul.data(), 5u, 7u, /*srgb=*/false,
                                  /*skip_bc=*/false, bc_out, fmt) &&
                    fmt == TextureBlockFormat::Rgba8Unorm);
    std::vector<uint8_t> non_mul_large(186u * 8u * 4u, 255u);
    expect_true("186x8 falls back to RGBA8",
                !compressRgbaToBc(non_mul_large.data(), 186u, 8u, /*srgb=*/false,
                                  /*skip_bc=*/false, bc_out, fmt) &&
                    fmt == TextureBlockFormat::Rgba8Unorm);
    expect_true("skip_bc keeps normal map RGBA8",
                !compressRgbaToBc(opaque.data(), 8u, 8u, /*srgb=*/false,
                                  /*skip_bc=*/true, bc_out, fmt) &&
                    fmt == TextureBlockFormat::Rgba8Unorm);

    expect_true("detects _normal suffix",
                isLikelyNormalMapPath("assets/tex/brick_normal.png"));
    expect_true("detects _nrm uppercase suffix",
                isLikelyNormalMapPath("assets/tex/Rock_NRM.tga"));
    expect_true("detects _n suffix",
                isLikelyNormalMapPath("assets/tex/wood_n.png"));
    expect_true("does not flag albedo map",
                !isLikelyNormalMapPath("assets/tex/brick_albedo.png"));
    expect_true("does not flag roughness map",
                !isLikelyNormalMapPath("assets/tex/stone_roughness.png"));
    std::printf("texture_loader_test bc1_bc3_subtest failures=%d\n", g_failures);
    std::fflush(stdout);
  }

  {
    TextureLoader loader;
    TextureLoader::InitInfo info;
    info.job_system = &jobs;
    loader.initialize(info);

    const eastl::string path_b("assets/Textures/cancel.bmp");
    const uint64_t generation_before = loader.generation();
    loader.requestFile(path_b, bmp_path);
    loader.dropScene();
    expect_true("scene drop bumps generation",
                loader.generation() == generation_before + 1u);

    jobs.wait();
    expect_true("stale Job still wrote Job data",
                loader.decodedByteSize(path_b) == 4u);

    loader.tick();
    expect_true("stale generation drops cpu buffer",
                loader.decodedByteSize(path_b) == 0u);
    expect_true("stale record not kept", loader.inFlightCount() == 0u);
    expect_true("cancel does not enqueue GPU", loader.gpuEnqueueCount() == 0u);
    expect_true("staging capacity reclaimed when idle",
                loader.stagingCapacityBytes() == 0u &&
                    loader.stagingSlotCount() == 0u);
    constexpr uint64_t k_cap = k_texture_staging_pool_cap_bytes;
    constexpr uint64_t k_8k_rgba8 = 8192ull * 8192ull * 4ull;
    expect_true("small upload uses pool when empty",
                planTextureStagingRoute(4u * 1024u * 1024u, 0u, k_cap, false) ==
                    TextureStagingRoute::Pool);
    expect_true("small upload reuses free pool slot even when pool full",
                planTextureStagingRoute(4u * 1024u * 1024u, k_cap, k_cap, true) ==
                    TextureStagingRoute::Pool);
    expect_true("pooled upload defers when pool full and no free slot",
                planTextureStagingRoute(4u * 1024u * 1024u, k_cap, k_cap, false) ==
                    TextureStagingRoute::Defer);
    expect_true("exact pool-cap upload uses pool when empty",
                planTextureStagingRoute(k_cap, 0u, k_cap, false) ==
                    TextureStagingRoute::Pool);
    expect_true("exact pool-cap upload defers when pool busy",
                planTextureStagingRoute(k_cap, 1u, k_cap, false) ==
                    TextureStagingRoute::Defer);
    expect_true("8K RGBA8 normal map exceeds pool cap and uses one-off staging",
                planTextureStagingRoute(k_8k_rgba8, 0u, k_cap, false) ==
                    TextureStagingRoute::OneOff);
    expect_true("oversized upload still uses one-off staging when pool busy",
                planTextureStagingRoute(k_cap + 1u, k_cap, k_cap, false) ==
                    TextureStagingRoute::OneOff);
    std::printf("texture_loader_test staging_subtest failures=%d\n", g_failures);
    std::fflush(stdout);
    loader.shutdown();
  }

  {
    TextureLoader loader;
    TextureLoader::InitInfo info;
    info.job_system = &jobs;
    loader.initialize(info);

    const eastl::string missing_key("assets/Textures/missing.bmp");
    loader.requestFile(missing_key, "no_such_texture.bmp");
    jobs.wait();
    expect_true("fail is not done", loader.decodedByteSize(missing_key) == 0u);
    expect_true("failed record still in-flight", loader.inFlightCount() == 1u);
    loader.tick();
    expect_true("tick drops failed record", loader.inFlightCount() == 0u);
    expect_true("fail does not enqueue GPU", loader.gpuEnqueueCount() == 0u);
    loader.shutdown();
  }

  jobs.shutdown();
  std::error_code ec;
  std::filesystem::remove(bmp_path, ec);

  if (g_failures > 0) {
    std::fprintf(stderr, "%d texture_loader_test failure(s)\n", g_failures);
    return 1;
  }
  return 0;
}
