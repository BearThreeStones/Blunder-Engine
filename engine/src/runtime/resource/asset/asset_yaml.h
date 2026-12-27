#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/string.h"

#include "runtime/resource/asset/asset_descriptor.h"

namespace Blunder {

class BLUNDER_CORE_API AssetYaml final {
 public:
  static bool parseMeshDescriptor(const eastl::string& yaml_text,
                                  MeshAssetDescriptor& out_descriptor);
  static bool parseTextureDescriptor(const eastl::string& yaml_text,
                                     TextureAssetDescriptor& out_descriptor);

  static eastl::string serializeMeshDescriptor(
      const MeshAssetDescriptor& descriptor);
  static eastl::string serializeTextureDescriptor(
      const TextureAssetDescriptor& descriptor);

  static bool parseAnimationClipDescriptor(
      const eastl::string& yaml_text,
      AnimationClipAssetDescriptor& out_descriptor);
  static eastl::string serializeAnimationClipDescriptor(
      const AnimationClipAssetDescriptor& descriptor);

  static bool parseAnimationClipData(const eastl::string& yaml_text,
                                     AnimationClipData& out_data);
  static eastl::string serializeAnimationClipData(
      const AnimationClipData& data);

  /// Self-contained editable `.anim.asset` YAML (stores engine Z-up clip data).
  static bool parseNativeAnimationClipAsset(
      const eastl::string& yaml_text, eastl::string& out_guid,
      AnimationClipData& out_clip, bool* out_read_only = nullptr,
      eastl::string* out_duplicated_from_guid = nullptr);
  static eastl::string serializeNativeAnimationClipAsset(
      const eastl::string& guid, const AnimationClipData& clip,
      const eastl::string& duplicated_from_guid = {});

  static bool parseAnimationTreeAssetDescriptor(
      const eastl::string& yaml_text,
      AnimationTreeAssetDescriptor& out_descriptor);
  static eastl::string serializeAnimationTreeAssetDescriptor(
      const AnimationTreeAssetDescriptor& descriptor);

  static bool parseAnimationTreeTopologyData(
      const eastl::string& yaml_text, AnimationTreeTopologyData& out_data);
  static eastl::string serializeAnimationTreeTopologyData(
      const AnimationTreeTopologyData& data);

  /// Reads the `source` field from a mesh or texture YAML descriptor.
  static bool parseSourceField(const eastl::string& yaml_text,
                               eastl::string& out_source);

  static bool parseMeshCookedMaterialSidecar(
      const eastl::string& yaml_text, MeshCookedMaterialSidecar& out_sidecar);
  static eastl::string serializeMeshCookedMaterialSidecar(
      const MeshCookedMaterialSidecar& sidecar);
};

}  // namespace Blunder
