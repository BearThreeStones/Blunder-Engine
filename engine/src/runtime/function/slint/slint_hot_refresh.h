#pragma once

#include "runtime/core/base/core_export.h"

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace Blunder {

class SlintSystem;

// What a saved .slint file is allowed to redraw.
enum class SlintHotTarget {
  none = 0,
  editor_window,
  extension,
};

struct SlintHotCompile {
  bool ok{false};
  std::string error;
};

// has_picture stays set when a later compile fails.
struct SlintHotPicture {
  bool has_picture{false};
  std::string error;
};

// Editor windows are .slint files directly in `slint_dir` that export a Window,
// except the player HUD. The extension target is extension_panel.slint in that
// directory. Docking, menus, other components, and paths outside the directory
// are not refreshed.
BLUNDER_CORE_API SlintHotTarget slintHotRefreshTarget(const std::filesystem::path& slint_dir,
                                      const std::filesystem::path& file);

// True when `source` (or a file it imports from inside the directory) imports a
// path outside `slint_dir`, including a package import.
BLUNDER_CORE_API bool slintHotImportLeavesDirectory(const std::filesystem::path& slint_dir,
                                    const std::filesystem::path& file,
                                    std::string_view source);

// Compiles `source` as `file` with the interpreter. Does not instantiate a
// window, bind callbacks, or touch dock registration.
BLUNDER_CORE_API SlintHotCompile slintHotCompileSource(const std::filesystem::path& slint_dir,
                                       const std::filesystem::path& file,
                                       std::string_view source);

// A failed compile stores the error and leaves has_picture unchanged.
// A successful compile clears the error.
BLUNDER_CORE_API void slintHotNoteCompile(SlintHotPicture& picture, const SlintHotCompile& compiled);

// `<executable_dir>/extensions/panel.slint`. One file. No package lookup.
BLUNDER_CORE_API std::filesystem::path externalPanelSlintPath(const std::filesystem::path& executable_dir);

// present is false when the file is missing. ok is true only when that one file
// compiles. Imports that leave its folder are refused. Nothing is instantiated.
struct ExternalPanelLoad {
  bool present{false};
  bool ok{false};
  std::string error;
};

BLUNDER_CORE_API ExternalPanelLoad inspectExternalPanelFile(const std::filesystem::path& file);

// What a successful redraw of `file` also does. A failed compile does none of this:
// the last picture stays and the error is shown.
struct SlintHotFollowup {
  bool redraw{false};
  bool reapply_dock{false};
  bool rebind_callbacks{false};
};

BLUNDER_CORE_API SlintHotFollowup slintHotRefreshFollowup(const std::filesystem::path& file, bool compiled_ok);

// The first time a key is seen, its stamp is remembered and the result is none.
// A later stamp change returns `target`.
class BLUNDER_CORE_API SlintHotWatch {
 public:
  SlintHotTarget consider(const std::string& key, std::filesystem::file_time_type stamp,
                          SlintHotTarget target);

 private:
  struct Seen {
    std::string key;
    std::filesystem::file_time_type stamp{};
  };
  std::vector<Seen> m_seen;
};

// Polls editor windows, the Extension panel, and extensions/panel.slint beside
// the executable. After a successful save, redraws that surface, reapplies its
// dock placement, and rebinds its C++ callbacks. A compile error keeps the last
// picture and shows the error. The editor process is not reloaded.
class BLUNDER_CORE_API SlintHotRefresh {
 public:
  SlintHotRefresh();
  ~SlintHotRefresh();

  SlintHotRefresh(const SlintHotRefresh&) = delete;
  SlintHotRefresh& operator=(const SlintHotRefresh&) = delete;

  void tick(SlintSystem& system);

 private:
  std::unique_ptr<struct SlintHotRefreshImpl> m_impl;
};

}  // namespace Blunder
