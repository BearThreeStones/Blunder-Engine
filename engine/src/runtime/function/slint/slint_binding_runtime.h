#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>

namespace Blunder::UiBinding {

inline bool sameScalar(bool a, bool b) { return a == b; }
inline bool sameScalar(int a, int b) { return a == b; }
inline bool sameScalar(std::uint32_t a, std::uint32_t b) { return a == b; }
inline bool sameScalar(float a, float b) {
  return a == b || (std::isnan(a) && std::isnan(b));
}
inline bool sameScalar(const std::string& a, const std::string& b) { return a == b; }

template <typename S>
inline std::string fromUiString(const S& s) {
  return std::string(std::string_view(s));
}

struct UiStringArg {
  const std::string& value;

  operator std::string_view() const { return value; }
  operator const std::string&() const { return value; }

  template <typename T>
    requires requires(std::string_view sv) { T(sv); } &&
             (!std::is_same_v<std::remove_cvref_t<T>, std::string>) &&
             (!std::is_same_v<std::remove_cvref_t<T>, std::string_view>)
  operator T() const {
    return T(std::string_view(value));
  }
};

inline UiStringArg toUiString(const std::string& s) { return UiStringArg{s}; }

template <typename C>
inline std::uint32_t fromUiColor(const C& c) {
  if constexpr (std::is_integral_v<std::remove_cvref_t<C>>) {
    return static_cast<std::uint32_t>(c);
  } else {
    return c.as_argb_encoded();
  }
}

struct UiColorArg {
  std::uint32_t argb{0};

  operator std::uint32_t() const { return argb; }

  template <typename C>
    requires requires(std::uint32_t v) { C::from_argb_encoded(v); }
  operator C() const {
    return C::from_argb_encoded(argb);
  }
};

inline UiColorArg toUiColor(std::uint32_t argb) { return UiColorArg{argb}; }

}  // namespace Blunder::UiBinding
