#include "runtime/function/slint/slint_binding_generator.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_set>

namespace Blunder {
namespace {

bool isIdentStart(char ch) {
  return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '_';
}

bool isIdentChar(char ch) {
  return isIdentStart(ch) || (ch >= '0' && ch <= '9') || ch == '-';
}

std::string trimCopy(std::string_view text) {
  std::size_t begin = 0;
  while (begin < text.size() &&
         (text[begin] == ' ' || text[begin] == '\t' || text[begin] == '\r' ||
          text[begin] == '\n')) {
    ++begin;
  }
  std::size_t end = text.size();
  while (end > begin &&
         (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r' ||
          text[end - 1] == '\n')) {
    --end;
  }
  return std::string(text.substr(begin, end - begin));
}

class SlintCursor {
 public:
  explicit SlintCursor(std::string_view text) : text_(text) {}

  std::size_t pos() const { return i_; }
  void seek(std::size_t pos) { i_ = pos; }
  bool eof() const { return i_ >= text_.size(); }
  std::string_view text() const { return text_; }

  void skip() {
    while (i_ < text_.size()) {
      const char ch = text_[i_];
      if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
        ++i_;
        continue;
      }
      if (ch == '/' && i_ + 1 < text_.size() && text_[i_ + 1] == '/') {
        i_ += 2;
        while (i_ < text_.size() && text_[i_] != '\n') {
          ++i_;
        }
        continue;
      }
      if (ch == '/' && i_ + 1 < text_.size() && text_[i_ + 1] == '*') {
        i_ += 2;
        while (i_ + 1 < text_.size() && !(text_[i_] == '*' && text_[i_ + 1] == '/')) {
          ++i_;
        }
        if (i_ + 1 < text_.size()) {
          i_ += 2;
        } else {
          i_ = text_.size();
        }
        continue;
      }
      break;
    }
  }

  char peek() {
    skip();
    return eof() ? '\0' : text_[i_];
  }

  bool consume(char ch) {
    if (peek() != ch) {
      return false;
    }
    ++i_;
    return true;
  }

  void advance() {
    if (i_ < text_.size()) {
      ++i_;
    }
  }

  bool readIdent(std::string& out) {
    skip();
    if (eof() || !isIdentStart(text_[i_])) {
      return false;
    }
    const std::size_t begin = i_;
    ++i_;
    while (i_ < text_.size() && isIdentChar(text_[i_])) {
      ++i_;
    }
    out.assign(text_.data() + begin, i_ - begin);
    return true;
  }

  bool consumeWord(std::string_view word) {
    const std::size_t save = i_;
    std::string ident;
    if (!readIdent(ident) || ident != word) {
      i_ = save;
      return false;
    }
    return true;
  }

  void skipString() {
    if (eof() || text_[i_] != '"') {
      return;
    }
    ++i_;
    while (i_ < text_.size()) {
      if (text_[i_] == '\\' && i_ + 1 < text_.size()) {
        if (text_[i_ + 1] == '{') {
          i_ += 2;
          int brace = 1;
          while (i_ < text_.size() && brace > 0) {
            if (text_[i_] == '"') {
              skipString();
              continue;
            }
            if (text_[i_] == '{') {
              ++brace;
            } else if (text_[i_] == '}') {
              --brace;
            }
            ++i_;
          }
          continue;
        }
        i_ += 2;
        continue;
      }
      if (text_[i_] == '"') {
        ++i_;
        return;
      }
      ++i_;
    }
  }

  void skipBraceBlock() {
    skip();
    if (!consume('{')) {
      return;
    }
    int depth = 1;
    while (i_ < text_.size() && depth > 0) {
      if (text_[i_] == '"') {
        skipString();
        continue;
      }
      if (text_[i_] == '/' && i_ + 1 < text_.size() &&
          (text_[i_ + 1] == '/' || text_[i_ + 1] == '*')) {
        skip();
        continue;
      }
      if (text_[i_] == '{') {
        ++depth;
      } else if (text_[i_] == '}') {
        --depth;
      }
      ++i_;
    }
  }

  void skipBracketBlock() {
    skip();
    if (!consume('[')) {
      return;
    }
    int depth = 1;
    while (i_ < text_.size() && depth > 0) {
      if (text_[i_] == '"') {
        skipString();
        continue;
      }
      if (text_[i_] == '/' && i_ + 1 < text_.size() &&
          (text_[i_ + 1] == '/' || text_[i_ + 1] == '*')) {
        skip();
        continue;
      }
      if (text_[i_] == '[') {
        ++depth;
      } else if (text_[i_] == ']') {
        --depth;
      }
      ++i_;
    }
  }

 private:
  std::string_view text_;
  std::size_t i_{0};
};

SlintValueKind classifySlintType(std::string_view type_name) {
  const std::string t = trimCopy(type_name);
  if (t == "bool") {
    return SlintValueKind::boolean;
  }
  if (t == "int") {
    return SlintValueKind::integer;
  }
  if (t == "float") {
    return SlintValueKind::floating;
  }
  if (t == "length") {
    return SlintValueKind::length;
  }
  if (t == "string") {
    return SlintValueKind::text;
  }
  if (t == "color") {
    return SlintValueKind::color;
  }
  return SlintValueKind::other;
}

std::string slintToCppIdent(std::string_view slint_name) {
  std::string out;
  out.reserve(slint_name.size());
  for (const char ch : slint_name) {
    out.push_back(ch == '-' ? '_' : ch);
  }
  static const std::unordered_set<std::string> k_cpp_keywords = {
      "alignas",   "alignof",  "and",      "and_eq",   "asm",       "auto",      "bitand",
      "bitor",     "bool",     "break",    "case",     "catch",     "char",      "char8_t",
      "char16_t",  "char32_t", "class",    "compl",    "concept",   "const",     "consteval",
      "constexpr", "constinit","const_cast","continue","co_await",  "co_return", "co_yield",
      "decltype",  "default",  "delete",   "do",       "double",    "dynamic_cast","else",
      "enum",      "explicit", "export",   "extern",   "false",     "float",     "for",
      "friend",    "goto",     "if",       "inline",   "int",       "long",      "mutable",
      "namespace", "new",      "noexcept", "not",      "not_eq",    "nullptr",   "operator",
      "or",        "or_eq",    "private",  "protected","public",    "register",  "reinterpret_cast",
      "requires",  "return",   "short",    "signed",   "sizeof",    "static",    "static_assert",
      "static_cast","struct",  "switch",   "template", "this",      "thread_local","throw",
      "true",      "try",      "typedef",  "typeid",   "typename",  "union",     "unsigned",
      "using",     "virtual",  "void",     "volatile", "wchar_t",   "while",     "xor",
      "xor_eq",
  };
  if (k_cpp_keywords.count(out) > 0) {
    out.push_back('_');
  }
  return out;
}

std::string slintToCsIdent(std::string_view slint_name) {
  std::string out;
  out.reserve(slint_name.size());
  bool upper_next = true;
  for (const char ch : slint_name) {
    if (ch == '-' || ch == '_') {
      upper_next = true;
      continue;
    }
    if (upper_next) {
      out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(ch))));
      upper_next = false;
    } else {
      out.push_back(ch);
    }
  }
  if (out.empty()) {
    out = "Value";
  }
  static const std::unordered_set<std::string> k_reserved_members = {
      "Fields",     "FieldCount",   "TwoWayFieldCount", "HasChanges",
      "IsTwoWay",   "PushChanges",  "PullTwoWay",       "MarkAllDirty",
      "ClearDirty", "ITransport",   "ITwoWaySource",    "Equals",
      "GetHashCode","GetType",      "ToString",
  };
  if (k_reserved_members.count(out) > 0) {
    out += "Value";
  }
  return out;
}

void skipToStatementEnd(SlintCursor& cursor) {
  int paren = 0;
  int bracket = 0;
  while (!cursor.eof()) {
    cursor.skip();
    if (cursor.eof()) {
      return;
    }
    const char ch = cursor.peek();
    if (ch == '"') {
      cursor.skipString();
      continue;
    }
    if (ch == '{' && paren == 0 && bracket == 0) {
      cursor.skipBraceBlock();
      cursor.consume(';');
      return;
    }
    if (ch == ';' && paren == 0 && bracket == 0) {
      cursor.consume(';');
      return;
    }
    if (ch == '}' && paren == 0 && bracket == 0) {
      return;
    }
    if (ch == '(') {
      ++paren;
    } else if (ch == ')' && paren > 0) {
      --paren;
    } else if (ch == '[') {
      ++bracket;
    } else if (ch == ']' && bracket > 0) {
      --bracket;
    }
    cursor.advance();
  }
}

bool parsePropertyDecl(SlintCursor& cursor, SlintPropertyDirection dir,
                       SlintBoundProperty& out_prop) {
  if (!cursor.consume('<')) {
    skipToStatementEnd(cursor);
    return false;
  }
  const std::size_t type_begin = cursor.pos();
  int angle = 1;
  while (!cursor.eof() && angle > 0) {
    const char ch = cursor.text()[cursor.pos()];
    if (ch == '<') {
      ++angle;
    } else if (ch == '>') {
      --angle;
      if (angle == 0) {
        break;
      }
    }
    cursor.advance();
  }
  const std::size_t type_end = cursor.pos();
  if (!cursor.consume('>')) {
    skipToStatementEnd(cursor);
    return false;
  }
  std::string prop_name;
  if (!cursor.readIdent(prop_name)) {
    skipToStatementEnd(cursor);
    return false;
  }
  std::string default_raw;
  cursor.skip();
  if (cursor.peek() == ':') {
    cursor.consume(':');
    const std::size_t val_begin = cursor.pos();
    int paren = 0;
    int bracket = 0;
    while (!cursor.eof()) {
      cursor.skip();
      if (cursor.eof()) {
        break;
      }
      const char ch = cursor.peek();
      if (ch == '"') {
        cursor.skipString();
        continue;
      }
      if (ch == '{' && paren == 0 && bracket == 0) {
        cursor.skipBraceBlock();
        cursor.consume(';');
        default_raw.clear();
        goto done;
      }
      if (ch == ';' && paren == 0 && bracket == 0) {
        const std::size_t val_end = cursor.pos();
        cursor.consume(';');
        default_raw = trimCopy(cursor.text().substr(val_begin, val_end - val_begin));
        goto done;
      }
      if (ch == '(') {
        ++paren;
      } else if (ch == ')' && paren > 0) {
        --paren;
      } else if (ch == '[') {
        ++bracket;
      } else if (ch == ']' && bracket > 0) {
        --bracket;
      }
      cursor.advance();
    }
  } else {
    skipToStatementEnd(cursor);
  }

done:
  out_prop.slint_name = prop_name;
  out_prop.cpp_name = slintToCppIdent(prop_name);
  out_prop.cs_name = slintToCsIdent(prop_name);
  out_prop.slint_type = trimCopy(cursor.text().substr(type_begin, type_end - type_begin));
  out_prop.kind = classifySlintType(out_prop.slint_type);
  out_prop.direction = dir;
  out_prop.default_raw = std::move(default_raw);
  return true;
}

void parseComponentBody(SlintCursor& cursor, SlintComponentSpec& spec) {
  if (!cursor.consume('{')) {
    return;
  }
  std::unordered_set<std::string> seen;
  while (!cursor.eof()) {
    cursor.skip();
    if (cursor.eof()) {
      return;
    }
    const char ch = cursor.peek();
    if (ch == '}') {
      cursor.consume('}');
      return;
    }
    if (ch == ';') {
      cursor.advance();
      continue;
    }
    if (ch == '"') {
      cursor.skipString();
      continue;
    }
    if (ch == '{') {
      cursor.skipBraceBlock();
      continue;
    }
    if (ch == '@') {
      cursor.advance();
      std::string ignored;
      cursor.readIdent(ignored);
      continue;
    }
    const std::size_t stmt_start = cursor.pos();
    std::string word;
    if (!cursor.readIdent(word)) {
      cursor.advance();
      continue;
    }
    if (word == "in" || word == "in-out" || word == "out" || word == "private" ||
        word == "public") {
      if (cursor.consumeWord("property")) {
        SlintPropertyDirection dir = SlintPropertyDirection::priv;
        if (word == "in") {
          dir = SlintPropertyDirection::in;
        } else if (word == "in-out") {
          dir = SlintPropertyDirection::in_out;
        } else if (word == "out") {
          dir = SlintPropertyDirection::out;
        }
        SlintBoundProperty prop;
        if (parsePropertyDecl(cursor, dir, prop) &&
            (dir == SlintPropertyDirection::in || dir == SlintPropertyDirection::in_out) &&
            seen.insert(prop.slint_name).second) {
          spec.properties.push_back(std::move(prop));
        }
        continue;
      }
      skipToStatementEnd(cursor);
      continue;
    }
    if (word == "property") {
      SlintBoundProperty ignored;
      parsePropertyDecl(cursor, SlintPropertyDirection::priv, ignored);
      continue;
    }
    if (word == "states" || word == "transitions") {
      cursor.skip();
      if (cursor.peek() == '[') {
        cursor.skipBracketBlock();
      } else {
        skipToStatementEnd(cursor);
      }
      continue;
    }
    if (word == "callback" || word == "function" || word == "pure" || word == "animate" ||
        word == "changed") {
      skipToStatementEnd(cursor);
      continue;
    }
    // Any other statement (child element, `if`, `for`, property assignment).
    skipToStatementEnd(cursor);
    if (cursor.pos() <= stmt_start) {
      cursor.advance();
    }
  }
}

bool parseBoolLiteral(std::string_view raw, bool& out) {
  const std::string t = trimCopy(raw);
  if (t == "true") {
    out = true;
    return true;
  }
  if (t == "false") {
    out = false;
    return true;
  }
  return false;
}

bool parseIntLiteral(std::string_view raw, int& out) {
  const std::string t = trimCopy(raw);
  if (t.empty()) {
    return false;
  }
  std::size_t idx = 0;
  if (t[idx] == '+' || t[idx] == '-') {
    ++idx;
  }
  if (idx >= t.size()) {
    return false;
  }
  for (; idx < t.size(); ++idx) {
    if (t[idx] < '0' || t[idx] > '9') {
      return false;
    }
  }
  try {
    std::size_t used = 0;
    out = std::stoi(t, &used);
    return used == t.size();
  } catch (...) {
    return false;
  }
}

bool parseFloatLiteral(std::string_view raw, bool allow_px, float& out) {
  std::string t = trimCopy(raw);
  if (allow_px && t.size() >= 2 && t.compare(t.size() - 2, 2, "px") == 0) {
    t.resize(t.size() - 2);
    t = trimCopy(t);
  } else if (allow_px) {
    // Require `px` or plain `0`.
    if (t != "0") {
      return false;
    }
  }
  if (t.empty()) {
    return false;
  }
  std::size_t idx = 0;
  if (t[idx] == '+' || t[idx] == '-') {
    ++idx;
  }
  if (idx >= t.size() || t[idx] < '0' || t[idx] > '9') {
    return false;
  }
  bool dot = false;
  for (; idx < t.size(); ++idx) {
    if (t[idx] == '.' && !dot) {
      dot = true;
      continue;
    }
    if (t[idx] < '0' || t[idx] > '9') {
      return false;
    }
  }
  try {
    std::size_t used = 0;
    out = std::stof(t, &used);
    return used == t.size() && std::isfinite(out);
  } catch (...) {
    return false;
  }
}

bool parseStringLiteral(std::string_view raw, std::string& out) {
  const std::string t = trimCopy(raw);
  if (t.size() < 2 || t.front() != '"' || t.back() != '"') {
    return false;
  }
  std::string decoded;
  for (std::size_t i = 1; i + 1 < t.size(); ++i) {
    if (t[i] == '\\' && i + 2 < t.size()) {
      const char next = t[i + 1];
      if (next == '{') {
        return false;  // String interpolation is not a constant literal.
      }
      if (next == 'n') {
        decoded.push_back('\n');
      } else if (next == 'r') {
        decoded.push_back('\r');
      } else if (next == 't') {
        decoded.push_back('\t');
      } else {
        decoded.push_back(next);
      }
      ++i;
      continue;
    }
    if (t[i] == '"') {
      return false;
    }
    decoded.push_back(t[i]);
  }
  out = std::move(decoded);
  return true;
}

bool parseHexByte(char hi, char lo, std::uint8_t& out) {
  auto nibble = [](char ch) -> int {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return 10 + (ch - 'a');
    if (ch >= 'A' && ch <= 'F') return 10 + (ch - 'A');
    return -1;
  };
  const int a = nibble(hi);
  const int b = nibble(lo);
  if (a < 0 || b < 0) {
    return false;
  }
  out = static_cast<std::uint8_t>((a << 4) | b);
  return true;
}

bool parseColorLiteral(std::string_view raw, std::uint32_t& out) {
  const std::string t = trimCopy(raw);
  if (t == "transparent") {
    out = 0x00000000u;
    return true;
  }
  if (t.empty() || t[0] != '#') {
    return false;
  }
  std::uint8_t r = 0, g = 0, b = 0, a = 0xFFu;
  if (t.size() == 7) {
    if (!parseHexByte(t[1], t[2], r) || !parseHexByte(t[3], t[4], g) ||
        !parseHexByte(t[5], t[6], b)) {
      return false;
    }
  } else if (t.size() == 9) {
    if (!parseHexByte(t[1], t[2], r) || !parseHexByte(t[3], t[4], g) ||
        !parseHexByte(t[5], t[6], b) || !parseHexByte(t[7], t[8], a)) {
      return false;
    }
  } else if (t.size() == 4) {
    if (!parseHexByte(t[1], t[1], r) || !parseHexByte(t[2], t[2], g) ||
        !parseHexByte(t[3], t[3], b)) {
      return false;
    }
  } else {
    return false;
  }
  out = (static_cast<std::uint32_t>(a) << 24) | (static_cast<std::uint32_t>(r) << 16) |
        (static_cast<std::uint32_t>(g) << 8) | static_cast<std::uint32_t>(b);
  return true;
}

std::string escapeLiteral(std::string_view s) {
  std::string out;
  out.reserve(s.size() + 2);
  out.push_back('"');
  for (const char ch : s) {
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
        out.push_back(ch);
        break;
    }
  }
  out.push_back('"');
  return out;
}

std::string formatFloatLiteral(float v) {
  if (!std::isfinite(v) || v == 0.0f) {
    return "0.0f";
  }
  std::ostringstream oss;
  oss << std::setprecision(7) << v;
  std::string text = oss.str();
  if (text.find('.') == std::string::npos && text.find('e') == std::string::npos &&
      text.find('E') == std::string::npos) {
    text += ".0";
  }
  text.push_back('f');
  return text;
}

std::string formatHexUint(std::uint32_t v, bool cs) {
  std::ostringstream oss;
  oss << "0x" << std::hex << std::uppercase << std::setw(8) << std::setfill('0') << v
      << (cs ? "u" : "u");
  return oss.str();
}

std::string cppFieldType(SlintValueKind kind) {
  switch (kind) {
    case SlintValueKind::boolean:
      return "bool";
    case SlintValueKind::integer:
      return "int";
    case SlintValueKind::floating:
    case SlintValueKind::length:
      return "float";
    case SlintValueKind::text:
      return "std::string";
    case SlintValueKind::color:
      return "std::uint32_t";
    default:
      return {};
  }
}

std::string csFieldType(SlintValueKind kind) {
  switch (kind) {
    case SlintValueKind::boolean:
      return "bool";
    case SlintValueKind::integer:
      return "int";
    case SlintValueKind::floating:
    case SlintValueKind::length:
      return "float";
    case SlintValueKind::text:
      return "string";
    case SlintValueKind::color:
      return "uint";
    default:
      return {};
  }
}

std::string cppDefaultInit(const SlintBoundProperty& prop) {
  switch (prop.kind) {
    case SlintValueKind::boolean: {
      bool b = false;
      parseBoolLiteral(prop.default_raw, b);
      return b ? "true" : "false";
    }
    case SlintValueKind::integer: {
      int v = 0;
      parseIntLiteral(prop.default_raw, v);
      return std::to_string(v);
    }
    case SlintValueKind::floating: {
      float v = 0.0f;
      parseFloatLiteral(prop.default_raw, false, v);
      return formatFloatLiteral(v);
    }
    case SlintValueKind::length: {
      float v = 0.0f;
      parseFloatLiteral(prop.default_raw, true, v);
      return formatFloatLiteral(v);
    }
    case SlintValueKind::text: {
      std::string s;
      if (parseStringLiteral(prop.default_raw, s)) {
        return escapeLiteral(s);
      }
      return "\"\"";
    }
    case SlintValueKind::color: {
      std::uint32_t c = 0u;
      parseColorLiteral(prop.default_raw, c);
      return formatHexUint(c, false);
    }
    default:
      return {};
  }
}

std::string csDefaultInit(const SlintBoundProperty& prop) {
  switch (prop.kind) {
    case SlintValueKind::boolean: {
      bool b = false;
      parseBoolLiteral(prop.default_raw, b);
      return b ? "true" : "false";
    }
    case SlintValueKind::integer: {
      int v = 0;
      parseIntLiteral(prop.default_raw, v);
      return std::to_string(v);
    }
    case SlintValueKind::floating: {
      float v = 0.0f;
      parseFloatLiteral(prop.default_raw, false, v);
      return formatFloatLiteral(v);
    }
    case SlintValueKind::length: {
      float v = 0.0f;
      parseFloatLiteral(prop.default_raw, true, v);
      return formatFloatLiteral(v);
    }
    case SlintValueKind::text: {
      std::string s;
      if (parseStringLiteral(prop.default_raw, s)) {
        return escapeLiteral(s);
      }
      return "\"\"";
    }
    case SlintValueKind::color: {
      std::uint32_t c = 0u;
      parseColorLiteral(prop.default_raw, c);
      return formatHexUint(c, true);
    }
    default:
      return {};
  }
}

std::string readTextFile(const std::filesystem::path& path, bool& ok) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    ok = false;
    return {};
  }
  std::ostringstream oss;
  oss << in.rdbuf();
  ok = true;
  return oss.str();
}

bool writeTextFileIfChanged(const std::filesystem::path& path, const std::string& content,
                            bool& wrote) {
  wrote = false;
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  if (ec) {
    return false;
  }
  bool existing_ok = false;
  const std::string existing = readTextFile(path, existing_ok);
  if (existing_ok && existing == content) {
    return true;
  }
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) {
    return false;
  }
  out.write(content.data(), static_cast<std::streamsize>(content.size()));
  if (!out) {
    return false;
  }
  wrote = true;
  return true;
}

std::string csBackingFieldName(const std::string& cs_name) {
  if (cs_name.empty()) {
    return "_value";
  }
  std::string out = "_";
  out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(cs_name[0]))));
  out.append(cs_name.substr(1));
  return out;
}

}  // namespace

bool slintValueKindIsBound(SlintValueKind kind) {
  return kind != SlintValueKind::other;
}

std::vector<SlintComponentSpec> parseSlintComponents(std::string_view source,
                                                     std::string_view source_filename) {
  std::vector<SlintComponentSpec> specs;
  SlintCursor cursor(source);
  while (!cursor.eof()) {
    cursor.skip();
    if (cursor.eof()) {
      break;
    }
    const char ch = cursor.peek();
    if (ch == '"') {
      cursor.skipString();
      continue;
    }
    if (ch == '{') {
      cursor.skipBraceBlock();
      continue;
    }
    std::string word;
    if (!cursor.readIdent(word)) {
      cursor.advance();
      continue;
    }
    if (word == "export") {
      if (cursor.consumeWord("component")) {
        std::string comp_name;
        if (!cursor.readIdent(comp_name)) {
          continue;
        }
        std::string base_type;
        if (cursor.consumeWord("inherits")) {
          cursor.readIdent(base_type);
        }
        SlintComponentSpec spec;
        spec.name = std::move(comp_name);
        spec.base_type = std::move(base_type);
        spec.source_file = std::string(source_filename);
        spec.exported = true;
        parseComponentBody(cursor, spec);
        specs.push_back(std::move(spec));
        continue;
      }
      if (cursor.consumeWord("struct") || cursor.consumeWord("global") ||
          cursor.consumeWord("enum")) {
        std::string ignored;
        cursor.readIdent(ignored);
        cursor.skipBraceBlock();
        continue;
      }
      if (cursor.peek() == '{') {
        cursor.skipBraceBlock();
        continue;
      }
      continue;
    }
    if (word == "component" || word == "struct" || word == "global" || word == "enum") {
      std::string ignored;
      cursor.readIdent(ignored);
      if (word == "component" && cursor.consumeWord("inherits")) {
        cursor.readIdent(ignored);
      }
      cursor.skipBraceBlock();
      continue;
    }
    if (word == "import") {
      skipToStatementEnd(cursor);
      continue;
    }
  }
  return specs;
}

std::string emitSlintCppBindingHeader(const std::vector<SlintComponentSpec>& components,
                                      std::string_view source_filename) {
  std::ostringstream out;
  out << "// Generated from " << source_filename << ". Do not edit by hand.\n";
  out << "// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.\n";
  out << "#pragma once\n\n";
  out << "#include \"runtime/function/slint/slint_binding_runtime.h\"\n\n";
  out << "#include <cstddef>\n";
  out << "#include <cstdint>\n";
  out << "#include <string>\n\n";
  out << "namespace Blunder::UiGenerated {\n\n";

  for (const SlintComponentSpec& comp : components) {
    std::vector<const SlintBoundProperty*> bound;
    std::size_t two_way_count = 0;
    for (const SlintBoundProperty& prop : comp.properties) {
      if (!slintValueKindIsBound(prop.kind)) {
        continue;
      }
      bound.push_back(&prop);
      if (prop.direction == SlintPropertyDirection::in_out) {
        ++two_way_count;
      }
    }

    out << "struct " << comp.name << "ViewModel {\n";
    out << "  static constexpr std::size_t k_property_count = " << bound.size() << ";\n";
    out << "  static constexpr std::size_t k_two_way_count = " << two_way_count << ";\n";
    for (const SlintBoundProperty* prop : bound) {
      out << "  " << cppFieldType(prop->kind) << " " << prop->cpp_name << "{"
          << cppDefaultInit(*prop) << "};\n";
    }
    out << "\n  bool operator==(const " << comp.name << "ViewModel&) const = default;\n";
    out << "};\n\n";

    out << "struct " << comp.name << "Binding {\n";
    out << "  " << comp.name << "ViewModel last{};\n";
    out << "  bool initialized{false};\n\n";
    out << "  void reset() {\n";
    out << "    last = {};\n";
    out << "    initialized = false;\n";
    out << "  }\n\n";

    // Pull: two-way (`in-out`) fields only, copy on change.
    out << "  template <typename Ui>\n";
    out << "  bool pull(const Ui& ui, " << comp.name << "ViewModel& vm) {\n";
    if (two_way_count == 0) {
      out << "    (void)ui;\n";
      out << "    (void)vm;\n";
      out << "    return false;\n";
    } else {
      out << "    if (!initialized) {\n";
      out << "      return false;\n";
      out << "    }\n";
      out << "    bool changed = false;\n";
      for (const SlintBoundProperty* prop : bound) {
        if (prop->direction != SlintPropertyDirection::in_out) {
          continue;
        }
        out << "    {\n";
        if (prop->kind == SlintValueKind::text) {
          out << "      const std::string cur = UiBinding::fromUiString(ui.get_" << prop->cpp_name
              << "());\n";
        } else if (prop->kind == SlintValueKind::color) {
          out << "      const std::uint32_t cur = UiBinding::fromUiColor(ui.get_" << prop->cpp_name
              << "());\n";
        } else {
          out << "      const " << cppFieldType(prop->kind) << " cur = ui.get_" << prop->cpp_name
              << "();\n";
        }
        out << "      if (!UiBinding::sameScalar(cur, last." << prop->cpp_name << ")) {\n";
        out << "        vm." << prop->cpp_name << " = cur;\n";
        out << "        last." << prop->cpp_name << " = cur;\n";
        out << "        changed = true;\n";
        out << "      }\n";
        out << "    }\n";
      }
      out << "    return changed;\n";
    }
    out << "  }\n\n";

    // Push: `in` and `in-out` fields, copy on change only.
    out << "  template <typename Ui>\n";
    out << "  bool push(const " << comp.name << "ViewModel& vm, Ui& ui) {\n";
    if (bound.empty()) {
      out << "    (void)vm;\n";
      out << "    (void)ui;\n";
      out << "    initialized = true;\n";
      out << "    return false;\n";
    } else {
      out << "    bool changed = false;\n";
      for (const SlintBoundProperty* prop : bound) {
        out << "    if (!initialized || !UiBinding::sameScalar(vm." << prop->cpp_name
            << ", last." << prop->cpp_name << ")) {\n";
        if (prop->kind == SlintValueKind::text) {
          out << "      ui.set_" << prop->cpp_name << "(UiBinding::toUiString(vm." << prop->cpp_name
              << "));\n";
        } else if (prop->kind == SlintValueKind::color) {
          out << "      ui.set_" << prop->cpp_name << "(UiBinding::toUiColor(vm." << prop->cpp_name
              << "));\n";
        } else {
          out << "      ui.set_" << prop->cpp_name << "(vm." << prop->cpp_name << ");\n";
        }
        out << "      last." << prop->cpp_name << " = vm." << prop->cpp_name << ";\n";
        out << "      changed = true;\n";
        out << "    }\n";
      }
      out << "    initialized = true;\n";
      out << "    return changed;\n";
    }
    out << "  }\n\n";

    // One-copy sync: pull user-edited two-way changes, then push changed ViewModel fields.
    out << "  template <typename Ui>\n";
    out << "  bool sync(" << comp.name << "ViewModel& vm, Ui& ui) {\n";
    out << "    bool changed = false;\n";
    out << "    changed |= pull(ui, vm);\n";
    out << "    changed |= push(vm, ui);\n";
    out << "    return changed;\n";
    out << "  }\n";
    out << "};\n\n";
  }

  out << "}  // namespace Blunder::UiGenerated\n";
  return out.str();
}

std::string emitSlintCSharpFace(const SlintComponentSpec& component) {
  std::vector<const SlintBoundProperty*> bound;
  std::size_t two_way_count = 0;
  for (const SlintBoundProperty& prop : component.properties) {
    if (!slintValueKindIsBound(prop.kind)) {
      continue;
    }
    bound.push_back(&prop);
    if (prop.direction == SlintPropertyDirection::in_out) {
      ++two_way_count;
    }
  }

  std::ostringstream out;
  out << "// <auto-generated>\n";
  out << "// Generated from " << component.source_file << ". Do not edit by hand.\n";
  out << "// </auto-generated>\n";
  out << "#nullable enable\n\n";
  out << "namespace Blunder.Ui;\n\n";
  out << "public sealed class " << component.name << "Face\n";
  out << "{\n";
  out << "    public interface ITransport\n";
  out << "    {\n";
  out << "        void SetBool(int fieldIndex, bool value);\n";
  out << "        void SetInt(int fieldIndex, int value);\n";
  out << "        void SetFloat(int fieldIndex, float value);\n";
  out << "        void SetString(int fieldIndex, string value);\n";
  out << "        void SetColor(int fieldIndex, uint argb);\n";
  out << "    }\n\n";

  out << "    public interface ITwoWaySource\n";
  out << "    {\n";
  out << "        bool TryGetBool(int fieldIndex, out bool value);\n";
  out << "        bool TryGetInt(int fieldIndex, out int value);\n";
  out << "        bool TryGetFloat(int fieldIndex, out float value);\n";
  out << "        bool TryGetString(int fieldIndex, out string value);\n";
  out << "        bool TryGetColor(int fieldIndex, out uint argb);\n";
  out << "    }\n\n";

  out << "    public static class Fields\n";
  out << "    {\n";
  for (std::size_t i = 0; i < bound.size(); ++i) {
    out << "        public const int " << bound[i]->cs_name << " = " << i << ";\n";
  }
  out << "    }\n\n";

  out << "    public const int FieldCount = " << bound.size() << ";\n";
  out << "    public const int TwoWayFieldCount = " << two_way_count << ";\n\n";

  out << "    public static bool IsTwoWay(int fieldIndex) => fieldIndex switch\n";
  out << "    {\n";
  for (std::size_t i = 0; i < bound.size(); ++i) {
    if (bound[i]->direction == SlintPropertyDirection::in_out) {
      out << "        Fields." << bound[i]->cs_name << " => true,\n";
    }
  }
  out << "        _ => false,\n";
  out << "    };\n\n";

  out << "    private readonly bool[] _blunderDirtyFlags = new bool[FieldCount];\n";
  out << "    private bool _blunderAnyDirty;\n\n";

  for (const SlintBoundProperty* prop : bound) {
    out << "    private " << csFieldType(prop->kind) << " " << csBackingFieldName(prop->cs_name)
        << " = " << csDefaultInit(*prop) << ";\n";
  }
  if (!bound.empty()) {
    out << "\n";
  }

  out << "    public bool HasChanges => _blunderAnyDirty;\n\n";

  for (std::size_t i = 0; i < bound.size(); ++i) {
    const SlintBoundProperty* prop = bound[i];
    const std::string backing = csBackingFieldName(prop->cs_name);
    out << "    public " << csFieldType(prop->kind) << " " << prop->cs_name << "\n";
    out << "    {\n";
    out << "        get => " << backing << ";\n";
    out << "        set\n";
    out << "        {\n";
    if (prop->kind == SlintValueKind::text) {
      out << "            value ??= string.Empty;\n";
      out << "            if (string.Equals(" << backing << ", value, System.StringComparison.Ordinal)) return;\n";
    } else if (prop->kind == SlintValueKind::floating || prop->kind == SlintValueKind::length) {
      out << "            if (" << backing << " == value || (float.IsNaN(" << backing
          << ") && float.IsNaN(value))) return;\n";
    } else {
      out << "            if (" << backing << " == value) return;\n";
    }
    out << "            " << backing << " = value;\n";
    out << "            _blunderDirtyFlags[" << i << "] = true;\n";
    out << "            _blunderAnyDirty = true;\n";
    out << "        }\n";
    out << "    }\n\n";
  }

  out << "    public void MarkAllDirty()\n";
  out << "    {\n";
  out << "        for (int i = 0; i < FieldCount; ++i)\n";
  out << "        {\n";
  out << "            _blunderDirtyFlags[i] = true;\n";
  out << "        }\n";
  out << "        _blunderAnyDirty = FieldCount > 0;\n";
  out << "    }\n\n";

  out << "    public void ClearDirty()\n";
  out << "    {\n";
  out << "        for (int i = 0; i < FieldCount; ++i)\n";
  out << "        {\n";
  out << "            _blunderDirtyFlags[i] = false;\n";
  out << "        }\n";
  out << "        _blunderAnyDirty = false;\n";
  out << "    }\n\n";

  out << "    public bool PushChanges(ITransport transport)\n";
  out << "    {\n";
  out << "        if (!_blunderAnyDirty)\n";
  out << "        {\n";
  out << "            return false;\n";
  out << "        }\n";
  out << "        bool pushed = false;\n";
  for (std::size_t i = 0; i < bound.size(); ++i) {
    const SlintBoundProperty* prop = bound[i];
    const std::string backing = csBackingFieldName(prop->cs_name);
    out << "        if (_blunderDirtyFlags[" << i << "])\n";
    out << "        {\n";
    switch (prop->kind) {
      case SlintValueKind::boolean:
        out << "            transport.SetBool(" << i << ", " << backing << ");\n";
        break;
      case SlintValueKind::integer:
        out << "            transport.SetInt(" << i << ", " << backing << ");\n";
        break;
      case SlintValueKind::floating:
      case SlintValueKind::length:
        out << "            transport.SetFloat(" << i << ", " << backing << ");\n";
        break;
      case SlintValueKind::text:
        out << "            transport.SetString(" << i << ", " << backing << ");\n";
        break;
      case SlintValueKind::color:
        out << "            transport.SetColor(" << i << ", " << backing << ");\n";
        break;
      default:
        break;
    }
    out << "            _blunderDirtyFlags[" << i << "] = false;\n";
    out << "            pushed = true;\n";
    out << "        }\n";
  }
  out << "        _blunderAnyDirty = false;\n";
  out << "        return pushed;\n";
  out << "    }\n\n";

  out << "    public bool PullTwoWay(ITwoWaySource source)\n";
  out << "    {\n";
  out << "        bool changed = false;\n";
  for (std::size_t i = 0; i < bound.size(); ++i) {
    const SlintBoundProperty* prop = bound[i];
    if (prop->direction != SlintPropertyDirection::in_out) {
      continue;
    }
    const std::string backing = csBackingFieldName(prop->cs_name);
    const std::string var = "v" + std::to_string(i);
    switch (prop->kind) {
      case SlintValueKind::boolean:
        out << "        if (source.TryGetBool(" << i << ", out bool " << var << ") && " << backing
            << " != " << var << ")\n";
        break;
      case SlintValueKind::integer:
        out << "        if (source.TryGetInt(" << i << ", out int " << var << ") && " << backing
            << " != " << var << ")\n";
        break;
      case SlintValueKind::floating:
      case SlintValueKind::length:
        out << "        if (source.TryGetFloat(" << i << ", out float " << var << ") && !("
            << backing << " == " << var << " || (float.IsNaN(" << backing << ") && float.IsNaN("
            << var << "))))\n";
        break;
      case SlintValueKind::text:
        out << "        if (source.TryGetString(" << i << ", out string " << var
            << ") && !string.Equals(" << backing << ", " << var
            << " ?? string.Empty, System.StringComparison.Ordinal))\n";
        break;
      case SlintValueKind::color:
        out << "        if (source.TryGetColor(" << i << ", out uint " << var << ") && " << backing
            << " != " << var << ")\n";
        break;
      default:
        continue;
    }
    out << "        {\n";
    if (prop->kind == SlintValueKind::text) {
      out << "            " << backing << " = " << var << " ?? string.Empty;\n";
    } else {
      out << "            " << backing << " = " << var << ";\n";
    }
    out << "            changed = true;\n";
    out << "        }\n";
  }
  out << "        return changed;\n";
  out << "    }\n";
  out << "}\n";
  return out.str();
}

std::string emitSlintCppUmbrellaHeader(const std::vector<std::string>& header_filenames) {
  std::ostringstream out;
  out << "// Generated umbrella header for Slint UI ViewModels and one-copy bindings.\n";
  out << "// Do not edit by hand.\n";
  out << "#pragma once\n\n";
  for (const std::string& header : header_filenames) {
    out << "#include \"runtime/function/slint/generated/" << header << "\"\n";
  }
  return out.str();
}

SlintGenerationResult generateSlintBindingsForFile(const std::filesystem::path& slint_file,
                                                   const std::filesystem::path& cpp_output_dir,
                                                   const std::filesystem::path& cs_output_dir) {
  return generateSlintBindingsForFiles({slint_file}, cpp_output_dir, cs_output_dir, false);
}

SlintGenerationResult generateSlintBindingsForFiles(
    const std::vector<std::filesystem::path>& slint_files,
    const std::filesystem::path& cpp_output_dir,
    const std::filesystem::path& cs_output_dir,
    bool write_umbrella_header) {
  SlintGenerationResult result;
  std::vector<std::string> headers;

  for (const std::filesystem::path& file : slint_files) {
    bool read_ok = false;
    const std::string source = readTextFile(file, read_ok);
    if (!read_ok) {
      result.error = "Failed to read " + file.string();
      return result;
    }
    const std::string filename = file.filename().string();
    const std::vector<SlintComponentSpec> components = parseSlintComponents(source, filename);
    if (components.empty()) {
      continue;
    }

    const std::string stem = file.stem().string();
    const std::string header_name = stem + "_viewmodel.gen.h";
    const std::filesystem::path header_path = cpp_output_dir / header_name;
    const std::string header_code = emitSlintCppBindingHeader(components, filename);
    bool wrote = false;
    if (!writeTextFileIfChanged(header_path, header_code, wrote)) {
      result.error = "Failed to write " + header_path.string();
      return result;
    }
    headers.push_back(header_name);
    if (wrote) {
      result.written_files.push_back(header_path);
    }

    for (const SlintComponentSpec& comp : components) {
      const std::filesystem::path cs_path = cs_output_dir / (comp.name + "Face.g.cs");
      const std::string cs_code = emitSlintCSharpFace(comp);
      bool cs_wrote = false;
      if (!writeTextFileIfChanged(cs_path, cs_code, cs_wrote)) {
        result.error = "Failed to write " + cs_path.string();
        return result;
      }
      if (cs_wrote) {
        result.written_files.push_back(cs_path);
      }
      result.components.push_back(comp);
    }
  }

  if (write_umbrella_header && !headers.empty()) {
    std::sort(headers.begin(), headers.end());
    const std::filesystem::path umbrella_path = cpp_output_dir / "ui_bindings.gen.h";
    const std::string umbrella_code = emitSlintCppUmbrellaHeader(headers);
    bool umbrella_wrote = false;
    if (!writeTextFileIfChanged(umbrella_path, umbrella_code, umbrella_wrote)) {
      result.error = "Failed to write " + umbrella_path.string();
      return result;
    }
    if (umbrella_wrote) {
      result.written_files.push_back(umbrella_path);
    }
  }

  result.ok = true;
  return result;
}

std::vector<std::filesystem::path> defaultSlintBindingFiles(
    const std::filesystem::path& slint_dir) {
  static constexpr const char* k_targets[] = {
      // Game window (HUD, title, pause, settings)
      "player_hud_window.slint",
      // Editor windows (docked panels, floating panels, project manager)
      "editor_window.slint",
      "floating_panel_window.slint",
      "project_manager.slint",
      // Editor panels and dialogs
      "animation_tree_canvas_panel.slint",
      "animation_window_panel.slint",
      "attachment_preview_card.slint",
      "browser_delete_dialog.slint",
      "camera_preview_panel.slint",
      "color_picker.slint",
      "console_panel.slint",
      "content_browser.slint",
      "detection_reimport_dialog.slint",
      "engine_open_progress_dialog.slint",
      "extension_panel.slint",
      "frame_timing_hud.slint",
      "hierarchy.slint",
      "history_panel.slint",
      "import_mesh_dialog.slint",
      "inspector_panel.slint",
      "open_dirty_scene_dialog.slint",
      "piercing_menu.slint",
      "play_dirty_scene_dialog.slint",
      "profiler_panel.slint",
      "slint_designer_inspector_panel.slint",
      "slint_preview_panel.slint",
      "transform_toolbar.slint",
      "viewport_projection_toggle.slint",
  };
  std::vector<std::filesystem::path> out;
  std::error_code ec;
  for (const char* name : k_targets) {
    const std::filesystem::path path = slint_dir / name;
    if (std::filesystem::is_regular_file(path, ec) && !ec) {
      out.push_back(path);
    }
  }
  return out;
}

bool resolveSlintBindingOutputDirs(const std::filesystem::path& slint_file,
                                   std::filesystem::path& out_cpp_dir,
                                   std::filesystem::path& out_cs_dir) {
  std::error_code ec;
  std::filesystem::path current = std::filesystem::weakly_canonical(slint_file.parent_path(), ec);
  if (ec) {
    current = slint_file.parent_path();
  }
  // Walk up to locate `engine/src/runtime/function/slint` and `engine/managed/Blunder.Api`.
  for (int depth = 0; depth < 8 && !current.empty(); ++depth) {
    const std::filesystem::path candidate_slint =
        current / "engine" / "src" / "runtime" / "function" / "slint";
    const std::filesystem::path candidate_api = current / "engine" / "managed" / "Blunder.Api";
    if (std::filesystem::is_directory(candidate_slint, ec) &&
        std::filesystem::is_directory(candidate_api, ec)) {
      out_cpp_dir = candidate_slint / "generated";
      out_cs_dir = candidate_api / "Generated" / "Ui";
      return true;
    }
    const std::filesystem::path parent = current.parent_path();
    if (parent == current) {
      break;
    }
    current = parent;
  }
  out_cpp_dir = slint_file.parent_path() / "generated";
  out_cs_dir = slint_file.parent_path() / "generated_cs";
  return false;
}

}  // namespace Blunder
