#include "runtime/resource/asset/material_import_rules.h"

#include <yaml-cpp/yaml.h>

#include <cctype>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

#include "runtime/core/base/macro.h"

namespace Blunder {
namespace {

std::string toLowerCopy(const char* text) {
  if (text == nullptr) {
    return {};
  }
  std::string out(text);
  for (char& ch : out) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return out;
}

bool containsCaseInsensitive(const char* haystack, const eastl::string& needle) {
  if (haystack == nullptr || haystack[0] == '\0' || needle.empty()) {
    return false;
  }
  const std::string h = toLowerCopy(haystack);
  const std::string n = toLowerCopy(needle.c_str());
  return h.find(n) != std::string::npos;
}

bool readVec3Node(const YAML::Node& node, glm::vec3& out) {
  if (!node || !node.IsSequence() || node.size() < 3) {
    return false;
  }
  out.x = node[0].as<float>();
  out.y = node[1].as<float>();
  out.z = node[2].as<float>();
  return true;
}

bool parseAlphaModeString(const std::string& text, cgltf_alpha_mode& out) {
  const std::string lower = toLowerCopy(text.c_str());
  if (lower == "opaque") {
    out = cgltf_alpha_mode_opaque;
    return true;
  }
  if (lower == "mask") {
    out = cgltf_alpha_mode_mask;
    return true;
  }
  if (lower == "blend") {
    out = cgltf_alpha_mode_blend;
    return true;
  }
  return false;
}

bool ruleMatches(const MaterialImportRule& rule, const char* material_name,
                 const char* albedo_uri, const char* mr_uri) {
  const bool has_selector = !rule.match_material_exact.empty() ||
                            !rule.match_material_prefix.empty() ||
                            !rule.match_albedo_contains.empty() ||
                            !rule.match_mr_contains.empty();
  if (!has_selector) {
    return false;
  }
  if (!rule.match_material_exact.empty()) {
    if (material_name == nullptr ||
        std::strcmp(material_name, rule.match_material_exact.c_str()) != 0) {
      return false;
    }
  }
  if (!rule.match_material_prefix.empty()) {
    if (material_name == nullptr ||
        std::strncmp(material_name, rule.match_material_prefix.c_str(),
                     rule.match_material_prefix.size()) != 0) {
      return false;
    }
  }
  if (!rule.match_albedo_contains.empty()) {
    if (!containsCaseInsensitive(albedo_uri, rule.match_albedo_contains)) {
      return false;
    }
  }
  if (!rule.match_mr_contains.empty()) {
    if (!containsCaseInsensitive(mr_uri, rule.match_mr_contains)) {
      return false;
    }
  }
  return true;
}

}  // namespace

bool ProjectMaterialImportRules::loadFromFile(
    const std::filesystem::path& path) {
  std::ifstream stream(path, std::ios::binary);
  if (!stream) {
    return false;
  }
  std::ostringstream buffer;
  buffer << stream.rdbuf();
  const std::string text = buffer.str();
  return loadFromYamlText(
      eastl::string(text.c_str(), static_cast<eastl::string::size_type>(text.size())));
}

bool ProjectMaterialImportRules::loadFromYamlText(
    const eastl::string& yaml_text) {
  clear();
  if (yaml_text.empty()) {
    return true;
  }
  try {
    const YAML::Node root = YAML::Load(std::string(yaml_text.c_str(), yaml_text.size()));
    if (!root || !root.IsMap()) {
      return false;
    }
    if (const YAML::Node tokens = root["rehydrate_empty_albedo_mesh_tokens"];
        tokens && tokens.IsSequence()) {
      for (const YAML::Node& item : tokens) {
        if (item.IsScalar()) {
          rehydrate_empty_albedo_mesh_tokens.push_back(
              item.as<std::string>().c_str());
        }
      }
    }
    if (const YAML::Node rules = root["material_rules"];
        rules && rules.IsSequence()) {
      for (const YAML::Node& node : rules) {
        if (!node || !node.IsMap()) {
          continue;
        }
        MaterialImportRule rule{};
        if (const YAML::Node n = node["match_material_exact"]; n && n.IsScalar()) {
          rule.match_material_exact = n.as<std::string>().c_str();
        }
        if (const YAML::Node n = node["match_material_prefix"]; n && n.IsScalar()) {
          rule.match_material_prefix = n.as<std::string>().c_str();
        }
        if (const YAML::Node n = node["match_albedo_contains"]; n && n.IsScalar()) {
          rule.match_albedo_contains = n.as<std::string>().c_str();
        }
        if (const YAML::Node n = node["match_mr_contains"]; n && n.IsScalar()) {
          rule.match_mr_contains = n.as<std::string>().c_str();
        }
        if (const YAML::Node n = node["albedo_texture"]; n && n.IsScalar()) {
          rule.albedo_texture = n.as<std::string>().c_str();
        }
        rule.has_fallback_albedo_rgb =
            readVec3Node(node["fallback_albedo_rgb"], rule.fallback_albedo_rgb);
        rule.has_texture_albedo_rgb =
            readVec3Node(node["texture_albedo_rgb"], rule.texture_albedo_rgb);
        if (const YAML::Node n = node["double_sided"]; n && n.IsScalar()) {
          rule.has_double_sided = true;
          rule.double_sided = n.as<bool>();
        }
        if (const YAML::Node n = node["alpha_mode"]; n && n.IsScalar()) {
          rule.has_alpha_mode =
              parseAlphaModeString(n.as<std::string>(), rule.alpha_mode);
        }
        if (const YAML::Node n = node["alpha_cutoff"]; n && n.IsScalar()) {
          rule.has_alpha_cutoff = true;
          rule.alpha_cutoff = n.as<float>();
        }
        if (const YAML::Node n = node["paper_card"]; n && n.IsScalar()) {
          rule.paper_card = n.as<bool>();
        }
        if (const YAML::Node n = node["water_film"]; n && n.IsScalar()) {
          rule.water_film = n.as<bool>();
        }
        if (const YAML::Node n = node["promote_water_to_opaque"];
            n && n.IsScalar()) {
          rule.promote_water_to_opaque = n.as<bool>();
        }
        if (const YAML::Node n = node["roughness_only_exempt"];
            n && n.IsScalar()) {
          rule.roughness_only_exempt = n.as<bool>();
        }
        material_rules.push_back(eastl::move(rule));
      }
    }
    return true;
  } catch (const YAML::Exception& ex) {
    LOG_WARN("[MaterialImportRules] YAML parse failed: {}", ex.what());
    clear();
    return false;
  }
}

bool ProjectMaterialImportRules::shouldRehydrateEmptyAlbedo(
    const char* mesh_path) const {
  if (mesh_path == nullptr || mesh_path[0] == '\0') {
    return false;
  }
  for (const eastl::string& token : rehydrate_empty_albedo_mesh_tokens) {
    if (!token.empty() && std::strstr(mesh_path, token.c_str()) != nullptr) {
      return true;
    }
  }
  return false;
}

MaterialImportRuleEval ProjectMaterialImportRules::evaluate(
    const char* material_name, const char* albedo_uri,
    const char* mr_uri) const {
  MaterialImportRuleEval result{};
  for (const MaterialImportRule& rule : material_rules) {
    if (!ruleMatches(rule, material_name, albedo_uri, mr_uri)) {
      continue;
    }
    if (result.fallback_albedo_texture.empty() && !rule.albedo_texture.empty()) {
      result.fallback_albedo_texture = rule.albedo_texture;
    }
    if (!result.has_fallback_albedo_rgb && rule.has_fallback_albedo_rgb) {
      result.has_fallback_albedo_rgb = true;
      result.fallback_albedo_rgb = rule.fallback_albedo_rgb;
    }
    if (!result.has_texture_albedo_rgb && rule.has_texture_albedo_rgb) {
      result.has_texture_albedo_rgb = true;
      result.texture_albedo_rgb = rule.texture_albedo_rgb;
    }
    if (rule.has_double_sided) {
      result.has_double_sided = true;
      result.double_sided = result.double_sided || rule.double_sided;
    }
    if (!result.has_alpha_mode && rule.has_alpha_mode) {
      result.has_alpha_mode = true;
      result.alpha_mode = rule.alpha_mode;
    }
    if (!result.has_alpha_cutoff && rule.has_alpha_cutoff) {
      result.has_alpha_cutoff = true;
      result.alpha_cutoff = rule.alpha_cutoff;
    }
    result.paper_card = result.paper_card || rule.paper_card;
    result.water_film = result.water_film || rule.water_film;
    result.promote_water_to_opaque =
        result.promote_water_to_opaque || rule.promote_water_to_opaque;
    result.roughness_only_exempt =
        result.roughness_only_exempt || rule.roughness_only_exempt;
  }
  return result;
}

}  // namespace Blunder
