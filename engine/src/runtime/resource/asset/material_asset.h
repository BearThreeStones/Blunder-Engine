#pragma once

#include <cstdint>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cgltf.h>

#include "EASTL/shared_ptr.h"
#include "EASTL/string.h"

#include "runtime/resource/asset/asset.h"
#include "runtime/resource/asset/texture2d_asset.h"

namespace Blunder {

/// glTF-backed material for forward rendering (Blinn-Phong fallback + PBR textures).
class MaterialAsset final : public Asset {
 public:
  MaterialAsset(Asset::Meta meta,
                const glm::vec4& base_color_factor = glm::vec4(1.0f),
                AssetHandle base_color_texture = {},
                eastl::shared_ptr<Texture2DAsset> base_color_texture_asset =
                    nullptr,
                eastl::shared_ptr<Texture2DAsset> metallic_roughness_texture_asset =
                    nullptr,
                eastl::shared_ptr<Texture2DAsset> normal_texture_asset = nullptr,
                eastl::shared_ptr<Texture2DAsset> occlusion_texture_asset = nullptr,
                const glm::vec3& ambient_color = glm::vec3(0.15f),
                const glm::vec3& diffuse_color = glm::vec3(1.0f),
                const glm::vec3& specular_color = glm::vec3(0.4f),
                float shininess = 32.0f,
                float metallic_factor = 1.0f,
                float roughness_factor = 1.0f,
                cgltf_alpha_mode alpha_mode = cgltf_alpha_mode_opaque,
                float alpha_cutoff = 0.5f,
                bool double_sided = false,
                bool unlit = false)
      : Asset(Asset::Type::Material, eastl::move(meta)),
        m_base_color_factor(base_color_factor),
        m_base_color_texture(eastl::move(base_color_texture)),
        m_base_color_texture_asset(eastl::move(base_color_texture_asset)),
        m_metallic_roughness_texture_asset(
            eastl::move(metallic_roughness_texture_asset)),
        m_normal_texture_asset(eastl::move(normal_texture_asset)),
        m_occlusion_texture_asset(eastl::move(occlusion_texture_asset)),
        m_ambient_color(ambient_color),
        m_diffuse_color(diffuse_color),
        m_specular_color(specular_color),
        m_shininess(shininess),
        m_metallic_factor(metallic_factor),
        m_roughness_factor(roughness_factor),
        m_alpha_mode(alpha_mode),
        m_alpha_cutoff(alpha_cutoff),
        m_double_sided(double_sided),
        m_unlit(unlit) {
    setState(State::Loaded);
  }

  const glm::vec4& getBaseColorFactor() const { return m_base_color_factor; }
  const AssetHandle& getBaseColorTexture() const { return m_base_color_texture; }
  const eastl::shared_ptr<Texture2DAsset>& getBaseColorTextureAsset() const {
    return m_base_color_texture_asset;
  }
  const eastl::shared_ptr<Texture2DAsset>& getMetallicRoughnessTextureAsset() const {
    return m_metallic_roughness_texture_asset;
  }
  const eastl::shared_ptr<Texture2DAsset>& getNormalTextureAsset() const {
    return m_normal_texture_asset;
  }
  const eastl::shared_ptr<Texture2DAsset>& getOcclusionTextureAsset() const {
    return m_occlusion_texture_asset;
  }
  bool hasBaseColorTexture() const {
    return m_base_color_texture.isValid() || m_base_color_texture_asset != nullptr;
  }
  bool hasMetallicRoughnessTexture() const {
    return m_metallic_roughness_texture_asset != nullptr;
  }
  bool hasNormalTexture() const { return m_normal_texture_asset != nullptr; }
  bool hasOcclusionTexture() const { return m_occlusion_texture_asset != nullptr; }

  const glm::vec3& getAmbientColor() const { return m_ambient_color; }
  const glm::vec3& getDiffuseColor() const { return m_diffuse_color; }
  const glm::vec3& getSpecularColor() const { return m_specular_color; }
  float getShininess() const { return m_shininess; }
  float getMetallicFactor() const { return m_metallic_factor; }
  float getRoughnessFactor() const { return m_roughness_factor; }
  cgltf_alpha_mode getAlphaMode() const { return m_alpha_mode; }
  float getAlphaCutoff() const { return m_alpha_cutoff; }
  bool isDoubleSided() const { return m_double_sided; }
  bool isUnlit() const { return m_unlit; }
  bool isCameraFadeEnabled() const { return m_camera_fade; }
  bool hasPaperColor() const { return m_has_paper_color; }
  bool isPaperCard() const {
    return m_paper_card || m_has_paper_color;
  }
  const glm::vec3& getPaperColor() const { return m_paper_color; }
  bool isBlendTransparent() const {
    return m_alpha_mode == cgltf_alpha_mode_blend;
  }
  bool isMaskTransparent() const {
    return m_alpha_mode == cgltf_alpha_mode_mask;
  }
  /// glTF BLEND with opaque base-color alpha is treated as opaque so the mesh
  /// writes depth (Blender often tags solid characters as BLEND).
  bool usesForwardTransparentPass() const {
    return m_alpha_mode == cgltf_alpha_mode_blend &&
           m_base_color_factor.a < 0.999f;
  }

  /// Godot foliage cards are BLEND + opaque factor + albedo atlas. MASK so
  /// G-buffer `clip(alpha - cutoff)` punches the black atlas background.
  void promoteOpaqueTexturedBlendToMask() {
    if (m_alpha_mode != cgltf_alpha_mode_blend ||
        m_base_color_factor.a < 0.999f) {
      return;
    }
    m_alpha_mode = hasBaseColorTexture() ? cgltf_alpha_mode_mask
                                         : cgltf_alpha_mode_opaque;
  }

  void setBaseColorFactor(const glm::vec4& value) { m_base_color_factor = value; }
  void setBaseColorTexture(AssetHandle handle,
                           eastl::shared_ptr<Texture2DAsset> asset) {
    m_base_color_texture = eastl::move(handle);
    m_base_color_texture_asset = eastl::move(asset);
  }
  void setMetallicRoughnessTextureAsset(
      eastl::shared_ptr<Texture2DAsset> asset) {
    m_metallic_roughness_texture_asset = eastl::move(asset);
  }
  void setNormalTextureAsset(eastl::shared_ptr<Texture2DAsset> asset) {
    if (asset != nullptr) {
      asset->setIsNormalMap(true);
    }
    m_normal_texture_asset = eastl::move(asset);
  }
  void setOcclusionTextureAsset(eastl::shared_ptr<Texture2DAsset> asset) {
    m_occlusion_texture_asset = eastl::move(asset);
  }
  void setAmbientColor(const glm::vec3& value) { m_ambient_color = value; }
  void setDiffuseColor(const glm::vec3& value) { m_diffuse_color = value; }
  void setSpecularColor(const glm::vec3& value) { m_specular_color = value; }
  void setShininess(float value) { m_shininess = value; }
  void setMetallicFactor(float value) { m_metallic_factor = value; }
  void setRoughnessFactor(float value) { m_roughness_factor = value; }
  void setAlphaMode(cgltf_alpha_mode value) { m_alpha_mode = value; }
  void setUnlit(bool value) { m_unlit = value; }
  void setDoubleSided(bool value) { m_double_sided = value; }
  void setCameraFadeEnabled(bool value) { m_camera_fade = value; }
  void setPaperColor(const glm::vec3& value) {
    m_has_paper_color = true;
    m_paper_card = true;
    m_paper_color = value;
  }
  void markPaperCard() { m_paper_card = true; }

  /// Godot water films are BLEND with albedo alpha 0.2–0.4 over a vertex-colored
  /// bed. COLOR_0 now multiplies albedo, but the paper shader is still missing,
  /// so that film is nearly invisible and does not write depth (editor grid
  /// shows in the hole).
  /// Pond ice (`ice_surface_squiggles`) becomes opaque cyan so the pond fills.
  /// Creek water stays BLEND: its albedo is near-black (mean RGB ~26) and
  /// extras still carry `paper_color`; opaque MASK/unlit hides `creek-bed`
  /// paper and reads as an empty trench. Bubbles stay transparent.
  void promoteWaterSurfaceFilmToOpaque() {
    eastl::string path;
    if (m_base_color_texture_asset) {
      path = m_base_color_texture_asset->getVirtualPath();
    }
    const bool ice = path.find("ice_surface_squiggles") != eastl::string::npos;
    const bool creek = path.find("creek_water_surface") != eastl::string::npos;
    if (!ice && !creek) {
      return;
    }
    m_paper_card = false;
    m_has_paper_color = false;
    m_metallic_factor = 0.0f;
    m_specular_color = glm::vec3(0.04f);
    if (ice && m_alpha_mode == cgltf_alpha_mode_blend &&
        m_base_color_factor.a < 0.999f) {
      m_alpha_mode = cgltf_alpha_mode_opaque;
      m_base_color_factor.a = 1.0f;
    }
  }

 private:
  glm::vec4 m_base_color_factor{1.0f};
  AssetHandle m_base_color_texture;
  eastl::shared_ptr<Texture2DAsset> m_base_color_texture_asset;
  eastl::shared_ptr<Texture2DAsset> m_metallic_roughness_texture_asset;
  eastl::shared_ptr<Texture2DAsset> m_normal_texture_asset;
  eastl::shared_ptr<Texture2DAsset> m_occlusion_texture_asset;
  glm::vec3 m_ambient_color{0.15f};
  glm::vec3 m_diffuse_color{1.0f};
  glm::vec3 m_specular_color{0.4f};
  float m_shininess{32.0f};
  float m_metallic_factor{1.0f};
  float m_roughness_factor{1.0f};
  cgltf_alpha_mode m_alpha_mode{cgltf_alpha_mode_opaque};
  float m_alpha_cutoff{0.5f};
  bool m_double_sided{false};
  bool m_unlit{false};
  bool m_camera_fade{false};
  bool m_paper_card{false};
  bool m_has_paper_color{false};
  glm::vec3 m_paper_color{1.0f};
};

}  // namespace Blunder
