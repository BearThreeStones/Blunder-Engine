#include "runtime/function/slint/slint_designer.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>

namespace Blunder {
namespace {

constexpr const char* k_runtime_library[] = {"Rectangle", "Text", "FlexColumn", "FlexRow"};
constexpr const char* k_editor_ui[] = {
    "animation_tree_canvas_panel.slint",
    "animation_window_panel.slint",
    "attachment_preview_card.slint",
    "axis_number_field.slint",
    "browser_delete_dialog.slint",
    "camera_preview_panel.slint",
    "color_picker.slint",
    "console_panel.slint",
    "content_browser.slint",
    "detection_reimport_dialog.slint",
    "dock_chrome_icons.slint",
    "docking_panel.slint",
    "editor_controls.slint",
    "editor_icons.slint",
    "editor_theme.slint",
    "editor_window.slint",
    "engine_open_progress_dialog.slint",
    "extension_panel.slint",
    "floating_panel_window.slint",
    "frame_timing_hud.slint",
    "hierarchy.slint",
    "history_panel.slint",
    "import_mesh_dialog.slint",
    "inspector_color_cell.slint",
    "inspector_panel.slint",
    "inspector_scalar_row.slint",
    "open_dirty_scene_dialog.slint",
    "piercing_menu.slint",
    "play_dirty_scene_dialog.slint",
    "player_hud_window.slint",
    "profiler_panel.slint",
    "project_manager.slint",
    "slint_designer_inspector_panel.slint",
    "slint_preview_panel.slint",
    "transform_toolbar.slint",
    "viewport_projection_toggle.slint",
};

bool isIdentStart(char ch) {
  return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '_';
}

bool isIdentChar(char ch) { return isIdentStart(ch) || (ch >= '0' && ch <= '9') || ch == '-'; }

bool isUpperKind(std::string_view kind) {
  return !kind.empty() && kind[0] >= 'A' && kind[0] <= 'Z';
}

bool isLengthName(std::string_view name) {
  return name == "width" || name == "height" || name == "x" || name == "y" ||
         name == "preferred-width" || name == "preferred-height" || name == "spacing" ||
         name == "padding";
}

bool isLayoutKind(std::string_view kind) {
  return kind == "FlexboxLayout" || kind == "VerticalLayout" || kind == "HorizontalLayout" ||
         kind == "FlexColumn" || kind == "FlexRow";
}

bool isRowKindDefault(std::string_view kind) {
  return kind == "FlexboxLayout" || kind == "HorizontalLayout" || kind == "FlexRow";
}

bool isLayoutOnlyProperty(std::string_view name) {
  return name == "flex-direction" || name == "flex-wrap" || name == "spacing" ||
         name == "spacing-horizontal" || name == "spacing-vertical" || name == "padding" ||
         name == "padding-left" || name == "padding-right" || name == "padding-top" ||
         name == "padding-bottom" || name == "alignment" || name == "cross-axis-alignment" ||
         name == "cross-axis-line-alignment";
}

bool isKnownKind(std::string_view kind) {
  for (const char* name : k_runtime_library) {
    if (kind == name) {
      return true;
    }
  }
  return kind == "FlexboxLayout";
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

bool isValidSlintIdent(std::string_view text) {
  if (text.empty() || !isIdentStart(text[0])) {
    return false;
  }
  for (std::size_t i = 1; i < text.size(); ++i) {
    if (!isIdentChar(text[i])) {
      return false;
    }
  }
  return true;
}

bool isValidSlintTypeName(std::string_view text) {
  const std::string t = trimCopy(text);
  if (t.empty()) {
    return false;
  }
  if (t.front() == '[' && t.back() == ']') {
    return isValidSlintTypeName(std::string_view(t).substr(1, t.size() - 2));
  }
  return isValidSlintIdent(t);
}

bool isValidControlType(std::string_view text) {
  if (text.empty() || text[0] < 'A' || text[0] > 'Z') {
    return false;
  }
  for (std::size_t i = 1; i < text.size(); ++i) {
    const char ch = text[i];
    if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
          ch == '_')) {
      return false;
    }
  }
  return true;
}

std::string escapeSlintString(std::string_view text) {
  std::string out;
  out.reserve(text.size() + 2);
  out.push_back('"');
  for (const char ch : text) {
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

bool decodePlainSlintString(std::string_view raw, std::string& decoded) {
  const std::string t = trimCopy(raw);
  if (t.size() < 2 || t.front() != '"' || t.back() != '"') {
    return false;
  }
  std::string out;
  for (std::size_t i = 1; i + 1 < t.size(); ++i) {
    if (t[i] == '\\' && i + 2 < t.size()) {
      const char next = t[i + 1];
      if (next == '{') {
        return false;
      }
      if (next == 'n') {
        out.push_back('\n');
      } else if (next == 'r') {
        out.push_back('\r');
      } else if (next == 't') {
        out.push_back('\t');
      } else {
        out.push_back(next);
      }
      ++i;
      continue;
    }
    if (t[i] == '"') {
      return false;
    }
    out.push_back(t[i]);
  }
  decoded = std::move(out);
  return true;
}

struct Token {
  std::string text;
  bool ident{false};
  std::size_t begin{0};
  std::size_t end{0};
};

class Cursor {
 public:
  explicit Cursor(std::string_view text) : text_(text) {}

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

  bool readIdent(std::string& out, std::size_t* out_begin = nullptr,
                 std::size_t* out_end = nullptr) {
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
    if (out_begin) *out_begin = begin;
    if (out_end) *out_end = i_;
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

 private:
  std::string_view text_;
  std::size_t i_{0};
};

bool keywordSkips(std::string_view word) {
  return word == "states" || word == "transitions" || word == "animate" || word == "callback" ||
         word == "function" || word == "in" || word == "out" || word == "in-out" ||
         word == "private" || word == "public" || word == "property" || word == "export" ||
         word == "import" || word == "pure" || word == "changed";
}

void skipKeyword(Cursor& cursor, std::string_view word) {
  int paren = 0;
  int bracket = 0;
  const bool list = word == "states" || word == "transitions";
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
      cursor.skip();
      cursor.consume(';');
      return;
    }
    if (ch == ';' && paren == 0 && bracket == 0) {
      cursor.consume(';');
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
      if (list && bracket == 0 && paren == 0) {
        cursor.advance();
        return;
      }
    }
    cursor.advance();
  }
}

bool plainPx(std::string_view text, double& px) {
  const std::string trimmed = trimCopy(text);
  if (trimmed.size() < 3 || trimmed.compare(trimmed.size() - 2, 2, "px") != 0) {
    return false;
  }
  const std::string_view number(trimmed.data(), trimmed.size() - 2);
  if (number.empty()) {
    return false;
  }
  std::size_t index = 0;
  if (number[index] == '+') {
    ++index;
  }
  if (index >= number.size() || number[index] < '0' || number[index] > '9') {
    return false;
  }
  bool dot = false;
  for (; index < number.size(); ++index) {
    const char ch = number[index];
    if (ch == '.' && !dot) {
      dot = true;
      if (index + 1 >= number.size() || number[index + 1] < '0' || number[index + 1] > '9') {
        return false;
      }
      continue;
    }
    if (ch < '0' || ch > '9') {
      return false;
    }
  }
  try {
    std::size_t used = 0;
    px = std::stod(trimmed, &used);
    return used + 2 == trimmed.size();
  } catch (...) {
    return false;
  }
}

std::string labelFor(const std::string& name, const std::string& kind) {
  if (name.empty()) {
    return kind;
  }
  return name + ": " + kind;
}

std::string indentAt(std::string_view source, std::size_t pos) {
  std::size_t line = 0;
  if (pos < source.size()) {
    const std::size_t found = source.rfind('\n', pos);
    line = found == std::string_view::npos ? 0 : found + 1;
  }
  std::size_t end = line;
  while (end < source.size() && source[end] == ' ') {
    ++end;
  }
  return std::string(source.substr(line, end - line));
}

std::string newlineOf(std::string_view source) {
  return source.find("\r\n") == std::string_view::npos ? "\n" : "\r\n";
}

void rememberLength(DesignDocument& document, int parent, DesignLength length) {
  if (parent < 0 || parent >= static_cast<int>(document.nodes.size()) || length.name.empty()) {
    return;
  }
  DesignNode& node = document.nodes[parent];
  for (const DesignLength& existing : node.lengths) {
    if (existing.name == length.name) {
      return;
    }
  }
  node.lengths.push_back(std::move(length));
}

void recordProperty(Cursor& cursor, DesignDocument& document, int parent, const std::string& first,
                    std::size_t first_begin, std::size_t first_end) {
  const bool has_dir = (first == "in" || first == "in-out" || first == "out" ||
                        first == "private" || first == "public");
  bool saw_property = (first == "property");
  bool expect_name = saw_property;
  int angle = 0;
  int paren = 0;
  int bracket = 0;
  DesignProperty prop;
  prop.stmt_begin = first_begin;
  if (has_dir) {
    prop.direction = first;
    prop.in_out = (first == "in-out");
    prop.dir_begin = first_begin;
    prop.dir_end = first_end;
  } else {
    prop.dir_begin = first_begin;
    prop.dir_end = first_begin;
  }
  std::size_t type_open = 0;
  bool have_type = false;
  std::size_t value_begin = 0;
  bool have_value = false;
  bool plain_operator = false;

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
    if (ch == '{' && angle == 0 && paren == 0 && bracket == 0) {
      cursor.skipBraceBlock();
      cursor.skip();
      cursor.consume(';');
      prop.stmt_end = cursor.pos();
      if (saw_property && !prop.name.empty()) {
        if (!have_value) {
          DesignLength length;
          length.name = prop.name;
          length.text = "{...}";
          rememberLength(document, parent, length);
        }
        if (parent >= 0 && parent < static_cast<int>(document.nodes.size())) {
          document.nodes[parent].properties.push_back(std::move(prop));
        }
      }
      return;
    }
    if (ch == ';' && angle == 0 && paren == 0 && bracket == 0) {
      const std::size_t semi = cursor.pos();
      cursor.consume(';');
      prop.stmt_end = cursor.pos();
      if (saw_property && !prop.name.empty()) {
        DesignLength length;
        length.name = prop.name;
        if (have_value && value_begin <= semi) {
          std::size_t begin = value_begin;
          while (begin < semi && (cursor.text()[begin] == ' ' || cursor.text()[begin] == '\t' ||
                                  cursor.text()[begin] == '\r' || cursor.text()[begin] == '\n')) {
            ++begin;
          }
          length.text = trimCopy(cursor.text().substr(begin, semi - begin));
          length.value_begin = begin;
          length.value_end = begin + length.text.size();
          prop.has_default = true;
          prop.default_value = length.text;
          prop.default_begin = begin;
          prop.default_end = begin + length.text.size();
          if (plain_operator && plainPx(length.text, length.px) && isLengthName(prop.name)) {
            length.plain_px = true;
          }
        } else {
          prop.default_begin = semi;
          prop.default_end = semi;
        }
        rememberLength(document, parent, std::move(length));
        if (parent >= 0 && parent < static_cast<int>(document.nodes.size())) {
          document.nodes[parent].properties.push_back(std::move(prop));
        }
      }
      return;
    }
    if (!have_value && !prop.name.empty() && angle == 0 && paren == 0 && bracket == 0 &&
        ch == '<' && cursor.pos() + 2 < cursor.text().size() &&
        cursor.text()[cursor.pos() + 1] == '=' && cursor.text()[cursor.pos() + 2] == '>') {
      cursor.seek(cursor.pos() + 3);
      have_value = true;
      plain_operator = false;
      value_begin = cursor.pos();
      continue;
    }
    if (!have_value && ch == '<') {
      if (angle == 0 && saw_property && !have_type) {
        type_open = cursor.pos() + 1;
      }
      ++angle;
      expect_name = false;
      cursor.advance();
      continue;
    }
    if (!have_value && ch == '>' && angle > 0) {
      --angle;
      if (angle == 0 && saw_property) {
        if (!have_type && type_open <= cursor.pos()) {
          prop.type_begin = type_open;
          prop.type_end = cursor.pos();
          prop.type = trimCopy(cursor.text().substr(type_open, cursor.pos() - type_open));
          have_type = true;
        }
        expect_name = true;
      }
      cursor.advance();
      continue;
    }
    if (ch == '(') {
      ++paren;
      cursor.advance();
      continue;
    }
    if (ch == ')' && paren > 0) {
      --paren;
      cursor.advance();
      continue;
    }
    if (ch == '[') {
      ++bracket;
      cursor.advance();
      continue;
    }
    if (ch == ']' && bracket > 0) {
      --bracket;
      cursor.advance();
      continue;
    }
    std::string ident;
    std::size_t ident_begin = 0;
    std::size_t ident_end = 0;
    if (cursor.readIdent(ident, &ident_begin, &ident_end)) {
      if (!saw_property && ident == "property") {
        saw_property = true;
        expect_name = true;
      } else if (expect_name && angle == 0 && paren == 0 && bracket == 0) {
        prop.name = std::move(ident);
        prop.name_begin = ident_begin;
        prop.name_end = ident_end;
        expect_name = false;
      }
      continue;
    }
    if (!have_value && !prop.name.empty() && angle == 0 && paren == 0 && bracket == 0 &&
        ch == ':') {
      cursor.advance();
      have_value = true;
      plain_operator = true;
      value_begin = cursor.pos();
      continue;
    }
    cursor.advance();
  }
}

void parseBody(Cursor& cursor, DesignDocument& document, int self);

bool parseStatement(Cursor& cursor, DesignDocument& document, int parent) {
  const std::size_t before = cursor.pos();
  cursor.skip();
  if (cursor.eof() || cursor.peek() == '}') {
    return false;
  }
  if (cursor.peek() == '"') {
    cursor.skipString();
    return true;
  }
  if (cursor.peek() == '@') {
    cursor.advance();
    std::string ignored;
    cursor.readIdent(ignored);
    return cursor.pos() > before;
  }
  if (cursor.peek() == ';') {
    cursor.advance();
    return true;
  }
  std::string first;
  std::size_t first_begin = 0;
  std::size_t first_end = 0;
  if (!cursor.readIdent(first, &first_begin, &first_end)) {
    cursor.advance();
    return true;
  }
  if (keywordSkips(first)) {
    if (first == "property" || first == "in" || first == "out" || first == "in-out" ||
        first == "private" || first == "public") {
      recordProperty(cursor, document, parent, first, first_begin, first_end);
    } else {
      skipKeyword(cursor, first);
    }
    return true;
  }

  std::vector<Token> tokens;
  tokens.push_back(Token{first, true, first_begin, first_end});
  int paren = 0;
  int bracket = 0;
  while (!cursor.eof()) {
    cursor.skip();
    if (cursor.eof()) {
      return true;
    }
    const char ch = cursor.peek();
    if (ch == '"') {
      cursor.skipString();
      continue;
    }
    if (ch == '{' && paren == 0 && bracket == 0) {
      const Token* kind_tok = nullptr;
      for (auto it = tokens.rbegin(); it != tokens.rend(); ++it) {
        if (it->ident) {
          kind_tok = &(*it);
          break;
        }
      }
      if (kind_tok && isUpperKind(kind_tok->text)) {
        std::string name;
        std::size_t name_begin = 0;
        std::size_t name_end = 0;
        std::size_t name_assign_end = 0;
        for (std::size_t t = 0; t + 2 < tokens.size(); ++t) {
          if (tokens[t].ident && tokens[t + 1].text == ":=" && tokens[t + 2].ident &&
              tokens[t + 2].text == kind_tok->text) {
            name = tokens[t].text;
            name_begin = tokens[t].begin;
            name_end = tokens[t].end;
            name_assign_end = tokens[t + 2].begin;
          }
        }
        const std::size_t open = cursor.pos();
        cursor.consume('{');
        DesignNode node;
        node.id = static_cast<int>(document.nodes.size());
        node.parent = parent;
        node.depth = document.nodes[parent].depth + 1;
        node.kind = kind_tok->text;
        node.name = name;
        node.label = labelFor(name, kind_tok->text);
        node.layout = isLayoutKind(kind_tok->text);
        node.flex_row = isRowKindDefault(kind_tok->text);
        node.name_begin = name_begin;
        node.name_end = name_end;
        node.name_assign_end = name_assign_end;
        node.kind_begin = kind_tok->begin;
        node.kind_end = kind_tok->end;
        node.body_open = open;
        document.nodes.push_back(node);
        parseBody(cursor, document, node.id);
        return true;
      }
      cursor.skipBraceBlock();
      continue;
    }
    if (ch == ';' && paren == 0 && bracket == 0) {
      const std::size_t semi = cursor.pos();
      cursor.consume(';');
      if (tokens.size() >= 2 && tokens[0].ident &&
          (tokens[1].text == ":" || tokens[1].text == "<=>")) {
        const std::size_t raw_begin = tokens[1].end;
        const std::string raw = trimCopy(cursor.text().substr(raw_begin, semi - raw_begin));
        std::size_t local = 0;
        while (raw_begin + local < semi &&
               (cursor.text()[raw_begin + local] == ' ' ||
                cursor.text()[raw_begin + local] == '\t' ||
                cursor.text()[raw_begin + local] == '\r' ||
                cursor.text()[raw_begin + local] == '\n')) {
          ++local;
        }
        const std::size_t val_begin = raw_begin + local;
        const std::size_t val_end = val_begin + raw.size();
        if (parent >= 0 && parent < static_cast<int>(document.nodes.size()) &&
            document.nodes[parent].layout) {
          if (tokens[0].text == "flex-direction") {
            if (raw == "column" || raw == "column-reverse") {
              document.nodes[parent].flex_row = false;
            } else if (raw == "row" || raw == "row-reverse") {
              document.nodes[parent].flex_row = true;
            }
          }
          if (isLayoutOnlyProperty(tokens[0].text)) {
            document.nodes[parent].layout_prop_ranges.emplace_back(first_begin, semi + 1);
          }
        }
        if (isLengthName(tokens[0].text)) {
          DesignLength length;
          length.name = tokens[0].text;
          length.value_begin = val_begin;
          length.value_end = val_end;
          length.text = raw;
          if (tokens[1].text == ":" && plainPx(raw, length.px)) {
            length.plain_px = true;
          }
          rememberLength(document, parent, std::move(length));
        } else if (tokens[0].text == "text" && parent >= 0 &&
                   parent < static_cast<int>(document.nodes.size()) &&
                   !document.nodes[parent].text.present) {
          DesignText dt;
          dt.present = true;
          dt.raw = raw;
          dt.value_begin = val_begin;
          dt.value_end = val_end;
          if (tokens[1].text == ":" && decodePlainSlintString(raw, dt.value)) {
            dt.plain_string = true;
          } else {
            dt.value = raw;
          }
          document.nodes[parent].text = std::move(dt);
        }
      }
      return true;
    }
    if (ch == '(') {
      ++paren;
      cursor.advance();
      continue;
    }
    if (ch == ')' && paren > 0) {
      --paren;
      cursor.advance();
      continue;
    }
    if (ch == '[') {
      ++bracket;
      cursor.advance();
      continue;
    }
    if (ch == ']' && bracket > 0) {
      --bracket;
      cursor.advance();
      continue;
    }
    if (ch >= '0' && ch <= '9') {
      const std::size_t begin = cursor.pos();
      cursor.advance();
      while (!cursor.eof()) {
        const char digit = cursor.text()[cursor.pos()];
        if ((digit >= '0' && digit <= '9') || digit == '.') {
          cursor.advance();
          continue;
        }
        break;
      }
      tokens.push_back(Token{std::string(cursor.text().substr(begin, cursor.pos() - begin)), false,
                             begin, cursor.pos()});
      continue;
    }
    std::string ident;
    std::size_t ident_begin = 0;
    std::size_t ident_end = 0;
    if (cursor.readIdent(ident, &ident_begin, &ident_end)) {
      tokens.push_back(Token{ident, true, ident_begin, ident_end});
      continue;
    }
    if (ch == ':' && cursor.pos() + 1 < cursor.text().size() &&
        cursor.text()[cursor.pos() + 1] == '=') {
      const std::size_t begin = cursor.pos();
      cursor.advance();
      cursor.advance();
      tokens.push_back(Token{":=", false, begin, cursor.pos()});
      continue;
    }
    if (ch == '<' && cursor.pos() + 2 < cursor.text().size() &&
        cursor.text()[cursor.pos() + 1] == '=' && cursor.text()[cursor.pos() + 2] == '>') {
      const std::size_t begin = cursor.pos();
      cursor.seek(begin + 3);
      tokens.push_back(Token{"<=>", false, begin, cursor.pos()});
      continue;
    }
    const std::size_t begin = cursor.pos();
    cursor.advance();
    tokens.push_back(Token{std::string(1, ch), false, begin, cursor.pos()});
  }
  return true;
}

void parseBody(Cursor& cursor, DesignDocument& document, int self) {
  while (!cursor.eof()) {
    cursor.skip();
    if (cursor.eof()) {
      return;
    }
    if (cursor.peek() == '}') {
      document.nodes[self].body_close = cursor.pos();
      cursor.consume('}');
      return;
    }
    const std::size_t before = cursor.pos();
    parseStatement(cursor, document, self);
    if (cursor.pos() <= before) {
      cursor.advance();
    }
  }
}

struct RootCandidate {
  std::string name;
  std::string base;
  std::size_t name_begin{0};
  std::size_t name_end{0};
  std::size_t base_begin{0};
  std::size_t base_end{0};
  std::size_t open{0};
  bool exported{false};
  bool is_window{false};
};

bool findRootComponent(std::string_view source, RootCandidate& out) {
  Cursor cursor(source);
  std::vector<RootCandidate> candidates;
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
    bool exported = false;
    if (word == "export") {
      if (cursor.consumeWord("component")) {
        exported = true;
      } else if (cursor.consumeWord("struct") || cursor.consumeWord("global") ||
                 cursor.consumeWord("enum")) {
        std::string ignored;
        cursor.readIdent(ignored);
        cursor.skipBraceBlock();
        continue;
      } else {
        if (cursor.peek() == '{') {
          cursor.skipBraceBlock();
        }
        continue;
      }
    } else if (word != "component") {
      continue;
    }

    RootCandidate cand;
    cand.exported = exported;
    if (!cursor.readIdent(cand.name, &cand.name_begin, &cand.name_end)) {
      continue;
    }
    if (cursor.consumeWord("inherits")) {
      cursor.readIdent(cand.base, &cand.base_begin, &cand.base_end);
      cand.is_window = (cand.base == "Window");
    }
    cursor.skip();
    if (cursor.peek() == '{') {
      cand.open = cursor.pos();
      cursor.skipBraceBlock();
      candidates.push_back(std::move(cand));
    }
  }
  if (candidates.empty()) {
    return false;
  }
  // Prefer the first exported Window, then the last exported component, then the last component.
  for (const RootCandidate& c : candidates) {
    if (c.exported && c.is_window) {
      out = c;
      return true;
    }
  }
  for (auto it = candidates.rbegin(); it != candidates.rend(); ++it) {
    if (it->exported) {
      out = *it;
      return true;
    }
  }
  out = candidates.back();
  return true;
}

std::string formatPlainPx(double px) {
  if (!(px > 0.0)) {
    return "0px";
  }
  const double tenths = std::round(px * 10.0);
  const double whole = std::round(tenths / 10.0);
  if (std::abs(tenths - whole * 10.0) < 0.01) {
    return std::to_string(static_cast<long long>(std::llround(whole))) + "px";
  }
  std::ostringstream stream;
  stream.setf(std::ios::fixed);
  stream.precision(1);
  stream << (tenths / 10.0) << "px";
  return stream.str();
}

float designLengthPx(const DesignNode& node, std::string_view name, float fallback) {
  for (const DesignLength& length : node.lengths) {
    if (length.name == name && length.plain_px) {
      return static_cast<float>(length.px);
    }
  }
  return fallback;
}

bool designHasLength(const DesignNode& node, std::string_view name) {
  for (const DesignLength& length : node.lengths) {
    if (length.name == name) {
      return true;
    }
  }
  return false;
}

std::string designPx(float value) {
  if (!std::isfinite(value) || value <= 0.0f) {
    return "0px";
  }
  const double tenths = std::round(static_cast<double>(value) * 10.0);
  const double whole = std::round(tenths / 10.0);
  if (std::abs(tenths - whole * 10.0) < 0.01) {
    return std::to_string(static_cast<long long>(std::llround(whole))) + "px";
  }
  std::ostringstream stream;
  stream.setf(std::ios::fixed);
  stream.precision(1);
  stream << (tenths / 10.0) << "px";
  return stream.str();
}

bool defaultWriteAndVerify(const std::filesystem::path& path, std::string_view content,
                           std::string& error) {
  if (path.empty()) {
    error = "No target .slint file path.";
    return false;
  }
  std::error_code ec;
  if (std::filesystem::is_directory(path, ec)) {
    error = "Target path is a directory.";
    return false;
  }
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) {
    error = "Failed to open file for writing: " + path.string();
    return false;
  }
  out.write(content.data(), static_cast<std::streamsize>(content.size()));
  out.flush();
  if (!out) {
    error = "Failed to write file: " + path.string();
    return false;
  }
  out.close();

  std::ifstream in(path, std::ios::binary);
  if (!in) {
    error = "Failed to read back written file: " + path.string();
    return false;
  }
  std::ostringstream readback;
  readback << in.rdbuf();
  if (readback.str() != content) {
    error = "Written file readback mismatch: " + path.string();
    return false;
  }
  return true;
}

}  // namespace

DesignDocument parseDesignDocument(std::string_view source) {
  DesignDocument document;
  RootCandidate cand;
  if (!findRootComponent(source, cand)) {
    return document;
  }
  DesignNode root;
  root.id = 0;
  root.parent = -1;
  root.depth = 0;
  root.is_root = true;
  root.kind = cand.name;
  root.base_kind = cand.base;
  root.name = cand.name;
  root.label = cand.name;
  root.name_begin = cand.name_begin;
  root.name_end = cand.name_end;
  root.kind_begin = cand.base_begin;
  root.kind_end = cand.base_end;
  root.body_open = cand.open;
  document.nodes.push_back(root);
  Cursor cursor(source);
  cursor.seek(cand.open + 1);
  parseBody(cursor, document, 0);
  document.ok = true;
  return document;
}

bool designFileIsEditor(std::string_view filename) {
  return filename != "player_hud_window.slint";
}

bool designFileIsEditorUi(std::string_view filename) {
  for (const char* name : k_editor_ui) {
    if (filename == name) {
      return true;
    }
  }
  return false;
}

std::string designEmptyPageSource() {
  return "export component Page inherits Window {\n    background: #e7ebf0;\n}\n";
}

std::vector<std::string> designLibrary(std::string_view filename) {
  (void)filename;
  std::vector<std::string> names;
  for (const char* name : k_runtime_library) {
    names.emplace_back(name);
  }
  return names;
}

std::vector<int> designNodePath(const DesignDocument& document, int node) {
  std::vector<int> path;
  if (node < 0 || node >= static_cast<int>(document.nodes.size())) {
    return path;
  }
  while (node > 0) {
    const int parent = document.nodes[node].parent;
    int index = 0;
    for (const DesignNode& item : document.nodes) {
      if (item.parent == parent && item.id < node) {
        ++index;
      }
    }
    path.push_back(index);
    node = parent;
  }
  std::reverse(path.begin(), path.end());
  return path;
}

int designNodeAt(const DesignDocument& document, const std::vector<int>& path) {
  if (document.nodes.empty()) {
    return -1;
  }
  int current = 0;
  for (const int child_index : path) {
    int seen = 0;
    int found = -1;
    for (const DesignNode& item : document.nodes) {
      if (item.parent != current) {
        continue;
      }
      if (seen == child_index) {
        found = item.id;
        break;
      }
      ++seen;
    }
    if (found < 0) {
      return current;
    }
    current = found;
  }
  return current;
}

bool parseDesignNumber(std::string_view text, double& px) {
  std::size_t begin = 0;
  while (begin < text.size() &&
         (text[begin] == ' ' || text[begin] == '\t' || text[begin] == '\r' ||
          text[begin] == '\n')) {
    ++begin;
  }
  std::size_t end = text.size();
  while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r' ||
                         text[end - 1] == '\n')) {
    --end;
  }
  if (end - begin >= 2 && text.substr(end - 2, 2) == "px") {
    end -= 2;
    while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t')) {
      --end;
    }
  }
  if (begin >= end) {
    return false;
  }
  std::size_t index = begin;
  bool negative = false;
  if (text[index] == '+') {
    ++index;
  } else if (text[index] == '-') {
    negative = true;
    ++index;
  }
  if (index >= end || text[index] < '0' || text[index] > '9') {
    return false;
  }
  bool dot = false;
  for (; index < end; ++index) {
    const char ch = text[index];
    if (ch == '.' && !dot) {
      dot = true;
      if (index + 1 >= end || text[index + 1] < '0' || text[index + 1] > '9') {
        return false;
      }
      continue;
    }
    if (ch < '0' || ch > '9') {
      return false;
    }
  }
  try {
    std::size_t used = 0;
    const std::string number(text.substr(begin, end - begin));
    px = std::stod(number, &used);
    if (used != number.size()) {
      return false;
    }
  } catch (...) {
    return false;
  }
  if (negative || px < 0.0) {
    px = 0.0;
  }
  return true;
}

DesignEdit setDesignLength(std::string source, int node, int slot, double px) {
  DesignEdit edit;
  edit.source = std::move(source);
  edit.document = parseDesignDocument(edit.source);
  if (!edit.document.ok || node < 0 || node >= static_cast<int>(edit.document.nodes.size())) {
    return edit;
  }
  const std::vector<int> path = designNodePath(edit.document, node);
  const DesignNode& item = edit.document.nodes[node];
  if (slot < 0 || slot >= static_cast<int>(item.lengths.size()) || !item.lengths[slot].plain_px) {
    edit.selected = node;
    return edit;
  }
  const DesignLength& length = item.lengths[slot];
  if (length.value_end < length.value_begin || length.value_end > edit.source.size()) {
    edit.selected = node;
    return edit;
  }
  const std::string written = formatPlainPx(px);
  edit.source.replace(length.value_begin, length.value_end - length.value_begin, written);
  edit.document = parseDesignDocument(edit.source);
  edit.selected = designNodeAt(edit.document, path);
  edit.applied = true;
  return edit;
}

DesignEdit setDesignLayoutLength(std::string source, int node, std::string_view prop_name,
                                 double px) {
  DesignEdit edit;
  edit.source = std::move(source);
  edit.document = parseDesignDocument(edit.source);
  if (!edit.document.ok || node < 0 || node >= static_cast<int>(edit.document.nodes.size()) ||
      !isLengthName(prop_name)) {
    return edit;
  }
  const DesignNode& item = edit.document.nodes[node];
  for (int i = 0; i < static_cast<int>(item.lengths.size()); ++i) {
    if (item.lengths[i].name == prop_name) {
      return setDesignLength(std::move(edit.source), node, i, px);
    }
  }
  if (item.body_open >= edit.source.size()) {
    edit.selected = node;
    return edit;
  }
  const std::vector<int> path = designNodePath(edit.document, node);
  const std::string nl = newlineOf(edit.source);
  const std::string indent = indentAt(edit.source, item.body_open) + "    ";
  const std::string line = nl + indent + std::string(prop_name) + ": " + formatPlainPx(px) + ";";
  edit.source.insert(item.body_open + 1, line);
  edit.document = parseDesignDocument(edit.source);
  edit.selected = designNodeAt(edit.document, path);
  edit.applied = true;
  return edit;
}

DesignEdit setDesignControlName(std::string source, int node, std::string_view new_name) {
  DesignEdit edit;
  edit.source = std::move(source);
  edit.document = parseDesignDocument(edit.source);
  if (!edit.document.ok || node < 0 || node >= static_cast<int>(edit.document.nodes.size())) {
    return edit;
  }
  edit.selected = node;
  const std::string trimmed = trimCopy(new_name);
  const std::vector<int> path = designNodePath(edit.document, node);
  const DesignNode& item = edit.document.nodes[node];
  if (item.is_root) {
    if (!isValidControlType(trimmed) || item.name_end <= item.name_begin ||
        item.name_end > edit.source.size()) {
      return edit;
    }
    if (trimmed == item.name) {
      return edit;
    }
    edit.source.replace(item.name_begin, item.name_end - item.name_begin, trimmed);
  } else {
    if (!trimmed.empty() && !isValidSlintIdent(trimmed)) {
      return edit;
    }
    if (trimmed == item.name) {
      return edit;
    }
    if (!item.name.empty() && item.name_end > item.name_begin &&
        item.name_assign_end <= edit.source.size()) {
      if (trimmed.empty()) {
        edit.source.erase(item.name_begin, item.name_assign_end - item.name_begin);
      } else {
        edit.source.replace(item.name_begin, item.name_end - item.name_begin, trimmed);
      }
    } else if (!trimmed.empty() && item.kind_begin <= edit.source.size()) {
      edit.source.insert(item.kind_begin, trimmed + " := ");
    } else {
      return edit;
    }
  }
  edit.document = parseDesignDocument(edit.source);
  edit.selected = designNodeAt(edit.document, path);
  edit.applied = true;
  return edit;
}

DesignEdit setDesignControlType(std::string source, int node, std::string_view new_type) {
  DesignEdit edit;
  edit.source = std::move(source);
  edit.document = parseDesignDocument(edit.source);
  if (!edit.document.ok || node < 0 || node >= static_cast<int>(edit.document.nodes.size())) {
    return edit;
  }
  edit.selected = node;
  const std::string trimmed = trimCopy(new_type);
  if (!isValidControlType(trimmed)) {
    return edit;
  }
  const std::vector<int> path = designNodePath(edit.document, node);
  const DesignNode& item = edit.document.nodes[node];
  if (item.is_root) {
    if (item.base_kind == trimmed) {
      return edit;
    }
    if (item.kind_end > item.kind_begin && item.kind_end <= edit.source.size()) {
      edit.source.replace(item.kind_begin, item.kind_end - item.kind_begin, trimmed);
    } else if (item.name_end <= edit.source.size()) {
      edit.source.insert(item.name_end, " inherits " + trimmed);
    } else {
      return edit;
    }
  } else {
    if (item.kind == trimmed || item.kind_end <= item.kind_begin ||
        item.kind_end > edit.source.size()) {
      return edit;
    }
    edit.source.replace(item.kind_begin, item.kind_end - item.kind_begin, trimmed);
  }
  edit.document = parseDesignDocument(edit.source);
  edit.selected = designNodeAt(edit.document, path);
  edit.applied = true;
  return edit;
}

DesignEdit setDesignPropertyName(std::string source, int node, int prop_slot,
                                 std::string_view new_name) {
  DesignEdit edit;
  edit.source = std::move(source);
  edit.document = parseDesignDocument(edit.source);
  if (!edit.document.ok || node < 0 || node >= static_cast<int>(edit.document.nodes.size())) {
    return edit;
  }
  edit.selected = node;
  const std::string trimmed = trimCopy(new_name);
  if (!isValidSlintIdent(trimmed)) {
    return edit;
  }
  const DesignNode& item = edit.document.nodes[node];
  if (prop_slot < 0 || prop_slot >= static_cast<int>(item.properties.size())) {
    return edit;
  }
  const DesignProperty& prop = item.properties[prop_slot];
  if (prop.name == trimmed || prop.name_end <= prop.name_begin ||
      prop.name_end > edit.source.size()) {
    return edit;
  }
  for (int i = 0; i < static_cast<int>(item.properties.size()); ++i) {
    if (i != prop_slot && item.properties[i].name == trimmed) {
      return edit;
    }
  }
  const std::vector<int> path = designNodePath(edit.document, node);
  edit.source.replace(prop.name_begin, prop.name_end - prop.name_begin, trimmed);
  edit.document = parseDesignDocument(edit.source);
  edit.selected = designNodeAt(edit.document, path);
  edit.applied = true;
  return edit;
}

DesignEdit setDesignPropertyType(std::string source, int node, int prop_slot,
                                 std::string_view new_type) {
  DesignEdit edit;
  edit.source = std::move(source);
  edit.document = parseDesignDocument(edit.source);
  if (!edit.document.ok || node < 0 || node >= static_cast<int>(edit.document.nodes.size())) {
    return edit;
  }
  edit.selected = node;
  const std::string trimmed = trimCopy(new_type);
  if (!isValidSlintTypeName(trimmed)) {
    return edit;
  }
  const DesignNode& item = edit.document.nodes[node];
  if (prop_slot < 0 || prop_slot >= static_cast<int>(item.properties.size())) {
    return edit;
  }
  const DesignProperty& prop = item.properties[prop_slot];
  if (prop.type == trimmed || prop.type_end <= prop.type_begin ||
      prop.type_end > edit.source.size()) {
    return edit;
  }
  const std::vector<int> path = designNodePath(edit.document, node);
  edit.source.replace(prop.type_begin, prop.type_end - prop.type_begin, trimmed);
  edit.document = parseDesignDocument(edit.source);
  edit.selected = designNodeAt(edit.document, path);
  edit.applied = true;
  return edit;
}

DesignEdit setDesignPropertyDirection(std::string source, int node, int prop_slot,
                                      bool is_in_out) {
  DesignEdit edit;
  edit.source = std::move(source);
  edit.document = parseDesignDocument(edit.source);
  if (!edit.document.ok || node < 0 || node >= static_cast<int>(edit.document.nodes.size())) {
    return edit;
  }
  edit.selected = node;
  const DesignNode& item = edit.document.nodes[node];
  if (prop_slot < 0 || prop_slot >= static_cast<int>(item.properties.size())) {
    return edit;
  }
  const DesignProperty& prop = item.properties[prop_slot];
  const std::string target_dir = is_in_out ? "in-out" : "in";
  if (prop.direction == target_dir) {
    return edit;
  }
  const std::vector<int> path = designNodePath(edit.document, node);
  if (prop.dir_end > prop.dir_begin && prop.dir_end <= edit.source.size()) {
    edit.source.replace(prop.dir_begin, prop.dir_end - prop.dir_begin, target_dir);
  } else if (prop.dir_begin <= edit.source.size()) {
    edit.source.insert(prop.dir_begin, target_dir + " ");
  } else {
    return edit;
  }
  edit.document = parseDesignDocument(edit.source);
  edit.selected = designNodeAt(edit.document, path);
  edit.applied = true;
  return edit;
}

DesignEdit setDesignPropertyDefault(std::string source, int node, int prop_slot,
                                    std::string_view new_default) {
  DesignEdit edit;
  edit.source = std::move(source);
  edit.document = parseDesignDocument(edit.source);
  if (!edit.document.ok || node < 0 || node >= static_cast<int>(edit.document.nodes.size())) {
    return edit;
  }
  edit.selected = node;
  const DesignNode& item = edit.document.nodes[node];
  if (prop_slot < 0 || prop_slot >= static_cast<int>(item.properties.size())) {
    return edit;
  }
  const DesignProperty& prop = item.properties[prop_slot];
  const std::string trimmed = trimCopy(new_default);
  if (prop.has_default && prop.default_value == trimmed) {
    return edit;
  }
  if (!prop.has_default && trimmed.empty()) {
    return edit;
  }
  const std::vector<int> path = designNodePath(edit.document, node);
  if (prop.has_default) {
    if (prop.default_end < prop.default_begin || prop.default_end > edit.source.size()) {
      return edit;
    }
    if (trimmed.empty()) {
      // Remove `: <old_default>` back to `name_end`.
      if (prop.name_end <= prop.default_end) {
        edit.source.erase(prop.name_end, prop.default_end - prop.name_end);
      } else {
        return edit;
      }
    } else {
      edit.source.replace(prop.default_begin, prop.default_end - prop.default_begin, trimmed);
    }
  } else {
    if (prop.default_begin > edit.source.size()) {
      return edit;
    }
    edit.source.insert(prop.default_begin, ": " + trimmed);
  }
  edit.document = parseDesignDocument(edit.source);
  edit.selected = designNodeAt(edit.document, path);
  edit.applied = true;
  return edit;
}

DesignEdit setDesignControlText(std::string source, int node, std::string_view new_text) {
  DesignEdit edit;
  edit.source = std::move(source);
  edit.document = parseDesignDocument(edit.source);
  if (!edit.document.ok || node < 0 || node >= static_cast<int>(edit.document.nodes.size())) {
    return edit;
  }
  edit.selected = node;
  const std::vector<int> path = designNodePath(edit.document, node);
  const DesignNode& item = edit.document.nodes[node];
  const std::string literal = escapeSlintString(new_text);
  if (item.text.present) {
    if (item.text.raw == literal || item.text.value_end < item.text.value_begin ||
        item.text.value_end > edit.source.size()) {
      return edit;
    }
    edit.source.replace(item.text.value_begin, item.text.value_end - item.text.value_begin,
                        literal);
  } else {
    if (item.body_open >= edit.source.size()) {
      return edit;
    }
    const std::string nl = newlineOf(edit.source);
    const std::string indent = indentAt(edit.source, item.body_open) + "    ";
    edit.source.insert(item.body_open + 1, nl + indent + "text: " + literal + ";");
  }
  edit.document = parseDesignDocument(edit.source);
  edit.selected = designNodeAt(edit.document, path);
  edit.applied = true;
  return edit;
}

DesignEdit addDesignProperty(std::string source, int node, std::string_view name,
                             std::string_view type, bool is_in_out,
                             std::string_view default_value) {
  DesignEdit edit;
  edit.source = std::move(source);
  edit.document = parseDesignDocument(edit.source);
  if (!edit.document.ok || node < 0 || node >= static_cast<int>(edit.document.nodes.size())) {
    return edit;
  }
  edit.selected = node;
  const std::string clean_name = trimCopy(name);
  const std::string clean_type = trimCopy(type);
  const std::string clean_default = trimCopy(default_value);
  if (!isValidSlintIdent(clean_name) || !isValidSlintTypeName(clean_type)) {
    return edit;
  }
  const DesignNode& item = edit.document.nodes[node];
  for (const DesignProperty& existing : item.properties) {
    if (existing.name == clean_name) {
      return edit;
    }
  }
  if (item.body_open >= edit.source.size()) {
    return edit;
  }
  const std::vector<int> path = designNodePath(edit.document, node);
  const std::string nl = newlineOf(edit.source);
  const std::string indent = indentAt(edit.source, item.body_open) + "    ";
  std::string line = nl + indent + (is_in_out ? "in-out" : "in") + " property <" + clean_type +
                     "> " + clean_name;
  if (!clean_default.empty()) {
    line += ": " + clean_default;
  }
  line += ";";
  std::size_t insert_pos = item.body_open + 1;
  if (!item.properties.empty() && item.properties.back().stmt_end <= edit.source.size()) {
    insert_pos = item.properties.back().stmt_end;
  }
  edit.source.insert(insert_pos, line);
  edit.document = parseDesignDocument(edit.source);
  edit.selected = designNodeAt(edit.document, path);
  edit.applied = true;
  return edit;
}

DesignEdit insertDesignElement(std::string source, std::string_view filename, int selected_node,
                               std::string_view kind) {
  (void)filename;
  DesignEdit edit;
  edit.source = std::move(source);
  if (!isKnownKind(kind)) {
    edit.document = parseDesignDocument(edit.source);
    edit.selected = selected_node;
    return edit;
  }
  edit.document = parseDesignDocument(edit.source);
  if (!edit.document.ok || edit.document.nodes.empty()) {
    return edit;
  }
  int parent = 0;
  if (selected_node >= 0 && selected_node < static_cast<int>(edit.document.nodes.size()) &&
      edit.document.nodes[selected_node].layout) {
    parent = selected_node;
  }
  const DesignNode& host = edit.document.nodes[parent];
  if (host.body_close == 0 || host.body_close > edit.source.size()) {
    return edit;
  }
  const std::string nl = newlineOf(edit.source);
  const std::string parent_indent = indentAt(edit.source, host.body_open);
  const std::string indent = parent_indent + "    ";
  int width = 120;
  int height = 32;
  std::string emitted_kind(kind);
  std::string flex_direction;
  if (isLayoutKind(kind)) {
    width = 200;
    height = 80;
    if (kind == "FlexColumn") {
      emitted_kind = "FlexboxLayout";
      flex_direction = "column";
    } else if (kind == "FlexRow") {
      emitted_kind = "FlexboxLayout";
      flex_direction = "row";
    } else if (kind == "FlexboxLayout") {
      flex_direction = "row";
    }
  }
  std::string snippet = nl + indent + emitted_kind + " {" + nl;
  if (!flex_direction.empty()) {
    snippet += indent + "    flex-direction: " + flex_direction + ";" + nl;
    snippet += indent + "    flex-wrap: no-wrap;" + nl;
  }
  snippet += indent + "    width: " + std::to_string(width) + "px;" + nl + indent + "    height: " +
             std::to_string(height) + "px;" + nl;
  if (kind == "Text") {
    snippet += indent + "    text: \"Text\";" + nl;
    snippet += indent + "    color: #1a1d21;" + nl;
  }
  snippet += indent + "}" + nl + parent_indent;
  edit.source.insert(host.body_close, snippet);
  edit.document = parseDesignDocument(edit.source);
  const std::vector<int> parent_path = designNodePath(edit.document, parent);
  int child_count = 0;
  const int parent_now = designNodeAt(edit.document, parent_path);
  for (const DesignNode& item : edit.document.nodes) {
    if (item.parent == parent_now) {
      ++child_count;
    }
  }
  std::vector<int> selected_path = parent_path;
  if (child_count > 0) {
    selected_path.push_back(child_count - 1);
  }
  edit.selected = designNodeAt(edit.document, selected_path);
  edit.applied = edit.selected >= 0;
  return edit;
}

DesignCommitResult commitDesignEditAndGenerate(const std::filesystem::path& slint_file,
                                               DesignEdit edit,
                                               const DesignFileWriterFn& writer,
                                               const DesignGeneratorFn& generator) {
  DesignCommitResult result;
  result.edit = std::move(edit);
  if (!result.edit.applied) {
    result.error = "Edit was not applied.";
    return result;
  }
  if (slint_file.empty()) {
    result.error = "No target .slint file path.";
    return result;
  }
  std::string write_error;
  const bool wrote = writer ? writer(slint_file, result.edit.source, write_error)
                            : defaultWriteAndVerify(slint_file, result.edit.source, write_error);
  if (!wrote) {
    result.wrote = false;
    result.generated = false;
    result.error = write_error.empty() ? "Failed to write .slint file." : write_error;
    return result;
  }
  result.wrote = true;
  if (generator) {
    result.generation = generator(slint_file);
  } else {
    std::filesystem::path cpp_dir;
    std::filesystem::path cs_dir;
    resolveSlintBindingOutputDirs(slint_file, cpp_dir, cs_dir);
    result.generation = generateSlintBindingsForFile(slint_file, cpp_dir, cs_dir);
  }
  result.generated = result.generation.ok;
  if (!result.generated) {
    result.error = result.generation.error.empty() ? "Generator failed." : result.generation.error;
  }
  return result;
}

bool designDiskChanged(std::string_view baseline, std::string_view disk) { return baseline != disk; }

DesignInspectorField designInspectorLayoutField(std::string_view field) {
  if (field == "width") {
    return DesignInspectorField::layout_width;
  }
  if (field == "height") {
    return DesignInspectorField::layout_height;
  }
  if (field == "x") {
    return DesignInspectorField::layout_x;
  }
  if (field == "y") {
    return DesignInspectorField::layout_y;
  }
  return DesignInspectorField::none;
}

void syncDesignerInspectorViewModel(DesignInspectorSyncState& state, const DesignDocument& document,
                                    const DesignInspectorSelection& selection,
                                    int& selected_property, std::string_view inspector_status,
                                    UiGenerated::SlintDesignerInspectorPanelViewModel& vm) {
  const bool has_selection = selection.valid && document.ok && selection.node >= 0 &&
                             selection.node < static_cast<int>(document.nodes.size());
  DesignInspectorSelection effective_selection = has_selection ? selection : DesignInspectorSelection{};

  const bool selection_changed =
      !state.initialized || state.loaded_selection != effective_selection;
  DesignInspectorField refresh = state.pending_refresh;
  if (selection_changed) {
    refresh |= DesignInspectorField::all;
  }

  vm.designer_status_text = std::string(inspector_status);

  if (has_selection) {
    const DesignNode& node = document.nodes[static_cast<std::size_t>(effective_selection.node)];
    vm.designer_node_label = node.label;
    vm.designer_has_selection = true;
    vm.designer_property_count = static_cast<int>(node.properties.size());

    if (!selection_changed && state.initialized && state.loaded_property >= 0 &&
        selected_property == state.loaded_property &&
        vm.designer_property_index != state.loaded_property) {
      selected_property = vm.designer_property_index;
    }
    if (selected_property < 0 || selected_property >= static_cast<int>(node.properties.size())) {
      selected_property = 0;
    }
    const int effective_property = node.properties.empty() ? -1 : selected_property;
    if (selection_changed || state.loaded_property != effective_property) {
      refresh |= DesignInspectorField::property_all;
    }
    if (vm.designer_property_index != selected_property) {
      refresh |= DesignInspectorField::property_index;
    }
    vm.designer_has_property = !node.properties.empty();

    if (designInspectorHasField(refresh, DesignInspectorField::control_name)) {
      vm.designer_control_name = node.name;
    }
    if (designInspectorHasField(refresh, DesignInspectorField::control_type)) {
      vm.designer_control_type = node.is_root ? node.base_kind : node.kind;
    }
    if (designInspectorHasField(refresh, DesignInspectorField::property_index)) {
      vm.designer_property_index = selected_property;
    }
    if (!node.properties.empty()) {
      const DesignProperty& prop = node.properties[static_cast<std::size_t>(selected_property)];
      if (designInspectorHasField(refresh, DesignInspectorField::property_name)) {
        vm.designer_property_name = prop.name;
      }
      if (designInspectorHasField(refresh, DesignInspectorField::property_type)) {
        vm.designer_property_type = prop.type;
      }
      if (designInspectorHasField(refresh, DesignInspectorField::property_direction)) {
        vm.designer_prop_in_out = prop.in_out;
      }
      if (designInspectorHasField(refresh, DesignInspectorField::property_default)) {
        vm.designer_prop_default = prop.default_value;
      }
    } else {
      if (designInspectorHasField(refresh, DesignInspectorField::property_name)) {
        vm.designer_property_name.clear();
      }
      if (designInspectorHasField(refresh, DesignInspectorField::property_type)) {
        vm.designer_property_type.clear();
      }
      if (designInspectorHasField(refresh, DesignInspectorField::property_direction)) {
        vm.designer_prop_in_out = false;
      }
      if (designInspectorHasField(refresh, DesignInspectorField::property_default)) {
        vm.designer_prop_default.clear();
      }
    }
    if (designInspectorHasField(refresh, DesignInspectorField::layout_all)) {
      std::string width;
      std::string height;
      std::string x;
      std::string y;
      for (const DesignLength& length : node.lengths) {
        if (length.name == "width") width = length.text;
        if (length.name == "height") height = length.text;
        if (length.name == "x") x = length.text;
        if (length.name == "y") y = length.text;
      }
      if (designInspectorHasField(refresh, DesignInspectorField::layout_width)) {
        vm.designer_layout_width = width;
      }
      if (designInspectorHasField(refresh, DesignInspectorField::layout_height)) {
        vm.designer_layout_height = height;
      }
      if (designInspectorHasField(refresh, DesignInspectorField::layout_x)) {
        vm.designer_layout_x = x;
      }
      if (designInspectorHasField(refresh, DesignInspectorField::layout_y)) {
        vm.designer_layout_y = y;
      }
    }
    if (designInspectorHasField(refresh, DesignInspectorField::control_text)) {
      vm.designer_control_text = node.text.present ? node.text.value : std::string{};
    }
    state.loaded_property = effective_property;
  } else {
    vm.designer_node_label.clear();
    vm.designer_has_selection = false;
    vm.designer_has_property = false;
    vm.designer_property_count = 0;
    if (designInspectorHasField(refresh, DesignInspectorField::control_name)) {
      vm.designer_control_name.clear();
    }
    if (designInspectorHasField(refresh, DesignInspectorField::control_type)) {
      vm.designer_control_type.clear();
    }
    if (designInspectorHasField(refresh, DesignInspectorField::property_index)) {
      vm.designer_property_index = 0;
    }
    if (designInspectorHasField(refresh, DesignInspectorField::property_name)) {
      vm.designer_property_name.clear();
    }
    if (designInspectorHasField(refresh, DesignInspectorField::property_type)) {
      vm.designer_property_type.clear();
    }
    if (designInspectorHasField(refresh, DesignInspectorField::property_direction)) {
      vm.designer_prop_in_out = false;
    }
    if (designInspectorHasField(refresh, DesignInspectorField::property_default)) {
      vm.designer_prop_default.clear();
    }
    if (designInspectorHasField(refresh, DesignInspectorField::layout_width)) {
      vm.designer_layout_width.clear();
    }
    if (designInspectorHasField(refresh, DesignInspectorField::layout_height)) {
      vm.designer_layout_height.clear();
    }
    if (designInspectorHasField(refresh, DesignInspectorField::layout_x)) {
      vm.designer_layout_x.clear();
    }
    if (designInspectorHasField(refresh, DesignInspectorField::layout_y)) {
      vm.designer_layout_y.clear();
    }
    if (designInspectorHasField(refresh, DesignInspectorField::control_text)) {
      vm.designer_control_text.clear();
    }
    state.loaded_property = -1;
  }

  if (designInspectorHasField(refresh, DesignInspectorField::new_prop_drafts)) {
    vm.designer_new_prop_name.clear();
    vm.designer_new_prop_default.clear();
  }

  state.initialized = true;
  state.loaded_selection = std::move(effective_selection);
  state.pending_refresh = DesignInspectorField::none;
}

std::vector<DesignRect> computeDesignHitRects(const DesignDocument& document, float page_width,
                                              float page_height) {
  std::vector<DesignRect> rects;
  if (!document.ok || document.nodes.empty()) {
    return rects;
  }
  const float page_w = page_width > 1.0f ? page_width : 800.0f;
  const float page_h = page_height > 1.0f ? page_height : 600.0f;
  const std::size_t n = document.nodes.size();
  rects.resize(n);

  struct LocalBox {
    float x{0.0f};
    float y{0.0f};
    float w{0.0f};
    float h{0.0f};
    bool has_xy{false};
  };
  std::vector<LocalBox> local(n);
  local[0] = LocalBox{0.0f, 0.0f, designLengthPx(document.nodes[0], "width", page_w),
                      designLengthPx(document.nodes[0], "height", page_h), true};

  for (std::size_t i = 1; i < n; ++i) {
    const DesignNode& node = document.nodes[i];
    const float fallback_w = node.layout ? 200.0f : 120.0f;
    const float fallback_h = node.layout ? 80.0f : 32.0f;
    local[i].x = designLengthPx(node, "x", 0.0f);
    local[i].y = designLengthPx(node, "y", 0.0f);
    local[i].w = designLengthPx(node, "width", fallback_w);
    local[i].h = designLengthPx(node, "height", fallback_h);
    local[i].has_xy = designHasLength(node, "x") || designHasLength(node, "y");
  }

  for (const DesignNode& layout : document.nodes) {
    if (!layout.layout) {
      continue;
    }
    std::vector<int> children;
    for (const DesignNode& item : document.nodes) {
      if (item.parent == layout.id) {
        children.push_back(item.id);
      }
    }
    if (children.empty()) {
      continue;
    }
    const float pad = designLengthPx(layout, "padding", 0.0f);
    const float spacing = designLengthPx(layout, "spacing", 0.0f);
    float cursor_x = pad;
    float cursor_y = pad;
    for (std::size_t i = 0; i < children.size(); ++i) {
      LocalBox& child_box = local[static_cast<std::size_t>(children[i])];
      if (!child_box.has_xy) {
        child_box.x = cursor_x;
        child_box.y = cursor_y;
        child_box.has_xy = true;
      }
      if (layout.flex_row) {
        cursor_x += child_box.w + spacing;
      } else {
        cursor_y += child_box.h + spacing;
      }
    }
  }

  for (std::size_t i = 0; i < n; ++i) {
    const DesignNode& node = document.nodes[i];
    DesignRect& r = rects[i];
    r.node = node.id;
    r.x = local[i].x;
    r.y = local[i].y;
    r.width = local[i].w;
    r.height = local[i].h;
    if (node.parent >= 0 && static_cast<std::size_t>(node.parent) < i) {
      r.x += rects[static_cast<std::size_t>(node.parent)].x;
      r.y += rects[static_cast<std::size_t>(node.parent)].y;
    }
  }
  return rects;
}

int hitTestDesignNode(const DesignDocument& document, float page_width, float page_height,
                      float click_x, float click_y) {
  const std::vector<DesignRect> rects = computeDesignHitRects(document, page_width, page_height);
  if (rects.empty()) {
    return -1;
  }
  int best = -1;
  int best_depth = -1;
  for (std::size_t i = 0; i < rects.size(); ++i) {
    const DesignRect& r = rects[i];
    if (click_x >= r.x && click_x <= r.x + r.width && click_y >= r.y &&
        click_y <= r.y + r.height) {
      const int depth = document.nodes[i].depth;
      if (depth >= best_depth) {
        best_depth = depth;
        best = r.node;
      }
    }
  }
  return best;
}

std::string placeDesignSource(std::string_view source, float page_width, float page_height) {
  const DesignDocument document = parseDesignDocument(source);
  if (!document.ok) {
    return std::string(source);
  }
  const float page_w = page_width > 1.0f ? page_width : 800.0f;
  const float page_h = page_height > 1.0f ? page_height : 600.0f;
  struct Placed {
    float x{0.0f};
    float y{0.0f};
    bool set{false};
  };
  std::vector<Placed> placed(document.nodes.size());
  bool any_layout = false;
  for (const DesignNode& layout : document.nodes) {
    if (!layout.layout) {
      continue;
    }
    any_layout = true;
    std::vector<int> children;
    for (const DesignNode& item : document.nodes) {
      if (item.parent == layout.id) {
        children.push_back(item.id);
      }
    }
    (void)page_w;
    (void)page_h;
    const float pad = designLengthPx(layout, "padding", 0.0f);
    const float spacing = designLengthPx(layout, "spacing", 0.0f);
    float cursor_x = pad;
    float cursor_y = pad;
    for (std::size_t i = 0; i < children.size(); ++i) {
      const DesignNode& child = document.nodes[static_cast<std::size_t>(children[i])];
      const float fallback_w = child.layout ? 200.0f : 120.0f;
      const float fallback_h = child.layout ? 80.0f : 32.0f;
      const float child_w = designLengthPx(child, "width", fallback_w);
      const float child_h = designLengthPx(child, "height", fallback_h);
      Placed& item = placed[static_cast<std::size_t>(children[i])];
      item.x = cursor_x;
      item.y = cursor_y;
      item.set = true;
      if (layout.flex_row) {
        cursor_x += child_w + spacing;
      } else {
        cursor_y += child_h + spacing;
      }
    }
  }
  if (!any_layout) {
    return std::string(source);
  }

  struct Edit {
    std::size_t pos{0};
    std::size_t remove{0};
    std::string insert;
  };
  std::vector<Edit> edits;
  const std::string text(source);
  for (const DesignNode& item : document.nodes) {
    if (item.layout && item.body_open < text.size()) {
      const std::size_t kind_at = text.rfind(item.kind, item.body_open);
      if (kind_at != std::string::npos &&
          text.compare(kind_at, item.kind.size(), item.kind) == 0) {
        edits.push_back(Edit{kind_at, item.kind.size(), "Rectangle"});
      }
      for (const auto& range : item.layout_prop_ranges) {
        if (range.first < range.second && range.second <= text.size()) {
          edits.push_back(Edit{range.first, range.second - range.first, ""});
        }
      }
    }
    if (item.id >= 0 && static_cast<std::size_t>(item.id) < placed.size() &&
        placed[static_cast<std::size_t>(item.id)].set && !designHasLength(item, "x") &&
        item.body_open + 1 <= text.size()) {
      const Placed& box = placed[static_cast<std::size_t>(item.id)];
      edits.push_back(Edit{item.body_open + 1, 0,
                           "\n        x: " + designPx(box.x) + ";\n        y: " + designPx(box.y) +
                               ";"});
    }
  }
  std::sort(edits.begin(), edits.end(), [](const Edit& a, const Edit& b) {
    if (a.pos != b.pos) return a.pos > b.pos;
    return a.remove > b.remove;
  });
  std::string out = text;
  for (const Edit& edit : edits) {
    if (edit.pos > out.size()) {
      continue;
    }
    out.replace(edit.pos, edit.remove, edit.insert);
  }
  return out;
}

}  // namespace Blunder
