#include "runtime/function/slint/slint_designer.h"

#include "runtime/function/ui/layout/yoga_layout.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>

namespace Blunder {
namespace {

constexpr const char* k_runtime_library[] = {"Rectangle", "Text", "YogaColumn", "YogaRow"};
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
  return name == "width" || name == "height" || name == "preferred-width" ||
         name == "preferred-height";
}

bool isLayoutKind(std::string_view kind) {
  return kind == "VerticalLayout" || kind == "HorizontalLayout" || kind == "YogaColumn" ||
         kind == "YogaRow";
}

bool isRowKind(std::string_view kind) {
  return kind == "HorizontalLayout" || kind == "YogaRow";
}

bool isKnownKind(std::string_view kind) {
  for (const char* name : k_runtime_library) {
    if (kind == name) {
      return true;
    }
  }
  return false;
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

std::string trimCopy(std::string_view text) {
  std::size_t begin = 0;
  while (begin < text.size() &&
         (text[begin] == ' ' || text[begin] == '\t' || text[begin] == '\r' || text[begin] == '\n')) {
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

void recordProperty(Cursor& cursor, DesignDocument& document, int parent, const std::string& first) {
  bool saw_property = first == "property";
  bool expect_name = saw_property;
  int angle = 0;
  int paren = 0;
  int bracket = 0;
  std::string name;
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
      if (saw_property && !name.empty() && !have_value) {
        DesignLength length;
        length.name = name;
        length.text = "{...}";
        rememberLength(document, parent, length);
      }
      return;
    }
    if (ch == ';' && angle == 0 && paren == 0 && bracket == 0) {
      const std::size_t semi = cursor.pos();
      cursor.consume(';');
      if (saw_property && !name.empty()) {
        DesignLength length;
        length.name = name;
        if (have_value && value_begin <= semi) {
          std::size_t begin = value_begin;
          while (begin < semi && (cursor.text()[begin] == ' ' || cursor.text()[begin] == '\t' ||
                                  cursor.text()[begin] == '\r' || cursor.text()[begin] == '\n')) {
            ++begin;
          }
          length.text = trimCopy(cursor.text().substr(begin, semi - begin));
          length.value_begin = begin;
          length.value_end = begin + length.text.size();
          if (plain_operator && plainPx(length.text, length.px) && isLengthName(name)) {
            length.plain_px = true;
          }
        }
        rememberLength(document, parent, std::move(length));
      }
      return;
    }
    if (!have_value && !name.empty() && angle == 0 && paren == 0 && bracket == 0 && ch == '<' &&
        cursor.pos() + 2 < cursor.text().size() && cursor.text()[cursor.pos() + 1] == '=' &&
        cursor.text()[cursor.pos() + 2] == '>') {
      cursor.seek(cursor.pos() + 3);
      have_value = true;
      plain_operator = false;
      value_begin = cursor.pos();
      continue;
    }
    if (!have_value && ch == '<') {
      ++angle;
      expect_name = false;
      cursor.advance();
      continue;
    }
    if (!have_value && ch == '>' && angle > 0) {
      --angle;
      if (angle == 0 && saw_property) {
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
    if (cursor.readIdent(ident)) {
      if (!saw_property && ident == "property") {
        saw_property = true;
        expect_name = true;
      } else if (expect_name && angle == 0 && paren == 0 && bracket == 0) {
        name = std::move(ident);
        expect_name = false;
      }
      continue;
    }
    if (!have_value && !name.empty() && angle == 0 && paren == 0 && bracket == 0 && ch == ':') {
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
  if (!cursor.readIdent(first)) {
    cursor.advance();
    return true;
  }
  if (keywordSkips(first)) {
    if (first == "property" || first == "in" || first == "out" || first == "in-out" ||
        first == "private" || first == "public") {
      recordProperty(cursor, document, parent, first);
    } else {
      skipKeyword(cursor, first);
    }
    return true;
  }

  std::vector<Token> tokens;
  tokens.push_back(Token{first, true, before, cursor.pos()});
  int paren = 0;
  int bracket = 0;
  while (!cursor.eof()) {
    cursor.skip();
    if (cursor.eof()) {
      return true;
    }
    const char ch = cursor.peek();
    if (ch == '"' ) {
      cursor.skipString();
      continue;
    }
    if (ch == '{' && paren == 0 && bracket == 0) {
      std::string kind;
      for (auto it = tokens.rbegin(); it != tokens.rend(); ++it) {
        if (it->ident) {
          kind = it->text;
          break;
        }
      }
      if (isUpperKind(kind)) {
        std::string name;
        for (std::size_t t = 0; t + 2 < tokens.size(); ++t) {
          if (tokens[t].ident && tokens[t + 1].text == ":=" && tokens[t + 2].ident &&
              tokens[t + 2].text == kind) {
            name = tokens[t].text;
          }
        }
        const std::size_t open = cursor.pos();
        cursor.consume('{');
        DesignNode node;
        node.id = static_cast<int>(document.nodes.size());
        node.parent = parent;
        node.depth = document.nodes[parent].depth + 1;
        node.kind = kind;
        node.name = name;
        node.label = labelFor(name, kind);
        node.layout = isLayoutKind(kind);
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
      if (tokens.size() >= 2 && tokens[0].ident && isLengthName(tokens[0].text) &&
          (tokens[1].text == ":" || tokens[1].text == "<=>")) {
        DesignLength length;
        length.name = tokens[0].text;
        const std::size_t raw_begin = tokens[1].end;
        const std::string raw = trimCopy(cursor.text().substr(raw_begin, semi - raw_begin));
        std::size_t local = 0;
        while (raw_begin + local < semi &&
               (cursor.text()[raw_begin + local] == ' ' || cursor.text()[raw_begin + local] == '\t' ||
                cursor.text()[raw_begin + local] == '\r' ||
                cursor.text()[raw_begin + local] == '\n')) {
          ++local;
        }
        length.value_begin = raw_begin + local;
        length.value_end = length.value_begin + raw.size();
        length.text = raw;
        if (tokens[1].text == ":" && plainPx(raw, length.px)) {
          length.plain_px = true;
        }
        rememberLength(document, parent, std::move(length));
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
    const std::size_t ident_at = cursor.pos();
    if (cursor.readIdent(ident)) {
      tokens.push_back(Token{ident, true, ident_at, cursor.pos()});
      continue;
    }
    if (ch == ':' && cursor.pos() + 1 < cursor.text().size() && cursor.text()[cursor.pos() + 1] == '=') {
      const std::size_t begin = cursor.pos();
      cursor.advance();
      cursor.advance();
      tokens.push_back(Token{":=", false, begin, cursor.pos()});
      continue;
    }
    if (ch == '<' && cursor.pos() + 2 < cursor.text().size() && cursor.text()[cursor.pos() + 1] == '=' &&
        cursor.text()[cursor.pos() + 2] == '>') {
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

bool findWindow(Cursor& cursor, std::string& name, std::size_t& open) {
  while (!cursor.eof()) {
    cursor.skip();
    if (cursor.eof()) {
      return false;
    }
    if (cursor.peek() == '"') {
      cursor.skipString();
      continue;
    }
    std::string word;
    if (!cursor.readIdent(word)) {
      cursor.advance();
      continue;
    }
    if (word != "export" || !cursor.consumeWord("component")) {
      continue;
    }
    if (!cursor.readIdent(name) || !cursor.consumeWord("inherits") || !cursor.consumeWord("Window")) {
      continue;
    }
    if (cursor.consume('{')) {
      open = cursor.pos() - 1;
      return true;
    }
  }
  return false;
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

}  // namespace

DesignDocument parseDesignDocument(std::string_view source) {
  DesignDocument document;
  Cursor cursor(source);
  std::string name;
  std::size_t open = 0;
  if (!findWindow(cursor, name, open)) {
    return document;
  }
  DesignNode root;
  root.id = 0;
  root.parent = -1;
  root.depth = 0;
  root.kind = name;
  root.label = name;
  root.body_open = open;
  document.nodes.push_back(root);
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
         (text[begin] == ' ' || text[begin] == '\t' || text[begin] == '\r' || text[begin] == '\n')) {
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

DesignEdit insertDesignElement(std::string source, std::string_view filename, int selected_node,
                               std::string_view kind) {
  DesignEdit edit;
  edit.source = std::move(source);
  const std::string file(filename);
  if (designFileIsEditorUi(file) || !isKnownKind(kind)) {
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
  if (isLayoutKind(kind)) {
    width = 200;
    height = 80;
  }
  std::string snippet = nl + indent + std::string(kind) + " {" + nl + indent + "    width: " +
                        std::to_string(width) + "px;" + nl + indent + "    height: " +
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

bool designDiskChanged(std::string_view baseline, std::string_view disk) { return baseline != disk; }

namespace {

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

}  // namespace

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
    const float box_w = designLengthPx(layout, "width", page_w);
    const float box_h = designLengthPx(layout, "height", page_h);
    std::vector<YogaSpec> specs(children.size() + 1);
    specs[0].width = box_w;
    specs[0].height = box_h;
    specs[0].direction = isRowKind(layout.kind) ? YogaDirection::row : YogaDirection::column;
    specs[0].flex_shrink = 0.0f;
    for (std::size_t i = 0; i < children.size(); ++i) {
      const DesignNode& child = document.nodes[static_cast<std::size_t>(children[i])];
      const float fallback_w = child.layout ? 200.0f : 120.0f;
      const float fallback_h = child.layout ? 80.0f : 32.0f;
      const float child_w = designLengthPx(child, "width", fallback_w);
      const float child_h = designLengthPx(child, "height", fallback_h);
      YogaSpec& spec = specs[i + 1];
      spec.parent = 0;
      spec.width = child_w;
      spec.height = child_h;
      spec.min_width = child_w;
      spec.min_height = child_h;
      spec.flex_shrink = 0.0f;
    }
    const std::vector<YogaFrame> frames = layoutYoga(specs);
    for (std::size_t i = 0; i < children.size() && i + 1 < frames.size(); ++i) {
      Placed& item = placed[static_cast<std::size_t>(children[i])];
      item.x = frames[i + 1].x;
      item.y = frames[i + 1].y;
      item.set = true;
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
  std::sort(edits.begin(), edits.end(),
            [](const Edit& a, const Edit& b) { return a.pos > b.pos; });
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
