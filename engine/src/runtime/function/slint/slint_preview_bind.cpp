#include "runtime/function/slint/slint_preview_bind.h"

#include "editor_window.h"
#include "player_hud_window.h"
#include "project_manager.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace Blunder {
namespace {

// The generated push list omits the preview panel's own published properties.
// Copying those into a preview of the editor window would nest the picture.

bool sameNumber(double left, double right) {
  return left == right || (std::isnan(left) && std::isnan(right));
}

void mixHash(std::uint64_t& hash, std::uint64_t value) {
  hash ^= value + 0x9e3779b97f4a7c15ull + (hash << 6) + (hash >> 2);
}

void mixFloat(std::uint64_t& hash, float value) {
  static_assert(sizeof(float) == sizeof(std::uint32_t));
  std::uint32_t bits = 0;
  std::memcpy(&bits, &value, sizeof(bits));
  mixHash(hash, bits);
}

void mixString(std::uint64_t& hash, const slint::SharedString& text) {
  const std::string_view view(text);
  mixHash(hash, view.size());
  for (const unsigned char byte : view) {
    mixHash(hash, byte);
  }
}

std::uint64_t hashImage(const slint::Image& image) {
  std::uint64_t hash = 14695981039346656037ull;
  const auto size = image.size();
  mixHash(hash, size.width);
  mixHash(hash, size.height);
  const auto pixels = image.to_rgba8_premultiplied();
  if (!pixels) {
    return hash;
  }
  const auto* bytes = reinterpret_cast<const unsigned char*>(pixels->begin());
  const std::size_t count =
      static_cast<std::size_t>(pixels->width()) * pixels->height() * sizeof(slint::Rgba8Pixel);
  constexpr std::size_t k_full = 64u * 64u * 4u;
  if (count <= k_full) {
    for (std::size_t i = 0; i < count; ++i) {
      mixHash(hash, bytes[i]);
    }
  } else {
    const std::size_t step = count / 32u < 1u ? 1u : count / 32u;
    for (std::size_t i = 0; i < count; i += step) {
      mixHash(hash, bytes[i]);
    }
  }
  return hash;
}

}  // namespace

void PreviewBindCache::clear() {
  slots_.clear();
  bound_file_.clear();
}

void PreviewBindCache::setBoundFile(std::string file) { bound_file_ = std::move(file); }

const std::string& PreviewBindCache::boundFile() const { return bound_file_; }

bool PreviewBindCache::setNumber(slint::interpreter::ComponentInstance& preview,
                                 std::string_view name, double value) {
  Slot& slot = slots_[std::string(name)];
  if (slot.kind == Kind::missing) {
    return false;
  }
  if (slot.kind == Kind::number && sameNumber(slot.number, value)) {
    return false;
  }
  if (!preview.set_property(name, slint::interpreter::Value(value))) {
    slot.kind = Kind::missing;
    return false;
  }
  slot.kind = Kind::number;
  slot.number = value;
  return true;
}

bool PreviewBindCache::setBool(slint::interpreter::ComponentInstance& preview, std::string_view name,
                               bool value) {
  Slot& slot = slots_[std::string(name)];
  if (slot.kind == Kind::missing) {
    return false;
  }
  if (slot.kind == Kind::boolean && slot.boolean == value) {
    return false;
  }
  if (!preview.set_property(name, slint::interpreter::Value(value))) {
    slot.kind = Kind::missing;
    return false;
  }
  slot.kind = Kind::boolean;
  slot.boolean = value;
  return true;
}

bool PreviewBindCache::setString(slint::interpreter::ComponentInstance& preview,
                                 std::string_view name, const slint::SharedString& value) {
  Slot& slot = slots_[std::string(name)];
  if (slot.kind == Kind::missing) {
    return false;
  }
  const std::string_view view(value);
  if (slot.kind == Kind::text && slot.text == view) {
    return false;
  }
  if (!preview.set_property(name, slint::interpreter::Value(value))) {
    slot.kind = Kind::missing;
    return false;
  }
  slot.kind = Kind::text;
  slot.text.assign(view.begin(), view.end());
  return true;
}

bool PreviewBindCache::setImage(slint::interpreter::ComponentInstance& preview,
                                std::string_view name, const slint::Image& value) {
  Slot& slot = slots_[std::string(name)];
  if (slot.kind == Kind::missing) {
    return false;
  }
  if (slot.kind == Kind::image && slot.image == value) {
    return false;
  }
  if (!preview.set_property(name, slint::interpreter::Value(value))) {
    slot.kind = Kind::missing;
    return false;
  }
  slot.kind = Kind::image;
  slot.image = value;
  return true;
}

bool PreviewBindCache::modelStale(std::string_view name, std::uint64_t hash) const {
  const auto found = slots_.find(std::string(name));
  if (found == slots_.end()) {
    return true;
  }
  if (found->second.kind == Kind::missing) {
    return false;
  }
  return found->second.kind != Kind::model || found->second.hash != hash;
}

bool PreviewBindCache::setModel(slint::interpreter::ComponentInstance& preview,
                                std::string_view name, std::uint64_t hash,
                                const slint::interpreter::Value& model) {
  Slot& slot = slots_[std::string(name)];
  if (slot.kind == Kind::missing) {
    return false;
  }
  if (!preview.set_property(name, model)) {
    slot.kind = Kind::missing;
    return false;
  }
  slot.kind = Kind::model;
  slot.hash = hash;
  return true;
}

#include "slint_preview_bind_generated.inc"

}  // namespace Blunder
