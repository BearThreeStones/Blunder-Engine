#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include <cstdint>

namespace Blunder {

/// Byte range into `SceneDocument::text()`. `end` is exclusive.
struct SceneFieldSpan final {
  eastl::string key;
  uint32_t begin = 0;
  uint32_t end = 0;
};

/// One entity object in the scene file. Fields are top-level keys only.
struct SceneEntityIndex final {
  uint32_t object_begin = 0;
  uint32_t object_end = 0;
  eastl::vector<SceneFieldSpan> fields;
};

/// One replacement or insertion against the original text. `begin == end` inserts.
struct SceneTextEdit final {
  uint32_t begin = 0;
  uint32_t end = 0;
  eastl::string text;
};

/// Loaded scene text plus a field index.
///
/// The index is built by scanning the JSON bytes. A field can be addressed
/// before any Scene entity tree exists. Unchanged bytes stay in `text()`.
/// Entities in the live instance are the position and component state; this
/// document is the file encoding those entities are saved back into.
class BLUNDER_CORE_API SceneDocument final {
 public:
  /// Scan `text` and record entity field spans. Does not build a Scene.
  bool open(eastl::string text);

  const eastl::string& text() const { return m_text; }
  size_t entityCount() const { return m_entities.size(); }
  const eastl::vector<SceneEntityIndex>& entities() const { return m_entities; }

  const SceneFieldSpan* findField(size_t entity_index, const char* key) const;
  /// JSON text of one field value, including quotes or brackets. Empty if missing.
  eastl::string fieldText(size_t entity_index, const char* key) const;

  /// Replace one field value. Every other byte in the document stays put.
  bool replaceField(size_t entity_index, const char* key,
                    const eastl::string& json_value);

  bool hasGuid() const { return m_has_guid; }
  uint32_t guidBegin() const { return m_guid_begin; }
  uint32_t guidEnd() const { return m_guid_end; }
  /// Offset just after the root `{`, for inserting a top-level field.
  uint32_t rootInsert() const { return m_root_insert; }

  /// Apply edits against the original text. Edits use offsets into `text()`
  /// and must not overlap. Inserts that share an offset are all kept.
  bool applyEdits(eastl::vector<SceneTextEdit> edits,
                  eastl::string& out_text) const;

 private:
  void shiftSpans(uint32_t edit_begin, uint32_t old_end, int32_t delta);

  eastl::string m_text;
  eastl::vector<SceneEntityIndex> m_entities;
  bool m_has_guid = false;
  uint32_t m_guid_begin = 0;
  uint32_t m_guid_end = 0;
  uint32_t m_root_insert = 0;
};

}  // namespace Blunder
