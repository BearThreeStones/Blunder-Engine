#pragma once

#include "EASTL/shared_ptr.h"

#include "runtime/function/scene/scene.h"
#include "runtime/function/scene/scene_document.h"
#include "runtime/resource/asset/asset.h"

namespace Blunder {

/// CPU-side scene asset (static entity definitions and child scene references).
class SceneAsset final : public Asset {
 public:
  SceneAsset(Asset::Meta meta, Scene scene)
      : Asset(Asset::Type::Scene, eastl::move(meta)),
        m_scene(eastl::move(scene)) {
    setState(State::Loaded);
  }

  const Scene& getScene() const { return m_scene; }
  Scene& getScene() { return m_scene; }

  /// Original scene text and field index. Shared with the live instance.
  void setDocument(eastl::shared_ptr<SceneDocument> document) {
    m_document = eastl::move(document);
  }
  const eastl::shared_ptr<SceneDocument>& document() const { return m_document; }

 private:
  Scene m_scene;
  eastl::shared_ptr<SceneDocument> m_document;
};

}  // namespace Blunder
