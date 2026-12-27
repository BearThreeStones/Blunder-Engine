#pragma once

#include "runtime/core/base/core_export.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace Blunder {

enum class SlintPropertyDirection {
  in,
  in_out,
  out,
  priv,
};

enum class SlintValueKind {
  boolean,
  integer,
  floating,
  length,
  text,
  color,
  other,
};

struct SlintBoundProperty {
  std::string slint_name;
  std::string cpp_name;
  std::string cs_name;
  std::string slint_type;
  SlintValueKind kind{SlintValueKind::other};
  SlintPropertyDirection direction{SlintPropertyDirection::in};
  std::string default_raw;
};

struct SlintComponentSpec {
  std::string name;
  std::string base_type;
  std::string source_file;
  bool exported{false};
  std::vector<SlintBoundProperty> properties;
};

struct SlintGeneratedFile {
  std::filesystem::path path;
  std::string content;
};

struct SlintGenerationResult {
  bool ok{false};
  std::string error;
  std::vector<SlintComponentSpec> components;
  std::vector<std::filesystem::path> written_files;
};

// Parses all exported components and their top-level `in` / `in-out` properties
// from a `.slint` source string.
BLUNDER_CORE_API std::vector<SlintComponentSpec> parseSlintComponents(std::string_view source,
                                                     std::string_view source_filename);

// True when `kind` is emitted as a typed field in the ViewModel, one-copy Binding,
// and C# face (no reflection).
BLUNDER_CORE_API bool slintValueKindIsBound(SlintValueKind kind);

// Emits the C++ ViewModel + one-copy Binding header for one `.slint` file's exported components.
BLUNDER_CORE_API std::string emitSlintCppBindingHeader(const std::vector<SlintComponentSpec>& components,
                                      std::string_view source_filename);

// Emits the generated C# face file for one exported component.
BLUNDER_CORE_API std::string emitSlintCSharpFace(const SlintComponentSpec& component);

// Emits an umbrella C++ header that includes every generated `*_viewmodel.gen.h`.
BLUNDER_CORE_API std::string emitSlintCppUmbrellaHeader(const std::vector<std::string>& header_filenames);

// Generates C++ ViewModel + one-copy headers and C# faces for one `.slint` file.
// Writes files only when content changes (or does not exist yet).
BLUNDER_CORE_API SlintGenerationResult generateSlintBindingsForFile(const std::filesystem::path& slint_file,
                                                   const std::filesystem::path& cpp_output_dir,
                                                   const std::filesystem::path& cs_output_dir);

// Generates C++ ViewModel + one-copy headers, umbrella header, and C# faces for a list
// of `.slint` files.
BLUNDER_CORE_API SlintGenerationResult generateSlintBindingsForFiles(
    const std::vector<std::filesystem::path>& slint_files,
    const std::filesystem::path& cpp_output_dir,
    const std::filesystem::path& cs_output_dir,
    bool write_umbrella_header = false);

// Returns the canonical list of all real editor windows, editor panels/dialogs,
// and the game window (`player_hud_window.slint`) under `slint_dir`.
BLUNDER_CORE_API std::vector<std::filesystem::path> defaultSlintBindingFiles(
    const std::filesystem::path& slint_dir);

// Default repository output directories derived from a `.slint` file inside
// `engine/src/runtime/function/slint/...`.
BLUNDER_CORE_API bool resolveSlintBindingOutputDirs(const std::filesystem::path& slint_file,
                                   std::filesystem::path& out_cpp_dir,
                                   std::filesystem::path& out_cs_dir);

}  // namespace Blunder
