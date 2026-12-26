#include "runtime/function/render/slang/slang_compiler.h"

#include <slang-com-ptr.h>
#include <slang.h>

#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

#ifdef _WIN32
#include <windows.h>
#elif defined(__linux__)
#include <unistd.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

#include "runtime/core/base/macro.h"
#include "runtime/function/render/slang/engine_gpu_cache.h"
#include "runtime/function/render/slang/sha256.h"

namespace Blunder {

namespace {

eastl::string pathToUtf8(const std::filesystem::path& path) {
  const std::u8string u8 = path.lexically_normal().generic_u8string();
  return eastl::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

std::filesystem::path queryExecutablePath() {
#ifdef _WIN32
  wchar_t buffer[MAX_PATH];
  const DWORD len = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
  if (len == 0 || len == MAX_PATH) {
    return {};
  }
  return std::filesystem::path(buffer);
#elif defined(__linux__)
  char buffer[4096];
  const ssize_t len = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
  if (len <= 0) {
    return {};
  }
  buffer[len] = '\0';
  return std::filesystem::path(buffer);
#elif defined(__APPLE__)
  char buffer[4096];
  uint32_t size = sizeof(buffer);
  if (_NSGetExecutablePath(buffer, &size) != 0) {
    return {};
  }
  return std::filesystem::path(buffer);
#else
  return {};
#endif
}

void appendAncestorCandidates(eastl::vector<std::filesystem::path>& candidates,
                              std::filesystem::path current,
                              const std::filesystem::path& file_path) {
  while (!current.empty()) {
    candidates.emplace_back(current / file_path);
    const std::filesystem::path parent = current.parent_path();
    if (parent == current) {
      break;
    }
    current = parent;
  }
}

struct SlangFile {
  eastl::string code;
  eastl::string resolved;
  eastl::string directory;
};

bool tryLoadSlangFile(const char* path, SlangFile& out_file,
                      eastl::string* out_error = nullptr) {
  namespace fs = std::filesystem;

  if (path == nullptr || path[0] == '\0') {
    if (out_error) *out_error = "Shader path is empty";
    return false;
  }

  const fs::path file_path(path);
  eastl::vector<fs::path> candidates;
  candidates.reserve(24);
  candidates.emplace_back(file_path);

  std::error_code ec;
  fs::path cwd = fs::current_path(ec);
  if (!ec) {
    appendAncestorCandidates(candidates, cwd, file_path);
  }

  // Cursor MCP cwd is often the workspace (E:\Dev), which has no engine/shaders
  // parent. Walk from the exe dir too (GetModuleFileName / equivalent).
  const fs::path exe_path = queryExecutablePath();
  if (!exe_path.empty()) {
    appendAncestorCandidates(candidates, exe_path.parent_path(), file_path);
  }

  for (const fs::path& candidate : candidates) {
    std::ifstream file(candidate, std::ios::ate | std::ios::binary);
    if (file.is_open()) {
      const auto file_size = file.tellg();
      if (file_size <= 0) continue;
      SlangFile loaded;
      loaded.code.resize(static_cast<size_t>(file_size));
      file.seekg(0);
      file.read(loaded.code.data(), file_size);
      if (file) {
        loaded.resolved = pathToUtf8(candidate);
        loaded.directory = pathToUtf8(candidate.parent_path());
        out_file = std::move(loaded);
        return true;
      }
    }
  }

  if (out_error) {
    *out_error = "failed to open shader file: ";
    *out_error += path;
  }
  return false;
}

SlangFile loadSlangFile(const char* path) {
  SlangFile loaded;
  eastl::string err;
  if (!tryLoadSlangFile(path, loaded, &err)) {
    LOG_FATAL("[SlangCompiler] {}", err.c_str());
  }
  return loaded;
}

void applySlangSearchPath(slang::SessionDesc& session_desc,
                          const char** search_path_storage,
                          const SlangFile& file) {
  search_path_storage[0] = file.directory.c_str();
  session_desc.searchPaths = search_path_storage;
  session_desc.searchPathCount = 1;
}

void agentLogSlangInclude(const char* hid, const char* loc, const char* msg,
                          const SlangFile& file, int ok) {
  (void)hid;
  (void)loc;
  (void)msg;
  (void)file;
  (void)ok;
}

eastl::string diagnosticsToString(slang::IBlob* diagnostics) {
  if (!diagnostics || diagnostics->getBufferSize() == 0) {
    return {};
  }
  return eastl::string(
      static_cast<const char*>(diagnostics->getBufferPointer()),
      diagnostics->getBufferSize());
}

void logDiagnostics(const char* label, slang::IBlob* diagnostics) {
  if (diagnostics && diagnostics->getBufferSize() > 0) {
    LOG_WARN("[SlangCompiler] {}:\n{}", label, diagnosticsToString(diagnostics));
  }
}

const char* slangBuildTag(slang::IGlobalSession* session) {
  const char* tag = session->getBuildTagString();
  if (tag == nullptr || tag[0] == '\0') {
    return "unknown";
  }
  return tag;
}

void appendU64Le(eastl::vector<uint8_t>& out, uint64_t value) {
  for (int i = 0; i < 8; ++i) {
    out.push_back(static_cast<uint8_t>((value >> (i * 8)) & 0xffu));
  }
}

void appendHashBytes(eastl::vector<uint8_t>& out, const void* data,
                     size_t size) {
  if (size == 0 || data == nullptr) {
    return;
  }
  const size_t old = out.size();
  out.resize(old + size);
  std::memcpy(out.data() + old, data, size);
}

eastl::string stripSlangComments(const eastl::string& src) {
  eastl::string out;
  out.reserve(src.size());
  size_t i = 0;
  const size_t n = src.size();
  while (i < n) {
    const char c = src[i];
    if (c == '/' && i + 1 < n && src[i + 1] == '/') {
      i += 2;
      while (i < n && src[i] != '\n') {
        ++i;
      }
      continue;
    }
    if (c == '/' && i + 1 < n && src[i + 1] == '*') {
      i += 2;
      while (i + 1 < n && !(src[i] == '*' && src[i + 1] == '/')) {
        if (src[i] == '\n') {
          out.push_back('\n');
        }
        ++i;
      }
      i = (i + 1 < n) ? (i + 2) : n;
      continue;
    }
    out.push_back(c);
    ++i;
  }
  return out;
}

bool isIdentChar(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9') || c == '_';
}

struct SlangDependency {
  eastl::string raw;
  bool is_module_import{false};
};

void collectSlangDependencies(const eastl::string& src,
                              eastl::vector<SlangDependency>& out_deps) {
  const eastl::string clean = stripSlangComments(src);
  const size_t n = clean.size();
  size_t i = 0;
  while (i < n) {
    while (i < n && (clean[i] == ' ' || clean[i] == '\t' || clean[i] == '\r')) {
      ++i;
    }
    if (i >= n) {
      break;
    }
    if (clean[i] == '\n') {
      ++i;
      continue;
    }
    if (clean[i] == '#') {
      ++i;
      while (i < n && (clean[i] == ' ' || clean[i] == '\t')) {
        ++i;
      }
      const size_t kw_start = i;
      while (i < n && isIdentChar(clean[i])) {
        ++i;
      }
      const eastl::string kw(clean.data() + kw_start, i - kw_start);
      if (kw == "include") {
        while (i < n && (clean[i] == ' ' || clean[i] == '\t')) {
          ++i;
        }
        if (i < n && (clean[i] == '"' || clean[i] == '<')) {
          const char close = (clean[i] == '"') ? '"' : '>';
          ++i;
          const size_t path_start = i;
          while (i < n && clean[i] != close && clean[i] != '\n') {
            ++i;
          }
          if (i < n && clean[i] == close && i > path_start) {
            SlangDependency dep;
            dep.raw.assign(clean.data() + path_start, i - path_start);
            dep.is_module_import = false;
            out_deps.push_back(dep);
          }
        }
      }
      while (i < n && clean[i] != '\n') {
        ++i;
      }
      continue;
    }

    // Handle optional qualifiers before `import` or `__include`
    size_t line_end = i;
    while (line_end < n && clean[line_end] != '\n') {
      ++line_end;
    }
    size_t pos = i;
    while (pos < line_end) {
      while (pos < line_end &&
             (clean[pos] == ' ' || clean[pos] == '\t' || clean[pos] == '\r')) {
        ++pos;
      }
      if (pos >= line_end) {
        break;
      }
      const size_t tok_start = pos;
      if (isIdentChar(clean[pos])) {
        while (pos < line_end && isIdentChar(clean[pos])) {
          ++pos;
        }
        const eastl::string tok(clean.data() + tok_start, pos - tok_start);
        if (tok == "public" || tok == "internal" || tok == "private" ||
            tok == "exported") {
          continue;
        }
        if (tok == "import" || tok == "__include") {
          while (pos < line_end &&
                 (clean[pos] == ' ' || clean[pos] == '\t')) {
            ++pos;
          }
          if (pos < line_end && clean[pos] == '"') {
            ++pos;
            const size_t path_start = pos;
            while (pos < line_end && clean[pos] != '"') {
              ++pos;
            }
            if (pos < line_end && clean[pos] == '"' && pos > path_start) {
              SlangDependency dep;
              dep.raw.assign(clean.data() + path_start, pos - path_start);
              dep.is_module_import = false;
              out_deps.push_back(dep);
            }
          } else {
            const size_t mod_start = pos;
            while (pos < line_end &&
                   (isIdentChar(clean[pos]) || clean[pos] == '.')) {
              ++pos;
            }
            if (pos > mod_start) {
              size_t check = pos;
              while (check < line_end &&
                     (clean[check] == ' ' || clean[check] == '\t' ||
                      clean[check] == '\r')) {
                ++check;
              }
              if (check < line_end && clean[check] == ';') {
                SlangDependency dep;
                dep.raw.assign(clean.data() + mod_start, pos - mod_start);
                dep.is_module_import = true;
                out_deps.push_back(dep);
              }
            }
          }
        }
      }
      break;
    }
    i = (line_end < n) ? (line_end + 1) : n;
  }
}

bool tryReadFileBytes(const std::filesystem::path& path,
                      eastl::string* out_bytes) {
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file.is_open()) {
    return false;
  }
  const auto file_size = file.tellg();
  if (file_size < 0) {
    return false;
  }
  out_bytes->resize(static_cast<size_t>(file_size));
  if (file_size == 0) {
    return true;
  }
  file.seekg(0);
  file.read(out_bytes->data(), file_size);
  return static_cast<bool>(file);
}

std::filesystem::path canonicalKeyPath(const std::filesystem::path& p) {
  std::error_code ec;
  std::filesystem::path canon = std::filesystem::weakly_canonical(p, ec);
  if (ec) {
    return p.lexically_normal();
  }
  return canon.lexically_normal();
}

bool resolveSlangDependency(const SlangDependency& dep,
                            const std::filesystem::path& current_dir,
                            const std::filesystem::path& root_dir,
                            std::filesystem::path* out_resolved,
                            eastl::string* out_bytes) {
  namespace fs = std::filesystem;
  const fs::path search_dirs[2] = {current_dir, root_dir};
  const int dir_count = (current_dir == root_dir) ? 1 : 2;
  for (int d = 0; d < dir_count; ++d) {
    if (!dep.is_module_import) {
      const fs::path candidate = search_dirs[d] / dep.raw.c_str();
      if (tryReadFileBytes(candidate, out_bytes)) {
        *out_resolved = canonicalKeyPath(candidate);
        return true;
      }
    } else {
      eastl::string slash_name = dep.raw;
      for (char& ch : slash_name) {
        if (ch == '.') {
          ch = '/';
        }
      }
      slash_name += ".slang";
      const fs::path candidate_a = search_dirs[d] / slash_name.c_str();
      if (tryReadFileBytes(candidate_a, out_bytes)) {
        *out_resolved = canonicalKeyPath(candidate_a);
        return true;
      }
      eastl::string dotted_name = dep.raw;
      dotted_name += ".slang";
      const fs::path candidate_b = search_dirs[d] / dotted_name.c_str();
      if (tryReadFileBytes(candidate_b, out_bytes)) {
        *out_resolved = canonicalKeyPath(candidate_b);
        return true;
      }
    }
  }
  return false;
}

bool visitedContains(const eastl::vector<eastl::string>& visited,
                     const eastl::string& key) {
  for (const eastl::string& v : visited) {
    if (v == key) {
      return true;
    }
  }
  return false;
}

bool scanSlangDependenciesRecursive(const eastl::string& code,
                                    const std::filesystem::path& current_dir,
                                    const std::filesystem::path& root_dir,
                                    eastl::vector<eastl::string>& visited,
                                    eastl::vector<uint8_t>& hash_buffer) {
  eastl::vector<SlangDependency> deps;
  collectSlangDependencies(code, deps);
  for (const SlangDependency& dep : deps) {
    std::filesystem::path resolved;
    eastl::string bytes;
    if (!resolveSlangDependency(dep, current_dir, root_dir, &resolved, &bytes)) {
      LOG_WARN(
          "[SlangCompiler] unresolved shader dependency '{}' while hashing; "
          "bypassing bytecode cache",
          dep.raw.c_str());
      return false;
    }
    const eastl::string canon_key = pathToUtf8(resolved);
    if (visitedContains(visited, canon_key)) {
      continue;
    }
    visited.push_back(canon_key);

    std::error_code ec;
    std::filesystem::path rel = std::filesystem::relative(resolved, root_dir, ec);
    const eastl::string rel_key =
        ec ? pathToUtf8(resolved.filename()) : pathToUtf8(rel);

    hash_buffer.push_back(0);
    appendHashBytes(hash_buffer, rel_key.data(), rel_key.size());
    hash_buffer.push_back(0);
    appendU64Le(hash_buffer, static_cast<uint64_t>(bytes.size()));
    appendHashBytes(hash_buffer, bytes.data(), bytes.size());

    if (!scanSlangDependenciesRecursive(bytes, resolved.parent_path(), root_dir,
                                        visited, hash_buffer)) {
      return false;
    }
  }
  return true;
}

bool computeTransitiveSlangSourceHash(const SlangFile& root_file,
                                      uint8_t out_hash[32]) {
  const std::filesystem::path root_path =
      canonicalKeyPath(std::filesystem::path(root_file.resolved.c_str()));
  const std::filesystem::path root_dir =
      canonicalKeyPath(std::filesystem::path(root_file.directory.c_str()));
  const eastl::string root_canon = pathToUtf8(root_path);
  const eastl::string root_name = pathToUtf8(root_path.filename());

  eastl::vector<eastl::string> visited;
  visited.push_back(root_canon);

  eastl::vector<uint8_t> hash_buffer;
  hash_buffer.reserve(root_file.code.size() + 4096);
  appendHashBytes(hash_buffer, root_name.data(), root_name.size());
  hash_buffer.push_back(0);
  appendU64Le(hash_buffer, static_cast<uint64_t>(root_file.code.size()));
  appendHashBytes(hash_buffer, root_file.code.data(), root_file.code.size());

  if (!scanSlangDependenciesRecursive(root_file.code, root_dir, root_dir,
                                      visited, hash_buffer)) {
    return false;
  }

  sha256(hash_buffer.data(), hash_buffer.size(), out_hash);
  return true;
}

bool isDescriptorParameter(slang::VariableLayoutReflection* var) {
  if (var == nullptr || var->getTypeLayout() == nullptr) {
    return false;
  }
  const slang::ParameterCategory category = var->getCategory();
  if (category == slang::ParameterCategory::VaryingInput ||
      category == slang::ParameterCategory::VaryingOutput ||
      category == slang::ParameterCategory::Uniform ||
      category == slang::ParameterCategory::None ||
      category == slang::ParameterCategory::PushConstantBuffer) {
    return false;
  }
  if (category == slang::ParameterCategory::Mixed) {
    const unsigned count = var->getCategoryCount();
    for (unsigned i = 0; i < count; ++i) {
      const slang::ParameterCategory inner = var->getCategoryByIndex(i);
      if (inner == slang::ParameterCategory::DescriptorTableSlot ||
          inner == slang::ParameterCategory::ConstantBuffer ||
          inner == slang::ParameterCategory::ShaderResource ||
          inner == slang::ParameterCategory::UnorderedAccess ||
          inner == slang::ParameterCategory::SamplerState) {
        return true;
      }
    }
    return false;
  }
  return category == slang::ParameterCategory::DescriptorTableSlot ||
         category == slang::ParameterCategory::ConstantBuffer ||
         category == slang::ParameterCategory::ShaderResource ||
         category == slang::ParameterCategory::UnorderedAccess ||
         category == slang::ParameterCategory::SamplerState;
}

bool tryDescriptorKindFromType(slang::TypeReflection* type,
                               const char* parameter_name,
                               ShaderDescriptorKind& out_kind,
                               eastl::string* out_error) {
  if (type == nullptr) {
    if (out_error) *out_error = "Shader resource layout type is null";
    return false;
  }
  slang::TypeReflection* unwrapped = type->unwrapArray();
  if (unwrapped == nullptr) {
    unwrapped = type;
  }
  const slang::TypeReflection::Kind kind = unwrapped->getKind();
  switch (kind) {
    case slang::TypeReflection::Kind::ConstantBuffer:
    case slang::TypeReflection::Kind::ParameterBlock:
      out_kind = ShaderDescriptorKind::UniformBuffer;
      return true;
    case slang::TypeReflection::Kind::SamplerState:
      out_kind = ShaderDescriptorKind::Sampler;
      return true;
    case slang::TypeReflection::Kind::Resource:
    case slang::TypeReflection::Kind::TextureBuffer: {
      const SlangResourceShape shape = unwrapped->getResourceShape();
      const SlangResourceAccess access = unwrapped->getResourceAccess();
      const SlangResourceShape base =
          static_cast<SlangResourceShape>(shape & SLANG_RESOURCE_BASE_SHAPE_MASK);
      const bool uav = access == SLANG_RESOURCE_ACCESS_READ_WRITE ||
                       access == SLANG_RESOURCE_ACCESS_WRITE;
      if (base == SLANG_STRUCTURED_BUFFER || base == SLANG_BYTE_ADDRESS_BUFFER ||
          base == SLANG_TEXTURE_BUFFER) {
        out_kind = ShaderDescriptorKind::StorageBuffer;
        return true;
      }
      out_kind = uav ? ShaderDescriptorKind::StorageImage
                     : ShaderDescriptorKind::SampledImage;
      return true;
    }
    default:
      if (out_error) {
        *out_error = "unsupported Shader resource layout type kind for '";
        *out_error += (parameter_name != nullptr ? parameter_name : "<unnamed>");
        *out_error += "'";
      }
      return false;
  }
}

bool tryDescriptorKindFromParameter(slang::VariableLayoutReflection* var,
                                    ShaderDescriptorKind& out_kind,
                                    eastl::string* out_error) {
  const char* name = var != nullptr ? var->getName() : nullptr;
  if (var != nullptr) {
    slang::TypeLayoutReflection* type_layout = var->getTypeLayout();
    if (type_layout != nullptr) {
      slang::TypeReflection* layout_type = type_layout->getType();
      if (layout_type != nullptr) {
        return tryDescriptorKindFromType(layout_type, name, out_kind,
                                         out_error);
      }
    }
  }
  slang::TypeReflection* type = var != nullptr ? var->getType() : nullptr;
  return tryDescriptorKindFromType(type, name, out_kind, out_error);
}

uint32_t stageMaskFromSlang(SlangStage stage) {
  switch (stage) {
    case SLANG_STAGE_VERTEX:
      return k_shader_stage_vertex;
    case SLANG_STAGE_FRAGMENT:
      return k_shader_stage_fragment;
    case SLANG_STAGE_COMPUTE:
      return k_shader_stage_compute;
    case SLANG_STAGE_AMPLIFICATION:
      return k_shader_stage_task;
    case SLANG_STAGE_MESH:
      return k_shader_stage_mesh;
    default:
      return k_shader_stage_vertex | k_shader_stage_fragment;
  }
}

bool isPushConstantParameter(slang::VariableLayoutReflection* var) {
  if (var == nullptr || var->getTypeLayout() == nullptr) {
    return false;
  }
  const slang::ParameterCategory category = var->getCategory();
  if (category == slang::ParameterCategory::PushConstantBuffer) {
    return true;
  }
  if (category == slang::ParameterCategory::Mixed) {
    const unsigned count = var->getCategoryCount();
    for (unsigned i = 0; i < count; ++i) {
      if (var->getCategoryByIndex(i) ==
          slang::ParameterCategory::PushConstantBuffer) {
        return true;
      }
    }
  }
  return false;
}

uint32_t pushConstantByteSizeFromVar(slang::VariableLayoutReflection* var) {
  if (!var) return 0u;
  slang::TypeLayoutReflection* tl = var->getTypeLayout();
  if (!tl) return 0u;
  slang::TypeLayoutReflection* elem = tl->getElementTypeLayout();
  if (elem != nullptr) {
    const size_t sz = elem->getSize(slang::ParameterCategory::Uniform);
    if (sz != SLANG_UNBOUNDED_SIZE && sz > 0u) {
      return static_cast<uint32_t>(sz);
    }
  }
  const size_t sz = tl->getSize(slang::ParameterCategory::Uniform);
  if (sz != SLANG_UNBOUNDED_SIZE && sz > 0u) {
    return static_cast<uint32_t>(sz);
  }
  return 0u;
}

bool tryExtractShaderResourceLayout(slang::IComponentType* linked,
                                    ShaderResourceLayout& out_layout,
                                    eastl::string* out_error) {
  if (!linked) {
    if (out_error) *out_error = "linked Slang program is null";
    return false;
  }
  Slang::ComPtr<slang::IBlob> diagnostics;
  slang::ProgramLayout* program_layout = linked->getLayout(0, diagnostics.writeRef());
  logDiagnostics("layout diagnostics", diagnostics.get());
  if (program_layout == nullptr) {
    if (out_error) {
      *out_error = "failed to get ProgramLayout from linked program";
      const eastl::string d = diagnosticsToString(diagnostics.get());
      if (!d.empty()) {
        *out_error += ": ";
        *out_error += d;
      }
    }
    return false;
  }

  ShaderResourceLayout layout;
  const unsigned param_count = program_layout->getParameterCount();
  for (unsigned i = 0; i < param_count; ++i) {
    slang::VariableLayoutReflection* var = program_layout->getParameterByIndex(i);
    if (isPushConstantParameter(var)) {
      const uint32_t pc_sz = pushConstantByteSizeFromVar(var);
      if (pc_sz > layout.push_constant_size) {
        layout.push_constant_size = pc_sz;
      }
    }
    if (!isDescriptorParameter(var)) {
      continue;
    }
    unsigned set = var->getBindingSpace();
    unsigned binding = var->getBindingIndex();
    if (set == static_cast<unsigned>(SLANG_UNKNOWN_SIZE) ||
        binding == static_cast<unsigned>(SLANG_UNKNOWN_SIZE)) {
      const size_t slot_set =
          var->getBindingSpace(slang::ParameterCategory::DescriptorTableSlot);
      const size_t slot_binding =
          var->getOffset(slang::ParameterCategory::DescriptorTableSlot);
      if (slot_set == SLANG_UNKNOWN_SIZE || slot_binding == SLANG_UNKNOWN_SIZE) {
        if (out_error) {
          *out_error = "Shader resource layout has unresolved binding";
        }
        return false;
      }
      set = static_cast<unsigned>(slot_set);
      binding = static_cast<unsigned>(slot_binding);
    }
    if (set > 1) {
      if (out_error) {
        *out_error = "Shader resource layout set must be 0 or 1";
      }
      return false;
    }
    ShaderResourceBinding resource{};
    resource.set = set;
    resource.binding = binding;
    if (!tryDescriptorKindFromParameter(var, resource.kind, out_error)) {
      return false;
    }
    resource.stage_mask = stageMaskFromSlang(var->getStage());
    if (layout.count >= k_max_expected_descriptor_bindings) {
      if (out_error) {
        *out_error =
            "Shader resource layout exceeds max descriptor bindings";
      }
      return false;
    }
    layout.bindings[layout.count++] = resource;
  }
  const SlangUInt ep_count = program_layout->getEntryPointCount();
  for (SlangUInt ei = 0; ei < ep_count; ++ei) {
    slang::EntryPointReflection* ep = program_layout->getEntryPointByIndex(ei);
    if (!ep) continue;
    slang::VariableLayoutReflection* ep_var = ep->getVarLayout();
    if (isPushConstantParameter(ep_var)) {
      const uint32_t pc_sz = pushConstantByteSizeFromVar(ep_var);
      if (pc_sz > layout.push_constant_size) {
        layout.push_constant_size = pc_sz;
      }
    }
    slang::TypeLayoutReflection* ep_tl = ep_var ? ep_var->getTypeLayout() : nullptr;
    if (ep_tl && ep_tl->getKind() == slang::TypeReflection::Kind::Struct) {
      const unsigned fc = ep_tl->getFieldCount();
      for (unsigned fi = 0; fi < fc; ++fi) {
        slang::VariableLayoutReflection* fv = ep_tl->getFieldByIndex(fi);
        if (isPushConstantParameter(fv)) {
          const uint32_t pc_sz = pushConstantByteSizeFromVar(fv);
          if (pc_sz > layout.push_constant_size) {
            layout.push_constant_size = pc_sz;
          }
        }
      }
    }
  }
  out_layout = layout;
  return true;
}

ShaderResourceLayout extractShaderResourceLayout(slang::IComponentType* linked) {
  ShaderResourceLayout layout{};
  eastl::string err;
  if (!tryExtractShaderResourceLayout(linked, layout, &err)) {
    LOG_FATAL("[SlangCompiler] {}", err.c_str());
  }
  return layout;
}

bool tryCopyEntryPointSpirv(slang::IComponentType* linked, SlangInt entry_index,
                            const char* entry_name,
                            SlangCompiler::ShaderResult& out_result,
                            eastl::string* out_error) {
  Slang::ComPtr<slang::IBlob> diagnostics;
  Slang::ComPtr<slang::IBlob> spirv_blob;
  const SlangResult result = linked->getEntryPointCode(
      entry_index, 0, spirv_blob.writeRef(), diagnostics.writeRef());
  logDiagnostics("code generation diagnostics", diagnostics.get());
  if (SLANG_FAILED(result) || !spirv_blob) {
    if (out_error) {
      *out_error = "failed to generate SPIR-V for entry '";
      *out_error += entry_name;
      *out_error += "'";
      const eastl::string d = diagnosticsToString(diagnostics.get());
      if (!d.empty()) {
        *out_error += ": ";
        *out_error += d;
      }
    }
    return false;
  }

  SlangCompiler::ShaderResult shader_result;
  shader_result.entry_point_name =
      eastl::string(entry_name, std::strlen(entry_name));
  const size_t spirv_size = spirv_blob->getBufferSize();
  shader_result.spirv_code.resize(spirv_size);
  std::memcpy(shader_result.spirv_code.data(), spirv_blob->getBufferPointer(),
              spirv_size);
  out_result = std::move(shader_result);
  return true;
}

SlangCompiler::ShaderResult copyEntryPointSpirv(slang::IComponentType* linked,
                                                SlangInt entry_index,
                                                const char* entry_name) {
  SlangCompiler::ShaderResult result{};
  eastl::string err;
  if (!tryCopyEntryPointSpirv(linked, entry_index, entry_name, result, &err)) {
    LOG_FATAL("[SlangCompiler] {}", err.c_str());
  }
  return result;
}

}  // namespace

SlangCompiler::~SlangCompiler() { shutdown(); }

void SlangCompiler::initialize() {
  if (m_global_session) return;

  SlangResult result = slang::createGlobalSession(
      reinterpret_cast<slang::IGlobalSession**>(&m_global_session));
  if (SLANG_FAILED(result) || !m_global_session) {
    LOG_FATAL(
        "[SlangCompiler::initialize] failed to create Slang global session");
  }

  LOG_INFO("[SlangCompiler] initialized Slang shader compiler");
}

const char* SlangCompiler::buildTag() const {
  ASSERT(m_global_session);
  return slangBuildTag(m_global_session);
}

void SlangCompiler::shutdown() {
  if (m_global_session) {
    m_global_session->release();
    m_global_session = nullptr;
    LOG_INFO("[SlangCompiler] shutdown");
  }
}

SlangCompiler::ShaderResult SlangCompiler::compileShader(
    const char* source_path, const char* entry_point, int stage) {
  (void)stage;
  ASSERT(m_global_session);
  ASSERT(source_path);
  ASSERT(entry_point);

  const SlangFile slang_file = loadSlangFile(source_path);

  m_last_bytecode_hit = false;
  uint8_t source_hash[32]{};
  const bool cache_key_valid =
      computeTransitiveSlangSourceHash(slang_file, source_hash);
  const char* slang_tag = slangBuildTag(m_global_session);
  CachedShaderSpirv cached;
  if (cache_key_valid &&
      tryLoadShaderBytecode(source_hash, slang_tag, k_spirv_profile_name,
                            entry_point, &cached)) {
    m_last_bytecode_hit = true;
    ShaderResult shader_result;
    shader_result.entry_point_name =
        eastl::string(entry_point, std::strlen(entry_point));
    shader_result.spirv_code = cached.spirv;
    LOG_INFO(
        "[SlangCompiler] bytecode cache hit '{}' entry '{}' -> {} bytes SPIR-V",
        source_path, entry_point, shader_result.spirv_code.size());
    return shader_result;
  }
  LOG_INFO("[SlangCompiler] bytecode cache miss '{}' entry '{}'", source_path,
           entry_point);

  slang::TargetDesc target_desc{};
  target_desc.format = SLANG_SPIRV;
  target_desc.profile = m_global_session->findProfile(k_spirv_profile_name);

  slang::CompilerOptionEntry options[] = {
      {slang::CompilerOptionName::EmitSpirvDirectly,
       {slang::CompilerOptionValueKind::Int, 1, 0, nullptr, nullptr}},
      {slang::CompilerOptionName::VulkanUseEntryPointName,
       {slang::CompilerOptionValueKind::Int, 1, 0, nullptr, nullptr}},
  };

  slang::SessionDesc session_desc{};
  session_desc.targets = &target_desc;
  session_desc.targetCount = 1;
  session_desc.compilerOptionEntries = options;
  session_desc.compilerOptionEntryCount = sizeof(options) / sizeof(options[0]);
  session_desc.defaultMatrixLayoutMode = SLANG_MATRIX_LAYOUT_COLUMN_MAJOR;
  const char* search_paths[1]{};
  applySlangSearchPath(session_desc, search_paths, slang_file);

  Slang::ComPtr<slang::ISession> session;
  SlangResult result =
      m_global_session->createSession(session_desc, session.writeRef());
  if (SLANG_FAILED(result) || !session) {
    LOG_FATAL("[SlangCompiler::compileShader] failed to create Slang session");
  }

  Slang::ComPtr<slang::IBlob> diagnostics_blob;
  Slang::ComPtr<slang::IModule> shader_module(
      session->loadModuleFromSourceString("shader", slang_file.resolved.c_str(),
                                          slang_file.code.c_str(),
                                          diagnostics_blob.writeRef()));
  logDiagnostics("compilation diagnostics", diagnostics_blob.get());
  if (!shader_module) {
    agentLogSlangInclude("Q", "slang_compiler.cpp:compileShader", "slang-include",
                         slang_file, 0);
    LOG_FATAL("[SlangCompiler::compileShader] failed to load module from: {}",
              source_path);
  }

  Slang::ComPtr<slang::IEntryPoint> entry_point_obj;
  result = shader_module->findEntryPointByName(entry_point,
                                               entry_point_obj.writeRef());
  if (SLANG_FAILED(result) || !entry_point_obj) {
    LOG_FATAL(
        "[SlangCompiler::compileShader] entry point '{}' not found in: {}",
        entry_point, source_path);
  }

  slang::IComponentType* components[] = {shader_module, entry_point_obj};
  Slang::ComPtr<slang::IComponentType> composed_program;
  diagnostics_blob = nullptr;
  result = session->createCompositeComponentType(
      components, 2, composed_program.writeRef(), diagnostics_blob.writeRef());
  logDiagnostics("composition diagnostics", diagnostics_blob.get());
  if (SLANG_FAILED(result) || !composed_program) {
    LOG_FATAL(
        "[SlangCompiler::compileShader] failed to compose program for: {}",
        source_path);
  }

  Slang::ComPtr<slang::IComponentType> linked_program;
  diagnostics_blob = nullptr;
  result = composed_program->link(linked_program.writeRef(),
                                  diagnostics_blob.writeRef());
  logDiagnostics("link diagnostics", diagnostics_blob.get());
  if (SLANG_FAILED(result) || !linked_program) {
    LOG_FATAL("[SlangCompiler::compileShader] failed to link program for: {}",
              source_path);
  }

  ShaderResult shader_result =
      copyEntryPointSpirv(linked_program, 0, entry_point);
  if (cache_key_valid) {
    CachedShaderSpirv stored;
    stored.spirv = shader_result.spirv_code;
    tryStoreShaderBytecode(source_hash, slang_tag, k_spirv_profile_name,
                           entry_point, stored);
  }
  LOG_INFO("[SlangCompiler] compiled '{}' entry '{}' -> {} bytes SPIR-V",
           source_path, entry_point, shader_result.spirv_code.size());
  return shader_result;
}

bool SlangCompiler::tryCompileGraphicsProgram(
    const char* source_path, const char* vertex_entry,
    const char* fragment_entry, GraphicsProgramResult& out_program,
    eastl::string* out_error) {
  out_program = {};
  if (!m_global_session) {
    if (out_error) *out_error = "SlangCompiler is not initialized";
    return false;
  }
  if (!source_path || !vertex_entry || !fragment_entry) {
    if (out_error) *out_error = "Shader path or entry point is null";
    return false;
  }

  SlangFile slang_file;
  if (!tryLoadSlangFile(source_path, slang_file, out_error)) {
    return false;
  }

  m_last_bytecode_hit = false;
  uint8_t source_hash[32]{};
  const bool cache_key_valid =
      computeTransitiveSlangSourceHash(slang_file, source_hash);
  const char* slang_tag = slangBuildTag(m_global_session);
  CachedGraphicsProgram cached;
  if (cache_key_valid &&
      tryLoadGraphicsBytecode(source_hash, slang_tag, k_spirv_profile_name,
                              vertex_entry, fragment_entry, &cached)) {
    m_last_bytecode_hit = true;
    out_program.vertex.entry_point_name =
        eastl::string(vertex_entry, std::strlen(vertex_entry));
    out_program.vertex.spirv_code = cached.vertex_spirv;
    out_program.fragment.entry_point_name =
        eastl::string(fragment_entry, std::strlen(fragment_entry));
    out_program.fragment.spirv_code = cached.fragment_spirv;
    out_program.layout = cached.layout;
    LOG_INFO(
        "[SlangCompiler] bytecode cache hit graphics '{}' VS {} bytes FS {} "
        "bytes, {} descriptor bindings",
        source_path, out_program.vertex.spirv_code.size(),
        out_program.fragment.spirv_code.size(), out_program.layout.count);
    return true;
  }
  LOG_INFO("[SlangCompiler] bytecode cache miss graphics '{}'", source_path);

  slang::TargetDesc target_desc{};
  target_desc.format = SLANG_SPIRV;
  target_desc.profile = m_global_session->findProfile(k_spirv_profile_name);

  slang::CompilerOptionEntry options[] = {
      {slang::CompilerOptionName::EmitSpirvDirectly,
       {slang::CompilerOptionValueKind::Int, 1, 0, nullptr, nullptr}},
      {slang::CompilerOptionName::VulkanUseEntryPointName,
       {slang::CompilerOptionValueKind::Int, 1, 0, nullptr, nullptr}},
  };

  slang::SessionDesc session_desc{};
  session_desc.targets = &target_desc;
  session_desc.targetCount = 1;
  session_desc.compilerOptionEntries = options;
  session_desc.compilerOptionEntryCount = sizeof(options) / sizeof(options[0]);
  session_desc.defaultMatrixLayoutMode = SLANG_MATRIX_LAYOUT_COLUMN_MAJOR;
  const char* search_paths[1]{};
  applySlangSearchPath(session_desc, search_paths, slang_file);

  Slang::ComPtr<slang::ISession> session;
  SlangResult result =
      m_global_session->createSession(session_desc, session.writeRef());
  if (SLANG_FAILED(result) || !session) {
    if (out_error) *out_error = "failed to create Slang session";
    return false;
  }

  Slang::ComPtr<slang::IBlob> diagnostics_blob;
  Slang::ComPtr<slang::IModule> shader_module(
      session->loadModuleFromSourceString("shader", slang_file.resolved.c_str(),
                                          slang_file.code.c_str(),
                                          diagnostics_blob.writeRef()));
  logDiagnostics("compilation diagnostics", diagnostics_blob.get());
  agentLogSlangInclude("Q", "slang_compiler.cpp:tryCompileGraphicsProgram",
                       "slang-include", slang_file,
                       shader_module ? 1 : 0);
  if (!shader_module) {
    if (out_error) {
      *out_error = "failed to load Slang module from '";
      *out_error += source_path;
      *out_error += "'";
      const eastl::string d = diagnosticsToString(diagnostics_blob.get());
      if (!d.empty()) {
        *out_error += ": ";
        *out_error += d;
      }
    }
    return false;
  }

  Slang::ComPtr<slang::IEntryPoint> vertex_obj;
  result = shader_module->findEntryPointByName(vertex_entry,
                                               vertex_obj.writeRef());
  if (SLANG_FAILED(result) || !vertex_obj) {
    if (out_error) {
      *out_error = "entry point '";
      *out_error += vertex_entry;
      *out_error += "' not found in '";
      *out_error += source_path;
      *out_error += "'";
    }
    return false;
  }

  Slang::ComPtr<slang::IEntryPoint> fragment_obj;
  result = shader_module->findEntryPointByName(fragment_entry,
                                               fragment_obj.writeRef());
  if (SLANG_FAILED(result) || !fragment_obj) {
    if (out_error) {
      *out_error = "entry point '";
      *out_error += fragment_entry;
      *out_error += "' not found in '";
      *out_error += source_path;
      *out_error += "'";
    }
    return false;
  }

  slang::IComponentType* components[] = {shader_module, vertex_obj,
                                         fragment_obj};
  Slang::ComPtr<slang::IComponentType> composed_program;
  diagnostics_blob = nullptr;
  result = session->createCompositeComponentType(
      components, 3, composed_program.writeRef(), diagnostics_blob.writeRef());
  logDiagnostics("composition diagnostics", diagnostics_blob.get());
  if (SLANG_FAILED(result) || !composed_program) {
    if (out_error) {
      *out_error = "failed to compose graphics program";
      const eastl::string d = diagnosticsToString(diagnostics_blob.get());
      if (!d.empty()) {
        *out_error += ": ";
        *out_error += d;
      }
    }
    return false;
  }

  Slang::ComPtr<slang::IComponentType> linked_program;
  diagnostics_blob = nullptr;
  result = composed_program->link(linked_program.writeRef(),
                                  diagnostics_blob.writeRef());
  logDiagnostics("link diagnostics", diagnostics_blob.get());
  if (SLANG_FAILED(result) || !linked_program) {
    if (out_error) {
      *out_error = "failed to link graphics program";
      const eastl::string d = diagnosticsToString(diagnostics_blob.get());
      if (!d.empty()) {
        *out_error += ": ";
        *out_error += d;
      }
    }
    return false;
  }

  GraphicsProgramResult program;
  if (!tryExtractShaderResourceLayout(linked_program, program.layout,
                                      out_error)) {
    return false;
  }
  if (!tryCopyEntryPointSpirv(linked_program, 0, vertex_entry, program.vertex,
                              out_error)) {
    return false;
  }
  if (!tryCopyEntryPointSpirv(linked_program, 1, fragment_entry,
                              program.fragment, out_error)) {
    return false;
  }

  if (cache_key_valid) {
    CachedGraphicsProgram stored;
    stored.vertex_spirv = program.vertex.spirv_code;
    stored.fragment_spirv = program.fragment.spirv_code;
    stored.layout = program.layout;
    tryStoreGraphicsBytecode(source_hash, slang_tag, k_spirv_profile_name,
                             vertex_entry, fragment_entry, stored);
  }

  LOG_INFO(
      "[SlangCompiler] compiled graphics '{}' VS {} bytes FS {} bytes, {} "
      "descriptor bindings",
      source_path, program.vertex.spirv_code.size(),
      program.fragment.spirv_code.size(), program.layout.count);
  out_program = std::move(program);
  return true;
}

SlangCompiler::GraphicsProgramResult SlangCompiler::compileGraphicsProgram(
    const char* source_path, const char* vertex_entry,
    const char* fragment_entry) {
  GraphicsProgramResult program;
  eastl::string err;
  if (!tryCompileGraphicsProgram(source_path, vertex_entry, fragment_entry,
                                 program, &err)) {
    LOG_FATAL("[SlangCompiler::compileGraphicsProgram] {}", err.c_str());
  }
  return program;
}

bool SlangCompiler::tryCompileComputeProgram(
    const char* source_path, const char* entry_point,
    ComputeProgramResult& out_program, eastl::string* out_error) {
  out_program = {};
  if (!m_global_session) {
    if (out_error) *out_error = "SlangCompiler is not initialized";
    return false;
  }
  if (!source_path || !entry_point) {
    if (out_error) *out_error = "Shader path or entry point is null";
    return false;
  }

  SlangFile slang_file;
  if (!tryLoadSlangFile(source_path, slang_file, out_error)) {
    return false;
  }

  m_last_bytecode_hit = false;
  uint8_t source_hash[32]{};
  const bool cache_key_valid =
      computeTransitiveSlangSourceHash(slang_file, source_hash);
  const char* slang_tag = slangBuildTag(m_global_session);
  CachedGraphicsProgram cached;
  if (cache_key_valid &&
      tryLoadGraphicsBytecode(source_hash, slang_tag, k_spirv_profile_name,
                              entry_point, "__compute__", &cached) &&
      cached.fragment_spirv.empty()) {
    m_last_bytecode_hit = true;
    out_program.compute.entry_point_name =
        eastl::string(entry_point, std::strlen(entry_point));
    out_program.compute.spirv_code = cached.vertex_spirv;
    out_program.layout = cached.layout;
    LOG_INFO(
        "[SlangCompiler] bytecode cache hit compute '{}' {} bytes, {} "
        "descriptor bindings",
        source_path, out_program.compute.spirv_code.size(),
        out_program.layout.count);
    return true;
  }
  LOG_INFO("[SlangCompiler] bytecode cache miss compute '{}'", source_path);

  slang::TargetDesc target_desc{};
  target_desc.format = SLANG_SPIRV;
  target_desc.profile = m_global_session->findProfile(k_spirv_profile_name);

  slang::CompilerOptionEntry options[] = {
      {slang::CompilerOptionName::EmitSpirvDirectly,
       {slang::CompilerOptionValueKind::Int, 1, 0, nullptr, nullptr}},
      {slang::CompilerOptionName::VulkanUseEntryPointName,
       {slang::CompilerOptionValueKind::Int, 1, 0, nullptr, nullptr}},
  };

  slang::SessionDesc session_desc{};
  session_desc.targets = &target_desc;
  session_desc.targetCount = 1;
  session_desc.compilerOptionEntries = options;
  session_desc.compilerOptionEntryCount = sizeof(options) / sizeof(options[0]);
  session_desc.defaultMatrixLayoutMode = SLANG_MATRIX_LAYOUT_COLUMN_MAJOR;
  const char* search_paths[1]{};
  applySlangSearchPath(session_desc, search_paths, slang_file);

  Slang::ComPtr<slang::ISession> session;
  SlangResult result =
      m_global_session->createSession(session_desc, session.writeRef());
  if (SLANG_FAILED(result) || !session) {
    if (out_error) *out_error = "failed to create Slang session";
    return false;
  }

  Slang::ComPtr<slang::IBlob> diagnostics_blob;
  Slang::ComPtr<slang::IModule> shader_module(
      session->loadModuleFromSourceString("shader", slang_file.resolved.c_str(),
                                          slang_file.code.c_str(),
                                          diagnostics_blob.writeRef()));
  logDiagnostics("compilation diagnostics", diagnostics_blob.get());
  if (!shader_module) {
    agentLogSlangInclude("Q", "slang_compiler.cpp:tryCompileComputeProgram",
                         "slang-include", slang_file, 0);
    if (out_error) {
      *out_error = "failed to load Slang module from '";
      *out_error += source_path;
      *out_error += "'";
      const eastl::string d = diagnosticsToString(diagnostics_blob.get());
      if (!d.empty()) {
        *out_error += ": ";
        *out_error += d;
      }
    }
    return false;
  }

  Slang::ComPtr<slang::IEntryPoint> entry_obj;
  result = shader_module->findEntryPointByName(entry_point, entry_obj.writeRef());
  if (SLANG_FAILED(result) || !entry_obj) {
    if (out_error) {
      *out_error = "entry point '";
      *out_error += entry_point;
      *out_error += "' not found in '";
      *out_error += source_path;
      *out_error += "'";
    }
    return false;
  }

  slang::IComponentType* components[] = {shader_module, entry_obj};
  Slang::ComPtr<slang::IComponentType> composed_program;
  diagnostics_blob = nullptr;
  result = session->createCompositeComponentType(
      components, 2, composed_program.writeRef(), diagnostics_blob.writeRef());
  logDiagnostics("composition diagnostics", diagnostics_blob.get());
  if (SLANG_FAILED(result) || !composed_program) {
    if (out_error) {
      *out_error = "failed to compose compute program";
      const eastl::string d = diagnosticsToString(diagnostics_blob.get());
      if (!d.empty()) {
        *out_error += ": ";
        *out_error += d;
      }
    }
    return false;
  }

  Slang::ComPtr<slang::IComponentType> linked_program;
  diagnostics_blob = nullptr;
  result = composed_program->link(linked_program.writeRef(),
                                  diagnostics_blob.writeRef());
  logDiagnostics("link diagnostics", diagnostics_blob.get());
  if (SLANG_FAILED(result) || !linked_program) {
    if (out_error) {
      *out_error = "failed to link compute program";
      const eastl::string d = diagnosticsToString(diagnostics_blob.get());
      if (!d.empty()) {
        *out_error += ": ";
        *out_error += d;
      }
    }
    return false;
  }

  ComputeProgramResult program;
  if (!tryExtractShaderResourceLayout(linked_program, program.layout,
                                      out_error)) {
    return false;
  }
  if (!tryCopyEntryPointSpirv(linked_program, 0, entry_point, program.compute,
                              out_error)) {
    return false;
  }

  if (cache_key_valid) {
    CachedGraphicsProgram stored;
    stored.vertex_spirv = program.compute.spirv_code;
    stored.layout = program.layout;
    tryStoreGraphicsBytecode(source_hash, slang_tag, k_spirv_profile_name,
                             entry_point, "__compute__", stored);
  }

  LOG_INFO(
      "[SlangCompiler] compiled compute '{}' {} bytes, {} descriptor bindings",
      source_path, program.compute.spirv_code.size(), program.layout.count);
  out_program = std::move(program);
  return true;
}

SlangCompiler::ComputeProgramResult SlangCompiler::compileComputeProgram(
    const char* source_path, const char* entry_point) {
  ComputeProgramResult program;
  eastl::string err;
  if (!tryCompileComputeProgram(source_path, entry_point, program, &err)) {
    LOG_FATAL("[SlangCompiler::compileComputeProgram] {}", err.c_str());
  }
  return program;
}

SlangCompiler::MeshProgramResult SlangCompiler::compileMeshProgram(
    const char* source_path, const char* task_entry, const char* mesh_entry,
    const char* fragment_entry) {
  ASSERT(m_global_session);
  ASSERT(source_path);
  ASSERT(task_entry);
  ASSERT(mesh_entry);
  ASSERT(fragment_entry);

  const SlangFile slang_file = loadSlangFile(source_path);
  m_last_bytecode_hit = false;

  uint8_t source_hash[32]{};
  const bool cache_key_valid =
      computeTransitiveSlangSourceHash(slang_file, source_hash);
  const char* slang_tag = slangBuildTag(m_global_session);
  CachedMeshProgram cached;
  if (cache_key_valid &&
      tryLoadMeshBytecode(source_hash, slang_tag, k_spirv_profile_name,
                          task_entry, mesh_entry, fragment_entry, &cached)) {
    m_last_bytecode_hit = true;
    MeshProgramResult program;
    program.task.entry_point_name =
        eastl::string(task_entry, std::strlen(task_entry));
    program.task.spirv_code = cached.task_spirv;
    program.mesh.entry_point_name =
        eastl::string(mesh_entry, std::strlen(mesh_entry));
    program.mesh.spirv_code = cached.mesh_spirv;
    program.fragment.entry_point_name =
        eastl::string(fragment_entry, std::strlen(fragment_entry));
    program.fragment.spirv_code = cached.fragment_spirv;
    program.layout = cached.layout;
    LOG_INFO(
        "[SlangCompiler] bytecode cache hit mesh '{}' task {} mesh {} FS {} "
        "bytes, {} descriptor bindings",
        source_path, program.task.spirv_code.size(),
        program.mesh.spirv_code.size(), program.fragment.spirv_code.size(),
        program.layout.count);
    return program;
  }
  LOG_INFO("[SlangCompiler] bytecode cache miss mesh '{}'", source_path);

  slang::TargetDesc target_desc{};
  target_desc.format = SLANG_SPIRV;
  target_desc.profile = m_global_session->findProfile(k_spirv_profile_name);

  slang::CompilerOptionEntry options[] = {
      {slang::CompilerOptionName::EmitSpirvDirectly,
       {slang::CompilerOptionValueKind::Int, 1, 0, nullptr, nullptr}},
      {slang::CompilerOptionName::VulkanUseEntryPointName,
       {slang::CompilerOptionValueKind::Int, 1, 0, nullptr, nullptr}},
  };

  slang::SessionDesc session_desc{};
  session_desc.targets = &target_desc;
  session_desc.targetCount = 1;
  session_desc.compilerOptionEntries = options;
  session_desc.compilerOptionEntryCount = sizeof(options) / sizeof(options[0]);
  session_desc.defaultMatrixLayoutMode = SLANG_MATRIX_LAYOUT_COLUMN_MAJOR;
  const char* search_paths[1]{};
  applySlangSearchPath(session_desc, search_paths, slang_file);

  Slang::ComPtr<slang::ISession> session;
  SlangResult result =
      m_global_session->createSession(session_desc, session.writeRef());
  if (SLANG_FAILED(result) || !session) {
    LOG_FATAL("[SlangCompiler::compileMeshProgram] failed to create Slang session");
  }

  Slang::ComPtr<slang::IBlob> diagnostics_blob;
  Slang::ComPtr<slang::IModule> shader_module(
      session->loadModuleFromSourceString("shader", slang_file.resolved.c_str(),
                                          slang_file.code.c_str(),
                                          diagnostics_blob.writeRef()));
  logDiagnostics("compilation diagnostics", diagnostics_blob.get());
  agentLogSlangInclude("Q", "slang_compiler.cpp:compileMeshProgram",
                       "slang-include", slang_file, shader_module ? 1 : 0);
  if (!shader_module) {
    LOG_FATAL(
        "[SlangCompiler::compileMeshProgram] failed to load module from: {}",
        source_path);
  }

  Slang::ComPtr<slang::IEntryPoint> task_obj;
  result = shader_module->findEntryPointByName(task_entry, task_obj.writeRef());
  if (SLANG_FAILED(result) || !task_obj) {
    LOG_FATAL(
        "[SlangCompiler::compileMeshProgram] entry point '{}' not found in: {}",
        task_entry, source_path);
  }
  Slang::ComPtr<slang::IEntryPoint> mesh_obj;
  result = shader_module->findEntryPointByName(mesh_entry, mesh_obj.writeRef());
  if (SLANG_FAILED(result) || !mesh_obj) {
    LOG_FATAL(
        "[SlangCompiler::compileMeshProgram] entry point '{}' not found in: {}",
        mesh_entry, source_path);
  }
  Slang::ComPtr<slang::IEntryPoint> fragment_obj;
  result = shader_module->findEntryPointByName(fragment_entry,
                                               fragment_obj.writeRef());
  if (SLANG_FAILED(result) || !fragment_obj) {
    LOG_FATAL(
        "[SlangCompiler::compileMeshProgram] entry point '{}' not found in: {}",
        fragment_entry, source_path);
  }

  slang::IComponentType* components[] = {shader_module, task_obj, mesh_obj,
                                         fragment_obj};
  Slang::ComPtr<slang::IComponentType> composed_program;
  diagnostics_blob = nullptr;
  result = session->createCompositeComponentType(
      components, 4, composed_program.writeRef(), diagnostics_blob.writeRef());
  logDiagnostics("composition diagnostics", diagnostics_blob.get());
  if (SLANG_FAILED(result) || !composed_program) {
    LOG_FATAL(
        "[SlangCompiler::compileMeshProgram] failed to compose program for: {}",
        source_path);
  }

  Slang::ComPtr<slang::IComponentType> linked_program;
  diagnostics_blob = nullptr;
  result = composed_program->link(linked_program.writeRef(),
                                  diagnostics_blob.writeRef());
  logDiagnostics("link diagnostics", diagnostics_blob.get());
  if (SLANG_FAILED(result) || !linked_program) {
    LOG_FATAL(
        "[SlangCompiler::compileMeshProgram] failed to link program for: {}",
        source_path);
  }

  MeshProgramResult program;
  program.layout = extractShaderResourceLayout(linked_program);
  program.task = copyEntryPointSpirv(linked_program, 0, task_entry);
  program.mesh = copyEntryPointSpirv(linked_program, 1, mesh_entry);
  program.fragment = copyEntryPointSpirv(linked_program, 2, fragment_entry);
  if (cache_key_valid) {
    CachedMeshProgram stored;
    stored.task_spirv = program.task.spirv_code;
    stored.mesh_spirv = program.mesh.spirv_code;
    stored.fragment_spirv = program.fragment.spirv_code;
    stored.layout = program.layout;
    tryStoreMeshBytecode(source_hash, slang_tag, k_spirv_profile_name,
                         task_entry, mesh_entry, fragment_entry, stored);
  }
  LOG_INFO(
      "[SlangCompiler] compiled mesh '{}' task {} mesh {} FS {} bytes, {} "
      "descriptor bindings",
      source_path, program.task.spirv_code.size(), program.mesh.spirv_code.size(),
      program.fragment.spirv_code.size(), program.layout.count);
  return program;
}

SlangCompiler::ShaderResult SlangCompiler::compileShaderDxil(
    const char* source_path, const char* entry_point, int stage) {
  ASSERT(m_global_session);
  ASSERT(source_path);
  ASSERT(entry_point);
  (void)stage;

  const SlangFile slang_file = loadSlangFile(source_path);

  slang::TargetDesc target_desc{};
  target_desc.format = SLANG_DXIL;
  target_desc.profile = m_global_session->findProfile("sm_6_0");

  slang::SessionDesc session_desc{};
  session_desc.targets = &target_desc;
  session_desc.targetCount = 1;
  session_desc.defaultMatrixLayoutMode = SLANG_MATRIX_LAYOUT_COLUMN_MAJOR;
  const char* search_paths[1]{};
  applySlangSearchPath(session_desc, search_paths, slang_file);

  Slang::ComPtr<slang::ISession> session;
  SlangResult result =
      m_global_session->createSession(session_desc, session.writeRef());
  if (SLANG_FAILED(result) || !session) {
    LOG_FATAL(
        "[SlangCompiler::compileShaderDxil] failed to create Slang session");
  }

  Slang::ComPtr<slang::IBlob> diagnostics_blob;
  Slang::ComPtr<slang::IModule> shader_module(session->loadModuleFromSourceString(
      "shader", slang_file.resolved.c_str(), slang_file.code.c_str(),
      diagnostics_blob.writeRef()));

  if (!shader_module) {
    agentLogSlangInclude("Q", "slang_compiler.cpp:compileShaderDxil",
                         "slang-include", slang_file, 0);
    LOG_FATAL("[SlangCompiler::compileShaderDxil] failed to load module: {}",
              source_path);
  }

  Slang::ComPtr<slang::IEntryPoint> entry_point_obj;
  result = shader_module->findEntryPointByName(entry_point,
                                               entry_point_obj.writeRef());
  if (SLANG_FAILED(result) || !entry_point_obj) {
    LOG_FATAL("[SlangCompiler::compileShaderDxil] entry point '{}' not found",
              entry_point);
  }

  slang::IComponentType* components[] = {shader_module, entry_point_obj};
  Slang::ComPtr<slang::IComponentType> composed_program;
  result = session->createCompositeComponentType(
      components, 2, composed_program.writeRef(), diagnostics_blob.writeRef());
  if (SLANG_FAILED(result) || !composed_program) {
    LOG_FATAL("[SlangCompiler::compileShaderDxil] failed to compose program");
  }

  Slang::ComPtr<slang::IComponentType> linked_program;
  result = composed_program->link(linked_program.writeRef(),
                                  diagnostics_blob.writeRef());
  if (SLANG_FAILED(result) || !linked_program) {
    LOG_FATAL("[SlangCompiler::compileShaderDxil] failed to link program");
  }

  Slang::ComPtr<slang::IBlob> dxil_blob;
  result = linked_program->getEntryPointCode(0, 0, dxil_blob.writeRef(),
                                             diagnostics_blob.writeRef());
  if (SLANG_FAILED(result) || !dxil_blob) {
    LOG_FATAL("[SlangCompiler::compileShaderDxil] failed to generate DXIL");
  }

  ShaderResult shader_result;
  shader_result.entry_point_name =
      eastl::string(entry_point, std::strlen(entry_point));
  const size_t dxil_size = dxil_blob->getBufferSize();
  shader_result.dxil_code.resize(dxil_size);
  std::memcpy(shader_result.dxil_code.data(), dxil_blob->getBufferPointer(),
              dxil_size);

  LOG_INFO("[SlangCompiler] compiled '{}' entry '{}' -> {} bytes DXIL",
           source_path, entry_point, dxil_size);
  return shader_result;
}

}  // namespace Blunder
