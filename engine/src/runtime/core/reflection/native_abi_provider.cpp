#include "runtime/core/reflection/native_abi_provider.h"

#include <atomic>
#include <filesystem>
#include <mutex>

#if defined(_WIN32) || defined(_WIN64)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#else
#  include <dlfcn.h>
#endif

namespace Blunder {
namespace {

std::atomic<BlunderNativeAbiFillFn> g_filler{nullptr};
std::mutex g_loader_mutex;
void* g_loaded_module = nullptr;

std::filesystem::path currentModuleDirectory() {
#if defined(_WIN32) || defined(_WIN64)
  HMODULE mod = nullptr;
  if (!GetModuleHandleExW(
          GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
              GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
          reinterpret_cast<LPCWSTR>(&currentModuleDirectory), &mod) ||
      mod == nullptr) {
    return {};
  }
  wchar_t buf[MAX_PATH * 4]{};
  const DWORD len =
      GetModuleFileNameW(mod, buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])));
  if (len == 0 || len >= sizeof(buf) / sizeof(buf[0])) {
    return {};
  }
  return std::filesystem::path(buf, buf + len).parent_path();
#else
  Dl_info info{};
  if (dladdr(reinterpret_cast<const void*>(&currentModuleDirectory), &info) == 0 ||
      info.dli_fname == nullptr) {
    return {};
  }
  return std::filesystem::path(info.dli_fname).parent_path();
#endif
}

BlunderNativeAbiFillFn tryLoadSiblingEngineC() {
  std::lock_guard<std::mutex> lock(g_loader_mutex);
  if (BlunderNativeAbiFillFn existing = g_filler.load(std::memory_order_acquire)) {
    return existing;
  }

  const std::filesystem::path dir = currentModuleDirectory();
#if defined(_WIN32) || defined(_WIN64)
  const std::filesystem::path dll_path =
      dir.empty() ? std::filesystem::path(L"blunder_engine_c.dll")
                  : (dir / L"blunder_engine_c.dll");
  HMODULE mod = LoadLibraryW(dll_path.c_str());
  if (mod == nullptr) {
    return nullptr;
  }
  g_loaded_module = mod;
  auto fn = reinterpret_cast<BlunderNativeAbiFillFn>(
      GetProcAddress(mod, "blunder_native_abi_fill_from_process"));
#else
  const std::filesystem::path so_path =
      dir.empty() ? std::filesystem::path("libblunder_engine_c.so")
                  : (dir / "libblunder_engine_c.so");
  void* mod = dlopen(so_path.c_str(), RTLD_NOW | RTLD_GLOBAL);
  if (mod == nullptr) {
    return nullptr;
  }
  g_loaded_module = mod;
  auto fn = reinterpret_cast<BlunderNativeAbiFillFn>(
      dlsym(mod, "blunder_native_abi_fill_from_process"));
#endif
  if (fn != nullptr) {
    g_filler.store(fn, std::memory_order_release);
  }
  return fn;
}

}  // namespace

void setProcessNativeAbiFiller(BlunderNativeAbiFillFn fn) {
  g_filler.store(fn, std::memory_order_release);
}

void clearProcessNativeAbiFiller(BlunderNativeAbiFillFn expected) {
  g_filler.compare_exchange_strong(expected, nullptr, std::memory_order_acq_rel);
}

bool fillProcessNativeAbi(BlunderNativeAbi* out) {
  if (out == nullptr) {
    return false;
  }
  BlunderNativeAbiFillFn fn = g_filler.load(std::memory_order_acquire);
  if (fn == nullptr) {
    fn = tryLoadSiblingEngineC();
  }
  if (fn == nullptr) {
    return false;
  }
  fn(out);
  return true;
}

}  // namespace Blunder
