#include "runtime/function/scene/scene_document.h"

#include <algorithm>
#include <cctype>
#include <cstdint>

namespace Blunder {

namespace {

struct Slice {
  const char* base = nullptr;
  const char* end = nullptr;
  const char* p = nullptr;
};

void skipWs(Slice& s) {
  while (s.p < s.end && std::isspace(static_cast<unsigned char>(*s.p)) != 0) {
    ++s.p;
  }
}

bool skipString(Slice& s) {
  if (s.p >= s.end || *s.p != '"') {
    return false;
  }
  ++s.p;
  while (s.p < s.end) {
    const char c = *s.p++;
    if (c == '\\') {
      if (s.p >= s.end) {
        return false;
      }
      ++s.p;
      continue;
    }
    if (c == '"') {
      return true;
    }
  }
  return false;
}

bool skipValue(Slice& s) {
  skipWs(s);
  if (s.p >= s.end) {
    return false;
  }
  const char c = *s.p;
  if (c == '"') {
    return skipString(s);
  }
  if (c == '{' || c == '[') {
    int depth = 0;
    bool in_string = false;
    bool escape = false;
    for (; s.p < s.end; ++s.p) {
      const char ch = *s.p;
      if (in_string) {
        if (escape) {
          escape = false;
          continue;
        }
        if (ch == '\\') {
          escape = true;
          continue;
        }
        if (ch == '"') {
          in_string = false;
        }
        continue;
      }
      if (ch == '"') {
        in_string = true;
        continue;
      }
      if (ch == '{' || ch == '[') {
        ++depth;
      } else if (ch == '}' || ch == ']') {
        --depth;
        if (depth == 0) {
          ++s.p;
          return true;
        }
      }
    }
    return false;
  }

  const char* start = s.p;
  while (s.p < s.end) {
    const char ch = *s.p;
    if (std::isspace(static_cast<unsigned char>(ch)) != 0 || ch == ',' ||
        ch == '}' || ch == ']' || ch == '{' || ch == '[') {
      break;
    }
    ++s.p;
  }
  return s.p > start;
}

bool parseKey(Slice& s, eastl::string& out_key) {
  skipWs(s);
  if (s.p >= s.end || *s.p != '"') {
    return false;
  }
  const char* start = s.p;
  if (!skipString(s)) {
    return false;
  }
  const size_t length = static_cast<size_t>((s.p - start) - 2);
  out_key = eastl::string(start + 1, length);
  return true;
}

bool parseEntityFields(Slice& s, SceneEntityIndex& entity) {
  skipWs(s);
  if (s.p >= s.end || *s.p != '{') {
    return false;
  }
  entity.object_begin = static_cast<uint32_t>(s.p - s.base);
  ++s.p;
  while (s.p < s.end) {
    skipWs(s);
    if (s.p < s.end && *s.p == '}') {
      ++s.p;
      entity.object_end = static_cast<uint32_t>(s.p - s.base);
      return true;
    }
    SceneFieldSpan field;
    if (!parseKey(s, field.key)) {
      return false;
    }
    skipWs(s);
    if (s.p >= s.end || *s.p != ':') {
      return false;
    }
    ++s.p;
    skipWs(s);
    field.begin = static_cast<uint32_t>(s.p - s.base);
    if (!skipValue(s)) {
      return false;
    }
    field.end = static_cast<uint32_t>(s.p - s.base);
    entity.fields.push_back(eastl::move(field));
    skipWs(s);
    if (s.p < s.end && *s.p == ',') {
      ++s.p;
    }
  }
  return false;
}

bool parseEntityArray(Slice& s, eastl::vector<SceneEntityIndex>& entities) {
  skipWs(s);
  if (s.p >= s.end || *s.p != '[') {
    return false;
  }
  ++s.p;
  while (s.p < s.end) {
    skipWs(s);
    if (s.p < s.end && *s.p == ']') {
      ++s.p;
      return true;
    }
    SceneEntityIndex entity;
    if (!parseEntityFields(s, entity)) {
      return false;
    }
    entities.push_back(eastl::move(entity));
    skipWs(s);
    if (s.p < s.end && *s.p == ',') {
      ++s.p;
    }
  }
  return false;
}

void shiftPoint(uint32_t& point, uint32_t old_end, int32_t delta) {
  if (delta != 0 && point >= old_end) {
    point = static_cast<uint32_t>(static_cast<int32_t>(point) + delta);
  }
}

void shiftRange(uint32_t& begin, uint32_t& end, uint32_t edit_begin,
                uint32_t old_end, int32_t delta) {
  if (delta == 0 || end <= edit_begin) {
    return;
  }
  if (begin >= old_end) {
    begin = static_cast<uint32_t>(static_cast<int32_t>(begin) + delta);
    end = static_cast<uint32_t>(static_cast<int32_t>(end) + delta);
    return;
  }
  end = static_cast<uint32_t>(static_cast<int32_t>(end) + delta);
}

}  // namespace

bool SceneDocument::open(eastl::string text) {
  m_text.clear();
  m_entities.clear();
  m_has_guid = false;
  m_guid_begin = 0;
  m_guid_end = 0;
  m_root_insert = 0;
  if (text.empty()) {
    return false;
  }

  m_text = eastl::move(text);
  Slice s;
  s.base = m_text.data();
  s.end = m_text.data() + m_text.size();
  s.p = s.base;
  if (m_text.size() >= 3 &&
      static_cast<unsigned char>(m_text[0]) == 0xEF &&
      static_cast<unsigned char>(m_text[1]) == 0xBB &&
      static_cast<unsigned char>(m_text[2]) == 0xBF) {
    s.p += 3;
  }
  skipWs(s);
  if (s.p >= s.end || *s.p != '{') {
    m_text.clear();
    return false;
  }
  ++s.p;
  m_root_insert = static_cast<uint32_t>(s.p - s.base);

  bool saw_root_end = false;
  while (s.p < s.end) {
    skipWs(s);
    if (s.p < s.end && *s.p == '}') {
      ++s.p;
      saw_root_end = true;
      break;
    }
    eastl::string key;
    if (!parseKey(s, key)) {
      m_text.clear();
      m_entities.clear();
      return false;
    }
    skipWs(s);
    if (s.p >= s.end || *s.p != ':') {
      m_text.clear();
      m_entities.clear();
      return false;
    }
    ++s.p;
    skipWs(s);
    if (key == "guid" && s.p < s.end && *s.p == '"') {
      m_guid_begin = static_cast<uint32_t>(s.p - s.base);
      if (!skipString(s)) {
        m_text.clear();
        m_entities.clear();
        return false;
      }
      m_guid_end = static_cast<uint32_t>(s.p - s.base);
      m_has_guid = true;
    } else if (key == "entities" && s.p < s.end && *s.p == '[') {
      if (!parseEntityArray(s, m_entities)) {
        m_text.clear();
        m_entities.clear();
        return false;
      }
    } else if (!skipValue(s)) {
      m_text.clear();
      m_entities.clear();
      return false;
    }
    skipWs(s);
    if (s.p < s.end && *s.p == ',') {
      ++s.p;
    }
  }

  if (!saw_root_end) {
    m_text.clear();
    m_entities.clear();
    return false;
  }
  return true;
}

const SceneFieldSpan* SceneDocument::findField(size_t entity_index,
                                              const char* key) const {
  if (key == nullptr || entity_index >= m_entities.size()) {
    return nullptr;
  }
  const SceneEntityIndex& entity = m_entities[entity_index];
  for (const SceneFieldSpan& field : entity.fields) {
    if (field.key == key) {
      return &field;
    }
  }
  return nullptr;
}

eastl::string SceneDocument::fieldText(size_t entity_index,
                                      const char* key) const {
  const SceneFieldSpan* field = findField(entity_index, key);
  if (field == nullptr || field->end < field->begin ||
      field->end > m_text.size()) {
    return eastl::string();
  }
  return eastl::string(m_text.data() + field->begin, field->end - field->begin);
}

void SceneDocument::shiftSpans(uint32_t edit_begin, uint32_t old_end,
                               int32_t delta) {
  shiftPoint(m_root_insert, old_end, delta);
  shiftRange(m_guid_begin, m_guid_end, edit_begin, old_end, delta);
  for (SceneEntityIndex& entity : m_entities) {
    shiftRange(entity.object_begin, entity.object_end, edit_begin, old_end,
               delta);
    for (SceneFieldSpan& field : entity.fields) {
      shiftRange(field.begin, field.end, edit_begin, old_end, delta);
    }
  }
}

bool SceneDocument::replaceField(size_t entity_index, const char* key,
                                 const eastl::string& json_value) {
  const SceneFieldSpan* field = findField(entity_index, key);
  if (field == nullptr || field->end < field->begin ||
      field->end > m_text.size()) {
    return false;
  }
  const uint32_t begin = field->begin;
  const uint32_t end = field->end;
  eastl::string next;
  next.reserve(m_text.size() - (end - begin) + json_value.size());
  next.append(m_text.data(), begin);
  next.append(json_value);
  next.append(m_text.data() + end, m_text.size() - end);
  m_text = eastl::move(next);
  const int32_t delta = static_cast<int32_t>(json_value.size()) -
                        static_cast<int32_t>(end - begin);
  shiftSpans(begin, end, delta);
  return true;
}

bool SceneDocument::applyEdits(eastl::vector<SceneTextEdit> edits,
                               eastl::string& out_text) const {
  std::stable_sort(edits.begin(), edits.end(),
                   [](const SceneTextEdit& a, const SceneTextEdit& b) {
                     if (a.begin != b.begin) {
                       return a.begin < b.begin;
                     }
                     return a.end < b.end;
                   });
  eastl::string out;
  out.reserve(m_text.size());
  uint32_t cursor = 0;
  for (const SceneTextEdit& edit : edits) {
    if (edit.begin < cursor || edit.end < edit.begin ||
        edit.end > m_text.size()) {
      return false;
    }
    if (edit.begin > cursor) {
      out.append(m_text.data() + cursor, edit.begin - cursor);
    }
    out.append(edit.text);
    cursor = edit.end;
  }
  if (cursor < m_text.size()) {
    out.append(m_text.data() + cursor, m_text.size() - cursor);
  }
  out_text = eastl::move(out);
  return true;
}

}  // namespace Blunder
