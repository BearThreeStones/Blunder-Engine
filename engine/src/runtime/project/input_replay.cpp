#include "runtime/project/input_replay.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <utility>
#include <variant>

namespace Blunder {
namespace {

struct JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::map<std::string, JsonValue, std::less<>>;

struct JsonValue {
  std::variant<std::nullptr_t, bool, double, std::string, JsonArray, JsonObject>
      data;

  bool isNull() const { return std::holds_alternative<std::nullptr_t>(data); }
  bool isBool() const { return std::holds_alternative<bool>(data); }
  bool isNumber() const { return std::holds_alternative<double>(data); }
  bool isString() const { return std::holds_alternative<std::string>(data); }
  bool isArray() const { return std::holds_alternative<JsonArray>(data); }
  bool isObject() const { return std::holds_alternative<JsonObject>(data); }

  bool asBool() const { return std::get<bool>(data); }
  double asNumber() const { return std::get<double>(data); }
  const std::string& asString() const { return std::get<std::string>(data); }
  const JsonArray& asArray() const { return std::get<JsonArray>(data); }
  const JsonObject& asObject() const { return std::get<JsonObject>(data); }
};

class JsonParser {
 public:
  explicit JsonParser(std::string_view input) : m_input(input) {}

  bool parse(JsonValue& out, std::string& err) {
    skipWs();
    if (!parseValue(out, err, 0)) {
      return false;
    }
    skipWs();
    if (m_pos != m_input.size()) {
      err = "Unexpected trailing characters at byte " + std::to_string(m_pos);
      return false;
    }
    return true;
  }

 private:
  static constexpr int kMaxDepth = 32;

  void skipWs() {
    while (m_pos < m_input.size()) {
      const unsigned char c = static_cast<unsigned char>(m_input[m_pos]);
      if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
        ++m_pos;
      } else {
        break;
      }
    }
  }

  bool matchLiteral(std::string_view lit) {
    if (m_input.substr(m_pos, lit.size()) == lit) {
      m_pos += lit.size();
      return true;
    }
    return false;
  }

  bool parseValue(JsonValue& out, std::string& err, int depth) {
    if (depth > kMaxDepth) {
      err = "JSON nesting exceeds maximum depth";
      return false;
    }
    skipWs();
    if (m_pos >= m_input.size()) {
      err = "Unexpected end of JSON input";
      return false;
    }
    const char c = m_input[m_pos];
    if (c == '{') {
      return parseObject(out, err, depth + 1);
    }
    if (c == '[') {
      return parseArray(out, err, depth + 1);
    }
    if (c == '"') {
      std::string s;
      if (!parseString(s, err)) {
        return false;
      }
      out.data = std::move(s);
      return true;
    }
    if (c == 't') {
      if (matchLiteral("true")) {
        out.data = true;
        return true;
      }
      err = "Invalid token at byte " + std::to_string(m_pos);
      return false;
    }
    if (c == 'f') {
      if (matchLiteral("false")) {
        out.data = false;
        return true;
      }
      err = "Invalid token at byte " + std::to_string(m_pos);
      return false;
    }
    if (c == 'n') {
      if (matchLiteral("null")) {
        out.data = nullptr;
        return true;
      }
      err = "Invalid token at byte " + std::to_string(m_pos);
      return false;
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
      return parseNumber(out, err);
    }
    err = "Unexpected character at byte " + std::to_string(m_pos);
    return false;
  }

  bool parseHex4(uint32_t& out) {
    if (m_pos + 4 > m_input.size()) {
      return false;
    }
    uint32_t val = 0;
    for (int i = 0; i < 4; ++i) {
      const char ch = m_input[m_pos + i];
      val <<= 4;
      if (ch >= '0' && ch <= '9') {
        val |= static_cast<uint32_t>(ch - '0');
      } else if (ch >= 'a' && ch <= 'f') {
        val |= static_cast<uint32_t>(ch - 'a' + 10);
      } else if (ch >= 'A' && ch <= 'F') {
        val |= static_cast<uint32_t>(ch - 'A' + 10);
      } else {
        return false;
      }
    }
    m_pos += 4;
    out = val;
    return true;
  }

  static void appendUtf8(std::string& dst, uint32_t cp) {
    if (cp <= 0x7Fu) {
      dst.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
      dst.push_back(static_cast<char>(0xC0u | (cp >> 6)));
      dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
      dst.push_back(static_cast<char>(0xE0u | (cp >> 12)));
      dst.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
      dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else {
      dst.push_back(static_cast<char>(0xF0u | (cp >> 18)));
      dst.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
      dst.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
      dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
  }

  bool parseString(std::string& out, std::string& err) {
    if (m_pos >= m_input.size() || m_input[m_pos] != '"') {
      err = "Expected '\"' at byte " + std::to_string(m_pos);
      return false;
    }
    ++m_pos;
    out.clear();
    while (m_pos < m_input.size()) {
      const char c = m_input[m_pos++];
      if (c == '"') {
        return true;
      }
      if (static_cast<unsigned char>(c) < 0x20u) {
        err = "Unescaped control character in string at byte " +
              std::to_string(m_pos - 1);
        return false;
      }
      if (c == '\\') {
        if (m_pos >= m_input.size()) {
          err = "Unterminated escape sequence";
          return false;
        }
        const char esc = m_input[m_pos++];
        switch (esc) {
          case '"':
          case '\\':
          case '/':
            out.push_back(esc);
            break;
          case 'b':
            out.push_back('\b');
            break;
          case 'f':
            out.push_back('\f');
            break;
          case 'n':
            out.push_back('\n');
            break;
          case 'r':
            out.push_back('\r');
            break;
          case 't':
            out.push_back('\t');
            break;
          case 'u': {
            uint32_t cp = 0;
            if (!parseHex4(cp)) {
              err = "Invalid \\u escape at byte " + std::to_string(m_pos);
              return false;
            }
            if (cp >= 0xD800u && cp <= 0xDBFFu &&
                m_pos + 2 <= m_input.size() && m_input[m_pos] == '\\' &&
                m_input[m_pos + 1] == 'u') {
              m_pos += 2;
              uint32_t lo = 0;
              if (!parseHex4(lo) || lo < 0xDC00u || lo > 0xDFFFu) {
                err = "Invalid UTF-16 surrogate pair";
                return false;
              }
              cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
            }
            appendUtf8(out, cp);
            break;
          }
          default:
            err = "Unknown escape sequence at byte " + std::to_string(m_pos);
            return false;
        }
      } else {
        out.push_back(c);
      }
    }
    err = "Unterminated string literal";
    return false;
  }

  bool parseNumber(JsonValue& out, std::string& err) {
    const size_t start = m_pos;
    if (m_pos < m_input.size() && m_input[m_pos] == '-') {
      ++m_pos;
    }
    if (m_pos >= m_input.size()) {
      err = "Invalid number at byte " + std::to_string(start);
      return false;
    }
    if (m_input[m_pos] == '0') {
      ++m_pos;
    } else if (m_input[m_pos] >= '1' && m_input[m_pos] <= '9') {
      while (m_pos < m_input.size() && m_input[m_pos] >= '0' &&
             m_input[m_pos] <= '9') {
        ++m_pos;
      }
    } else {
      err = "Invalid number at byte " + std::to_string(start);
      return false;
    }
    if (m_pos < m_input.size() && m_input[m_pos] == '.') {
      ++m_pos;
      if (m_pos >= m_input.size() || m_input[m_pos] < '0' ||
          m_input[m_pos] > '9') {
        err = "Invalid fraction in number at byte " + std::to_string(start);
        return false;
      }
      while (m_pos < m_input.size() && m_input[m_pos] >= '0' &&
             m_input[m_pos] <= '9') {
        ++m_pos;
      }
    }
    if (m_pos < m_input.size() &&
        (m_input[m_pos] == 'e' || m_input[m_pos] == 'E')) {
      ++m_pos;
      if (m_pos < m_input.size() &&
          (m_input[m_pos] == '+' || m_input[m_pos] == '-')) {
        ++m_pos;
      }
      if (m_pos >= m_input.size() || m_input[m_pos] < '0' ||
          m_input[m_pos] > '9') {
        err = "Invalid exponent in number at byte " + std::to_string(start);
        return false;
      }
      while (m_pos < m_input.size() && m_input[m_pos] >= '0' &&
             m_input[m_pos] <= '9') {
        ++m_pos;
      }
    }
    const std::string token(m_input.substr(start, m_pos - start));
    char* endptr = nullptr;
    const double value = std::strtod(token.c_str(), &endptr);
    if (endptr != token.c_str() + token.size() || !std::isfinite(value)) {
      err = "Failed to parse number '" + token + "'";
      return false;
    }
    out.data = value;
    return true;
  }

  bool parseArray(JsonValue& out, std::string& err, int depth) {
    ++m_pos;  // '['
    JsonArray arr;
    skipWs();
    if (m_pos < m_input.size() && m_input[m_pos] == ']') {
      ++m_pos;
      out.data = std::move(arr);
      return true;
    }
    while (true) {
      JsonValue elem;
      if (!parseValue(elem, err, depth)) {
        return false;
      }
      arr.push_back(std::move(elem));
      skipWs();
      if (m_pos >= m_input.size()) {
        err = "Unterminated array";
        return false;
      }
      if (m_input[m_pos] == ']') {
        ++m_pos;
        out.data = std::move(arr);
        return true;
      }
      if (m_input[m_pos] != ',') {
        err = "Expected ',' or ']' in array at byte " + std::to_string(m_pos);
        return false;
      }
      ++m_pos;
    }
  }

  bool parseObject(JsonValue& out, std::string& err, int depth) {
    ++m_pos;  // '{'
    JsonObject obj;
    skipWs();
    if (m_pos < m_input.size() && m_input[m_pos] == '}') {
      ++m_pos;
      out.data = std::move(obj);
      return true;
    }
    while (true) {
      skipWs();
      std::string key;
      if (!parseString(key, err)) {
        return false;
      }
      skipWs();
      if (m_pos >= m_input.size() || m_input[m_pos] != ':') {
        err = "Expected ':' in object at byte " + std::to_string(m_pos);
        return false;
      }
      ++m_pos;
      JsonValue val;
      if (!parseValue(val, err, depth)) {
        return false;
      }
      obj.insert_or_assign(std::move(key), std::move(val));
      skipWs();
      if (m_pos >= m_input.size()) {
        err = "Unterminated object";
        return false;
      }
      if (m_input[m_pos] == '}') {
        ++m_pos;
        out.data = std::move(obj);
        return true;
      }
      if (m_input[m_pos] != ',') {
        err = "Expected ',' or '}' in object at byte " + std::to_string(m_pos);
        return false;
      }
      ++m_pos;
    }
  }

  std::string_view m_input;
  size_t m_pos{0};
};

std::string toLowerAscii(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (char c : s) {
    out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
  }
  return out;
}

const JsonValue* findField(const JsonObject& obj, std::string_view key) {
  const auto it = obj.find(key);
  return it == obj.end() ? nullptr : &it->second;
}

float clamp01(double v) {
  if (v < 0.0) return 0.0f;
  if (v > 1.0) return 1.0f;
  return static_cast<float>(v);
}

int64_t timeToFrame(double at_s, double fixed_dt) {
  if (fixed_dt <= 0.0) {
    return 0;
  }
  return static_cast<int64_t>(std::llround(at_s / fixed_dt));
}

bool eventTargetsMatch(const JsonObject& ev, std::string_view target_name,
                       bool& out_match, std::string& err) {
  out_match = true;
  const JsonValue* targets = findField(ev, "targets");
  if (targets == nullptr || targets->isNull()) {
    return true;
  }
  if (!targets->isArray()) {
    err = "Event 'targets' must be an array of strings";
    return false;
  }
  if (targets->asArray().empty()) {
    out_match = true;
    return true;
  }
  const std::string want = toLowerAscii(target_name);
  out_match = false;
  for (const JsonValue& item : targets->asArray()) {
    if (!item.isString()) {
      err = "Event 'targets' entries must be strings";
      return false;
    }
    if (toLowerAscii(item.asString()) == want) {
      out_match = true;
    }
  }
  return true;
}

bool parseIgnoreRects(const JsonObject& ev,
                      std::vector<ReplayNormalizedRect>& out,
                      std::string& err) {
  out.clear();
  const JsonValue* field = findField(ev, "ignore_rects");
  if (field == nullptr || field->isNull()) {
    return true;
  }
  if (!field->isArray()) {
    err = "Capture 'ignore_rects' must be an array of [x,y,w,h]";
    return false;
  }
  for (const JsonValue& item : field->asArray()) {
    if (!item.isArray() || item.asArray().size() != 4) {
      err = "Each 'ignore_rects' entry must be a 4-number array [x,y,w,h]";
      return false;
    }
    const auto& r = item.asArray();
    for (size_t i = 0; i < 4; ++i) {
      if (!r[i].isNumber()) {
        err = "Each 'ignore_rects' coordinate must be a number";
        return false;
      }
    }
    ReplayNormalizedRect rect{};
    rect.x = static_cast<float>(r[0].asNumber());
    rect.y = static_cast<float>(r[1].asNumber());
    rect.w = static_cast<float>(r[2].asNumber());
    rect.h = static_cast<float>(r[3].asNumber());
    if (rect.w < 0.0f || rect.h < 0.0f) {
      err = "'ignore_rects' width and height must be non-negative";
      return false;
    }
    out.push_back(rect);
  }
  return true;
}

struct KeyEntry {
  ReplayKey key;
  const char* name;
  const char* alias;
  int sdl_scancode;
};

constexpr KeyEntry kKeyTable[] = {
    {ReplayKey::Escape, "Escape", "esc", 41},
    {ReplayKey::Enter, "Enter", "return", 40},
    {ReplayKey::Space, "Space", "spacebar", 44},
    {ReplayKey::Tab, "Tab", nullptr, 43},
    {ReplayKey::Backspace, "Backspace", nullptr, 42},
    {ReplayKey::Up, "Up", "arrowup", 82},
    {ReplayKey::Down, "Down", "arrowdown", 81},
    {ReplayKey::Left, "Left", "arrowleft", 80},
    {ReplayKey::Right, "Right", "arrowright", 79},
    {ReplayKey::F1, "F1", nullptr, 58},
    {ReplayKey::F2, "F2", nullptr, 59},
    {ReplayKey::F3, "F3", nullptr, 60},
    {ReplayKey::F4, "F4", nullptr, 61},
    {ReplayKey::F5, "F5", nullptr, 62},
    {ReplayKey::F6, "F6", nullptr, 63},
    {ReplayKey::F7, "F7", nullptr, 64},
    {ReplayKey::F8, "F8", nullptr, 65},
    {ReplayKey::F9, "F9", nullptr, 66},
    {ReplayKey::F10, "F10", nullptr, 67},
    {ReplayKey::F11, "F11", nullptr, 68},
    {ReplayKey::F12, "F12", nullptr, 69},
    {ReplayKey::Num0, "0", nullptr, 39},
    {ReplayKey::Num1, "1", nullptr, 30},
    {ReplayKey::Num2, "2", nullptr, 31},
    {ReplayKey::Num3, "3", nullptr, 32},
    {ReplayKey::Num4, "4", nullptr, 33},
    {ReplayKey::Num5, "5", nullptr, 34},
    {ReplayKey::Num6, "6", nullptr, 35},
    {ReplayKey::Num7, "7", nullptr, 36},
    {ReplayKey::Num8, "8", nullptr, 37},
    {ReplayKey::Num9, "9", nullptr, 38},
    {ReplayKey::A, "A", nullptr, 4},
    {ReplayKey::B, "B", nullptr, 5},
    {ReplayKey::C, "C", nullptr, 6},
    {ReplayKey::D, "D", nullptr, 7},
    {ReplayKey::E, "E", nullptr, 8},
    {ReplayKey::F, "F", nullptr, 9},
    {ReplayKey::G, "G", nullptr, 10},
    {ReplayKey::H, "H", nullptr, 11},
    {ReplayKey::I, "I", nullptr, 12},
    {ReplayKey::J, "J", nullptr, 13},
    {ReplayKey::K, "K", nullptr, 14},
    {ReplayKey::L, "L", nullptr, 15},
    {ReplayKey::M, "M", nullptr, 16},
    {ReplayKey::N, "N", nullptr, 17},
    {ReplayKey::O, "O", nullptr, 18},
    {ReplayKey::P, "P", nullptr, 19},
    {ReplayKey::Q, "Q", nullptr, 20},
    {ReplayKey::R, "R", nullptr, 21},
    {ReplayKey::S, "S", nullptr, 22},
    {ReplayKey::T, "T", nullptr, 23},
    {ReplayKey::U, "U", nullptr, 24},
    {ReplayKey::V, "V", nullptr, 25},
    {ReplayKey::W, "W", nullptr, 26},
    {ReplayKey::X, "X", nullptr, 27},
    {ReplayKey::Y, "Y", nullptr, 28},
    {ReplayKey::Z, "Z", nullptr, 29},
};

}  // namespace

ReplayKey parseReplayKey(std::string_view name) {
  const std::string lower = toLowerAscii(name);
  for (const KeyEntry& e : kKeyTable) {
    if (toLowerAscii(e.name) == lower) {
      return e.key;
    }
    if (e.alias != nullptr && lower == e.alias) {
      return e.key;
    }
  }
  return ReplayKey::None;
}

const char* replayKeyName(ReplayKey key) {
  for (const KeyEntry& e : kKeyTable) {
    if (e.key == key) {
      return e.name;
    }
  }
  return "";
}

int replayKeyToSdlScancode(ReplayKey key) {
  for (const KeyEntry& e : kKeyTable) {
    if (e.key == key) {
      return e.sdl_scancode;
    }
  }
  return 0;
}

ReplayMouseButton parseReplayMouseButton(std::string_view name) {
  const std::string lower = toLowerAscii(name);
  if (lower == "left" || lower == "lmb") return ReplayMouseButton::Left;
  if (lower == "middle" || lower == "mmb") return ReplayMouseButton::Middle;
  if (lower == "right" || lower == "rmb") return ReplayMouseButton::Right;
  return ReplayMouseButton::None;
}

const char* replayMouseButtonName(ReplayMouseButton button) {
  switch (button) {
    case ReplayMouseButton::Left:
      return "left";
    case ReplayMouseButton::Middle:
      return "middle";
    case ReplayMouseButton::Right:
      return "right";
    case ReplayMouseButton::None:
    default:
      return "none";
  }
}

uint32_t replayMouseButtonMask(ReplayMouseButton button) {
  switch (button) {
    case ReplayMouseButton::Left:
      return 1u << 0;
    case ReplayMouseButton::Middle:
      return 1u << 1;
    case ReplayMouseButton::Right:
      return 1u << 2;
    case ReplayMouseButton::None:
    default:
      return 0u;
  }
}

InputReplayParseResult parseInputReplayJson(std::string_view json_text,
                                            std::string_view target_name,
                                            double fixed_dt_override) {
  InputReplayParseResult res{};
  JsonValue root_val;
  JsonParser parser(json_text);
  if (!parser.parse(root_val, res.error)) {
    res.error = "Invalid replay JSON: " + res.error;
    return res;
  }
  if (!root_val.isObject()) {
    res.error = "Replay script root must be a JSON object";
    return res;
  }
  const JsonObject& root = root_val.asObject();

  const JsonValue* schema_val = findField(root, "schema");
  if (schema_val == nullptr || !schema_val->isString()) {
    res.error = "Missing or non-string 'schema' field";
    return res;
  }
  if (schema_val->asString() != k_input_replay_schema_v1) {
    res.error = "Unsupported replay schema '" + schema_val->asString() +
                "' (expected '" + k_input_replay_schema_v1 + "')";
    return res;
  }
  res.script.schema = schema_val->asString();

  if (const JsonValue* name_val = findField(root, "name")) {
    if (!name_val->isString()) {
      res.error = "'name' must be a string";
      return res;
    }
    res.script.name = name_val->asString();
  }

  if (const JsonValue* res_val = findField(root, "resolution")) {
    if (!res_val->isArray() || res_val->asArray().size() != 2 ||
        !res_val->asArray()[0].isNumber() ||
        !res_val->asArray()[1].isNumber()) {
      res.error = "'resolution' must be [width, height]";
      return res;
    }
    const int w = static_cast<int>(std::llround(res_val->asArray()[0].asNumber()));
    const int h = static_cast<int>(std::llround(res_val->asArray()[1].asNumber()));
    if (w < 16 || h < 16 || w > 16384 || h > 16384) {
      res.error = "'resolution' dimensions out of range";
      return res;
    }
    res.script.resolution_w = w;
    res.script.resolution_h = h;
  }

  bool has_explicit_end = false;
  if (const JsonValue* timing_val = findField(root, "timing")) {
    if (!timing_val->isObject()) {
      res.error = "'timing' must be an object";
      return res;
    }
    const JsonObject& timing = timing_val->asObject();
    if (const JsonValue* mode_val = findField(timing, "mode")) {
      if (!mode_val->isString()) {
        res.error = "'timing.mode' must be a string";
        return res;
      }
      const std::string mode = toLowerAscii(mode_val->asString());
      if (mode == "seconds") {
        res.script.timing_mode = ReplayTimingMode::Seconds;
      } else if (mode == "frames") {
        res.script.timing_mode = ReplayTimingMode::Frames;
      } else {
        res.error = "Unsupported timing.mode '" + mode_val->asString() + "'";
        return res;
      }
    }
    if (const JsonValue* dt_val = findField(timing, "fixed_dt")) {
      if (!dt_val->isNumber() || dt_val->asNumber() <= 0.0) {
        res.error = "'timing.fixed_dt' must be a positive number";
        return res;
      }
      res.script.fixed_dt = dt_val->asNumber();
    }
    if (const JsonValue* wait_val = findField(timing, "startup_wait_s")) {
      if (!wait_val->isNumber() || wait_val->asNumber() < 0.0) {
        res.error = "'timing.startup_wait_s' must be non-negative";
        return res;
      }
      res.script.startup_wait_s = wait_val->asNumber();
    }
    if (const JsonValue* end_val = findField(timing, "end_at_s")) {
      if (!end_val->isNumber() || end_val->asNumber() < 0.0) {
        res.error = "'timing.end_at_s' must be non-negative";
        return res;
      }
      res.script.end_at_s = end_val->asNumber();
      has_explicit_end = true;
    }
  }

  if (fixed_dt_override > 0.0) {
    res.script.fixed_dt = fixed_dt_override;
  }

  if (const JsonValue* tel_val = findField(root, "telemetry")) {
    if (!tel_val->isObject()) {
      res.error = "'telemetry' must be an object";
      return res;
    }
    const JsonObject& tel = tel_val->asObject();
    if (const JsonValue* every_val = findField(tel, "sample_every_n_frames")) {
      if (!every_val->isNumber() || every_val->asNumber() < 0.0) {
        res.error = "'telemetry.sample_every_n_frames' must be non-negative";
        return res;
      }
      res.script.telemetry.sample_every_n_frames =
          static_cast<uint32_t>(std::llround(every_val->asNumber()));
    }
    if (const JsonValue* watch_val = findField(tel, "watch_entities")) {
      if (!watch_val->isArray()) {
        res.error = "'telemetry.watch_entities' must be an array of strings";
        return res;
      }
      for (const JsonValue& item : watch_val->asArray()) {
        if (!item.isString()) {
          res.error = "'telemetry.watch_entities' entries must be strings";
          return res;
        }
        res.script.telemetry.watch_entities.push_back(item.asString());
      }
    }
  }

  const JsonValue* events_val = findField(root, "events");
  if (events_val == nullptr || !events_val->isArray()) {
    res.error = "Missing or non-array 'events' field";
    return res;
  }

  uint64_t order_counter = 0;
  double max_action_time = 0.0;
  auto push_action = [&](ReplayAction action) {
    action.order = order_counter++;
    action.at_frame = timeToFrame(action.at_s, res.script.fixed_dt);
    if (action.at_s > max_action_time) {
      max_action_time = action.at_s;
    }
    res.script.actions.push_back(std::move(action));
  };

  for (size_t idx = 0; idx < events_val->asArray().size(); ++idx) {
    const JsonValue& ev_val = events_val->asArray()[idx];
    if (!ev_val.isObject()) {
      res.error = "Event " + std::to_string(idx) + " must be an object";
      return res;
    }
    const JsonObject& ev = ev_val.asObject();

    const JsonValue* type_val = findField(ev, "type");
    if (type_val == nullptr || !type_val->isString()) {
      res.error = "Event " + std::to_string(idx) + " missing string 'type'";
      return res;
    }
    const std::string ev_type = toLowerAscii(type_val->asString());

    double at_s = 0.0;
    const JsonValue* at_s_val = findField(ev, "at_s");
    const JsonValue* at_frame_val = findField(ev, "at_frame");
    if (res.script.timing_mode == ReplayTimingMode::Frames) {
      if (at_frame_val != nullptr && at_frame_val->isNumber()) {
        if (at_frame_val->asNumber() < 0.0) {
          res.error =
              "Event " + std::to_string(idx) + " has negative 'at_frame'";
          return res;
        }
        at_s = at_frame_val->asNumber() * res.script.fixed_dt;
      } else if (at_s_val != nullptr && at_s_val->isNumber()) {
        if (at_s_val->asNumber() < 0.0) {
          res.error = "Event " + std::to_string(idx) + " has negative 'at_s'";
          return res;
        }
        at_s = at_s_val->asNumber();
      } else {
        res.error = "Event " + std::to_string(idx) + " missing 'at_frame'";
        return res;
      }
    } else {
      if (at_s_val != nullptr && at_s_val->isNumber()) {
        if (at_s_val->asNumber() < 0.0) {
          res.error = "Event " + std::to_string(idx) + " has negative 'at_s'";
          return res;
        }
        at_s = at_s_val->asNumber();
      } else if (at_frame_val != nullptr && at_frame_val->isNumber()) {
        if (at_frame_val->asNumber() < 0.0) {
          res.error =
              "Event " + std::to_string(idx) + " has negative 'at_frame'";
          return res;
        }
        at_s = at_frame_val->asNumber() * res.script.fixed_dt;
      } else {
        res.error = "Event " + std::to_string(idx) + " missing 'at_s'";
        return res;
      }
    }
    at_s += res.script.startup_wait_s;

    bool target_match = true;
    if (!eventTargetsMatch(ev, target_name, target_match, res.error)) {
      res.error = "Event " + std::to_string(idx) + ": " + res.error;
      return res;
    }

    auto read_xy = [&](const JsonObject& obj, float& ox, float& oy,
                       bool required) -> bool {
      const JsonValue* xv = findField(obj, "x");
      const JsonValue* yv = findField(obj, "y");
      if (xv == nullptr && yv == nullptr) {
        if (required) {
          res.error = "Event " + std::to_string(idx) + " missing 'x'/'y'";
          return false;
        }
        return true;
      }
      if (xv == nullptr || yv == nullptr || !xv->isNumber() || !yv->isNumber()) {
        res.error =
            "Event " + std::to_string(idx) + " requires numeric 'x' and 'y'";
        return false;
      }
      ox = clamp01(xv->asNumber());
      oy = clamp01(yv->asNumber());
      return true;
    };

    auto read_button = [&](const JsonObject& obj, ReplayMouseButton& out_btn,
                           bool allow_none,
                           ReplayMouseButton fallback) -> bool {
      const JsonValue* bv = findField(obj, "button");
      if (bv == nullptr || bv->isNull()) {
        out_btn = fallback;
        return true;
      }
      if (!bv->isString()) {
        res.error = "Event " + std::to_string(idx) + " 'button' must be string";
        return false;
      }
      const std::string lower = toLowerAscii(bv->asString());
      if (allow_none && lower == "none") {
        out_btn = ReplayMouseButton::None;
        return true;
      }
      const ReplayMouseButton parsed = parseReplayMouseButton(lower);
      if (parsed == ReplayMouseButton::None) {
        res.error = "Event " + std::to_string(idx) + " unknown button '" +
                    bv->asString() + "'";
        return false;
      }
      out_btn = parsed;
      return true;
    };

    auto read_nonneg_ms = [&](const char* field_name, double fallback_ms,
                              bool required, double& out_ms) -> bool {
      const JsonValue* v = findField(ev, field_name);
      if (v == nullptr || v->isNull()) {
        if (required) {
          res.error = "Event " + std::to_string(idx) + " missing '" +
                      field_name + "'";
          return false;
        }
        out_ms = fallback_ms;
        return true;
      }
      if (!v->isNumber() || v->asNumber() < 0.0) {
        res.error = "Event " + std::to_string(idx) + " '" + field_name +
                    "' must be non-negative number";
        return false;
      }
      out_ms = v->asNumber();
      return true;
    };

    if (ev_type == "mouse_move") {
      float x = 0.5f;
      float y = 0.5f;
      if (!read_xy(ev, x, y, true)) return res;
      if (target_match) {
        ReplayAction a{};
        a.at_s = at_s;
        a.type = ReplayActionType::MouseMove;
        a.x = x;
        a.y = y;
        push_action(std::move(a));
      }
    } else if (ev_type == "mouse_move_rel") {
      const JsonValue* dxv = findField(ev, "dx");
      const JsonValue* dyv = findField(ev, "dy");
      if (dxv == nullptr || dyv == nullptr || !dxv->isNumber() ||
          !dyv->asNumber()) {
        res.error =
            "Event " + std::to_string(idx) + " requires numeric 'dx' and 'dy'";
        return res;
      }
      int steps = 1;
      if (const JsonValue* sv = findField(ev, "steps")) {
        if (!sv->isNumber() || sv->asNumber() < 1.0) {
          res.error = "Event " + std::to_string(idx) +
                      " 'steps' must be integer >= 1";
          return res;
        }
        steps = static_cast<int>(std::llround(sv->asNumber()));
      }
      if (target_match) {
        const double total_dx = dxv->asNumber();
        const double total_dy = dyv->asNumber();
        double prev_x = 0.0;
        double prev_y = 0.0;
        for (int s = 1; s <= steps; ++s) {
          const double cur_x = total_dx * (static_cast<double>(s) / steps);
          const double cur_y = total_dy * (static_cast<double>(s) / steps);
          ReplayAction a{};
          a.at_s = at_s + static_cast<double>(s - 1) * res.script.fixed_dt;
          a.type = ReplayActionType::MouseMoveRel;
          a.dx = static_cast<float>(cur_x - prev_x);
          a.dy = static_cast<float>(cur_y - prev_y);
          prev_x = cur_x;
          prev_y = cur_y;
          push_action(std::move(a));
        }
      }
    } else if (ev_type == "mouse_down" || ev_type == "mouse_up") {
      ReplayMouseButton btn = ReplayMouseButton::Left;
      if (!read_button(ev, btn, false, ReplayMouseButton::Left)) return res;
      const bool has_xy =
          findField(ev, "x") != nullptr || findField(ev, "y") != nullptr;
      float x = 0.5f;
      float y = 0.5f;
      if (!read_xy(ev, x, y, false)) return res;
      if (target_match) {
        if (has_xy) {
          ReplayAction mv{};
          mv.at_s = at_s;
          mv.type = ReplayActionType::MouseMove;
          mv.x = x;
          mv.y = y;
          push_action(std::move(mv));
        }
        ReplayAction a{};
        a.at_s = at_s;
        a.type = (ev_type == "mouse_down") ? ReplayActionType::MouseButtonDown
                                           : ReplayActionType::MouseButtonUp;
        a.button = btn;
        a.x = x;
        a.y = y;
        push_action(std::move(a));
      }
    } else if (ev_type == "mouse_click" || ev_type == "mouse_hold") {
      ReplayMouseButton btn = ReplayMouseButton::Left;
      if (!read_button(ev, btn, false, ReplayMouseButton::Left)) return res;
      float x = 0.5f;
      float y = 0.5f;
      if (!read_xy(ev, x, y, true)) return res;
      double hold_ms = 60.0;
      if (!read_nonneg_ms("hold_ms", 60.0, ev_type == "mouse_hold", hold_ms)) {
        return res;
      }
      if (target_match) {
        ReplayAction mv{};
        mv.at_s = at_s;
        mv.type = ReplayActionType::MouseMove;
        mv.x = x;
        mv.y = y;
        push_action(std::move(mv));

        ReplayAction dn{};
        dn.at_s = at_s;
        dn.type = ReplayActionType::MouseButtonDown;
        dn.button = btn;
        dn.x = x;
        dn.y = y;
        push_action(std::move(dn));

        ReplayAction up{};
        up.at_s = at_s + hold_ms * 0.001;
        up.type = ReplayActionType::MouseButtonUp;
        up.button = btn;
        up.x = x;
        up.y = y;
        push_action(std::move(up));
      }
    } else if (ev_type == "mouse_guide") {
      float x = 0.5f;
      float y = 0.5f;
      if (!read_xy(ev, x, y, true)) return res;
      double ramp_ms = 150.0;
      double hold_ms = 0.0;
      if (!read_nonneg_ms("ramp_ms", 150.0, false, ramp_ms)) return res;
      if (!read_nonneg_ms("hold_ms", 0.0, true, hold_ms)) return res;
      ReplayMouseButton btn = ReplayMouseButton::None;
      if (!read_button(ev, btn, true, ReplayMouseButton::None)) return res;
      bool return_to_center = true;
      if (const JsonValue* rv = findField(ev, "return_to_center")) {
        if (!rv->isBool()) {
          res.error = "Event " + std::to_string(idx) +
                      " 'return_to_center' must be boolean";
          return res;
        }
        return_to_center = rv->asBool();
      }
      if (target_match) {
        const double ramp_s = ramp_ms * 0.001;
        const double hold_s = hold_ms * 0.001;
        const double tx = static_cast<double>(x) - 0.5;
        const double ty = static_cast<double>(y) - 0.5;
        const int ramp_steps =
            ramp_ms > 0.0 ? std::max(1, static_cast<int>(std::llround(ramp_ms / 16.6667))) : 1;

        ReplayAction start_mv{};
        start_mv.at_s = at_s;
        start_mv.type = ReplayActionType::MouseMove;
        start_mv.x = 0.5f;
        start_mv.y = 0.5f;
        push_action(std::move(start_mv));

        if (btn != ReplayMouseButton::None) {
          ReplayAction dn{};
          dn.at_s = at_s;
          dn.type = ReplayActionType::MouseButtonDown;
          dn.button = btn;
          dn.x = 0.5f;
          dn.y = 0.5f;
          push_action(std::move(dn));
        }

        double prev_x = 0.0;
        double prev_y = 0.0;
        for (int s = 1; s <= ramp_steps; ++s) {
          const double cur_x = tx * (static_cast<double>(s) / ramp_steps);
          const double cur_y = ty * (static_cast<double>(s) / ramp_steps);
          ReplayAction rel{};
          rel.at_s = at_s + (ramp_s * static_cast<double>(s - 1)) / ramp_steps;
          rel.type = ReplayActionType::MouseMoveRel;
          rel.dx = static_cast<float>(cur_x - prev_x);
          rel.dy = static_cast<float>(cur_y - prev_y);
          prev_x = cur_x;
          prev_y = cur_y;
          push_action(std::move(rel));
        }

        double end_t = at_s + ramp_s + hold_s;
        if (return_to_center) {
          double rprev_x = 0.0;
          double rprev_y = 0.0;
          for (int s = 1; s <= ramp_steps; ++s) {
            const double cur_x = -tx * (static_cast<double>(s) / ramp_steps);
            const double cur_y = -ty * (static_cast<double>(s) / ramp_steps);
            ReplayAction rel{};
            rel.at_s = end_t + (ramp_s * static_cast<double>(s - 1)) / ramp_steps;
            rel.type = ReplayActionType::MouseMoveRel;
            rel.dx = static_cast<float>(cur_x - rprev_x);
            rel.dy = static_cast<float>(cur_y - rprev_y);
            rprev_x = cur_x;
            rprev_y = cur_y;
            push_action(std::move(rel));
          }
          end_t += ramp_s;
        }

        if (btn != ReplayMouseButton::None) {
          ReplayAction up{};
          up.at_s = end_t;
          up.type = ReplayActionType::MouseButtonUp;
          up.button = btn;
          up.x = return_to_center ? 0.5f : x;
          up.y = return_to_center ? 0.5f : y;
          push_action(std::move(up));
        }
      }
    } else if (ev_type == "key_down" || ev_type == "key_up" ||
               ev_type == "key_press") {
      const JsonValue* kv = findField(ev, "key");
      if (kv == nullptr || !kv->isString()) {
        res.error =
            "Event " + std::to_string(idx) + " missing string 'key' field";
        return res;
      }
      const ReplayKey key = parseReplayKey(kv->asString());
      if (key == ReplayKey::None) {
        res.error = "Event " + std::to_string(idx) + " unknown key '" +
                    kv->asString() + "'";
        return res;
      }
      double hold_ms = 60.0;
      if (ev_type == "key_press") {
        if (!read_nonneg_ms("hold_ms", 60.0, false, hold_ms)) return res;
      }
      if (target_match) {
        if (ev_type == "key_down" || ev_type == "key_press") {
          ReplayAction dn{};
          dn.at_s = at_s;
          dn.type = ReplayActionType::KeyDown;
          dn.key = key;
          push_action(std::move(dn));
        }
        if (ev_type == "key_up" || ev_type == "key_press") {
          ReplayAction up{};
          up.at_s = ev_type == "key_press" ? (at_s + hold_ms * 0.001) : at_s;
          up.type = ReplayActionType::KeyUp;
          up.key = key;
          push_action(std::move(up));
        }
      }
    } else if (ev_type == "capture") {
      const JsonValue* idv = findField(ev, "id");
      if (idv == nullptr || !idv->isString() || idv->asString().empty()) {
        res.error =
            "Event " + std::to_string(idx) + " capture missing non-empty 'id'";
        return res;
      }
      std::vector<ReplayNormalizedRect> rects;
      if (!parseIgnoreRects(ev, rects, res.error)) {
        res.error = "Event " + std::to_string(idx) + ": " + res.error;
        return res;
      }
      if (target_match) {
        ReplayAction cap{};
        cap.at_s = at_s;
        cap.type = ReplayActionType::Capture;
        cap.id = idv->asString();
        cap.ignore_rects = std::move(rects);
        push_action(std::move(cap));
      }
    } else if (ev_type == "checkpoint") {
      const JsonValue* idv = findField(ev, "id");
      if (idv == nullptr || !idv->isString() || idv->asString().empty()) {
        res.error = "Event " + std::to_string(idx) +
                    " checkpoint missing non-empty 'id'";
        return res;
      }
      if (target_match) {
        ReplayAction cp{};
        cp.at_s = at_s;
        cp.type = ReplayActionType::Checkpoint;
        cp.id = idv->asString();
        push_action(std::move(cp));
      }
    } else {
      res.error = "Event " + std::to_string(idx) + " unknown type '" +
                  type_val->asString() + "'";
      return res;
    }
  }

  std::stable_sort(res.script.actions.begin(), res.script.actions.end(),
                   [](const ReplayAction& a, const ReplayAction& b) {
                     if (a.at_s != b.at_s) {
                       return a.at_s < b.at_s;
                     }
                     return a.order < b.order;
                   });

  if (!has_explicit_end) {
    res.script.end_at_s = max_action_time + 0.25;
  } else {
    res.script.end_at_s += res.script.startup_wait_s;
  }

  res.ok = true;
  return res;
}

InputReplayParseResult loadInputReplayFile(const std::filesystem::path& path,
                                           std::string_view target_name,
                                           double fixed_dt_override) {
  InputReplayParseResult res{};
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    res.error = "Failed to open replay script: " + path.generic_string();
    return res;
  }
  const std::string body((std::istreambuf_iterator<char>(in)),
                         std::istreambuf_iterator<char>());
  return parseInputReplayJson(body, target_name, fixed_dt_override);
}

InputReplayScheduler::InputReplayScheduler(InputReplayScript script)
    : m_script(std::move(script)) {}

void InputReplayScheduler::reset() {
  m_next_action = 0;
  m_frame_index = 0;
  m_elapsed_s = 0.0;
  m_cursor_x = 0.5f;
  m_cursor_y = 0.5f;
  m_buttons_mask = 0;
  m_keys_down.fill(false);
  m_finished = false;
}

bool InputReplayScheduler::isButtonDown(ReplayMouseButton button) const {
  return (m_buttons_mask & replayMouseButtonMask(button)) != 0;
}

bool InputReplayScheduler::isKeyDown(ReplayKey key) const {
  const size_t idx = static_cast<size_t>(key);
  return idx < m_keys_down.size() ? m_keys_down[idx] : false;
}

InputReplayFrameStep InputReplayScheduler::advance(double dt) {
  InputReplayFrameStep step{};
  const double safe_dt = dt > 0.0 ? dt : 0.0;
  step.frame_index = m_frame_index;
  step.elapsed_s = m_elapsed_s;

  const bool frame_based = (m_script.timing_mode == ReplayTimingMode::Frames) ||
                           (m_script.fixed_dt > 0.0 &&
                            std::fabs(safe_dt - m_script.fixed_dt) < 1e-6);

  while (m_next_action < m_script.actions.size()) {
    const ReplayAction& act = m_script.actions[m_next_action];
    const bool due = frame_based
                         ? (act.at_frame <= static_cast<int64_t>(m_frame_index))
                         : (act.at_s <= m_elapsed_s + 1e-9);
    if (!due) {
      break;
    }
    switch (act.type) {
      case ReplayActionType::MouseMove: {
        const float nx = clamp01(act.x);
        const float ny = clamp01(act.y);
        step.mouse_rel_norm_dx += (nx - m_cursor_x);
        step.mouse_rel_norm_dy += (ny - m_cursor_y);
        m_cursor_x = nx;
        m_cursor_y = ny;
        break;
      }
      case ReplayActionType::MouseMoveRel: {
        step.mouse_rel_norm_dx += act.dx;
        step.mouse_rel_norm_dy += act.dy;
        m_cursor_x = clamp01(static_cast<double>(m_cursor_x) + act.dx);
        m_cursor_y = clamp01(static_cast<double>(m_cursor_y) + act.dy);
        break;
      }
      case ReplayActionType::MouseButtonDown:
        m_buttons_mask |= replayMouseButtonMask(act.button);
        break;
      case ReplayActionType::MouseButtonUp:
        m_buttons_mask &= ~replayMouseButtonMask(act.button);
        break;
      case ReplayActionType::KeyDown:
        m_keys_down[static_cast<size_t>(act.key)] = true;
        break;
      case ReplayActionType::KeyUp:
        m_keys_down[static_cast<size_t>(act.key)] = false;
        break;
      case ReplayActionType::Capture:
      case ReplayActionType::Checkpoint:
        break;
    }
    step.actions.push_back(act);
    ++m_next_action;
  }

  step.cursor_norm_x = m_cursor_x;
  step.cursor_norm_y = m_cursor_y;
  step.buttons_mask = m_buttons_mask;
  step.keys_down = m_keys_down;

  const bool past_end = frame_based
                            ? (m_elapsed_s + 1e-9 >= m_script.end_at_s)
                            : (m_elapsed_s >= m_script.end_at_s);
  if (m_next_action >= m_script.actions.size() && past_end) {
    m_finished = true;
  }
  step.finished = m_finished;

  m_elapsed_s += safe_dt;
  ++m_frame_index;
  return step;
}

}  // namespace Blunder
