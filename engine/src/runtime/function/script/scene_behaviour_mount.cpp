#include "runtime/function/script/scene_behaviour_mount.h"

#include "runtime/core/base/macro.h"
#include "runtime/core/log/log_system.h"
#include "runtime/core/object/object_db.h"
#include "runtime/core/reflection/variant.h"
#include "runtime/function/scene/scene.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/script/dotnet_host.h"

#include <cstdio>

namespace Blunder {
namespace {

void appendJsonString(eastl::string& out, const eastl::string& value) {
  out.append("\"");
  for (size_t i = 0; i < value.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(value[i]);
    switch (c) {
      case '"':
        out.append("\\\"");
        break;
      case '\\':
        out.append("\\\\");
        break;
      case '\n':
        out.append("\\n");
        break;
      case '\r':
        out.append("\\r");
        break;
      case '\t':
        out.append("\\t");
        break;
      default:
        if (c < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof(buf), "\\u%04x", c);
          out.append(buf);
        } else {
          out.push_back(static_cast<char>(c));
        }
        break;
    }
  }
  out.append("\"");
}

void appendPropertyValue(eastl::string& out, const Variant& value) {
  char buffer[64];
  switch (value.getType()) {
    case VariantType::Bool:
      out.append(value.asBool() ? "true" : "false");
      break;
    case VariantType::Int:
      std::snprintf(buffer, sizeof(buffer), "%lld",
                    static_cast<long long>(value.asInt()));
      out.append(buffer);
      break;
    case VariantType::Float:
      std::snprintf(buffer, sizeof(buffer), "%.6g",
                    static_cast<double>(value.asFloat()));
      out.append(buffer);
      break;
    case VariantType::String:
      appendJsonString(out, value.asString());
      break;
    default:
      // Vec3/Quat/Nil not in MVP property bag — skip caller-side.
      out.append("null");
      break;
  }
}

eastl::string propertiesToJson(
    const eastl::vector<SceneBehaviourProperty>& properties) {
  eastl::string out = "{";
  bool first = true;
  for (const SceneBehaviourProperty& prop : properties) {
    if (prop.value.getType() != VariantType::Bool &&
        prop.value.getType() != VariantType::Int &&
        prop.value.getType() != VariantType::Float &&
        prop.value.getType() != VariantType::String) {
      continue;
    }
    if (!first) {
      out.append(",");
    }
    first = false;
    appendJsonString(out, prop.key);
    out.append(":");
    appendPropertyValue(out, prop.value);
  }
  out.append("}");
  return out;
}

const SceneBehaviourDeclaration* findDeclaration(
    const Scene& scene, const eastl::string& entity_name, BehaviourId id) {
  for (const SceneEntityDefinition& definition : scene.getEntities()) {
    if (definition.name != entity_name) {
      continue;
    }
    for (const SceneBehaviourDeclaration& decl : definition.behaviours) {
      if (decl.id == id) {
        return &decl;
      }
    }
  }
  return nullptr;
}

const eastl::vector<SceneBehaviourProperty>* resolveMountProperties(
    const Object& object, BehaviourId id, const Scene* scene,
    const eastl::string& entity_name) {
  if (const eastl::vector<SceneBehaviourProperty>* object_bag =
          object.getBehaviourProperties(id);
      object_bag != nullptr && !object_bag->empty()) {
    return object_bag;
  }
  if (scene == nullptr) {
    return nullptr;
  }
  const SceneBehaviourDeclaration* decl =
      findDeclaration(*scene, entity_name, id);
  if (decl == nullptr || decl->properties.empty()) {
    return nullptr;
  }
  return &decl->properties;
}

void mountObjectBehaviours(Object& object, DotNetHost& host,
                           const Scene* scene) {
  const eastl::string& entity_name = object.getName();
  for (size_t i = 0; i < object.getBehaviourCount(); ++i) {
    const BehaviourId id = object.getBehaviourIdAt(i);
    if (!isValidBehaviourId(id)) {
      continue;
    }
    if (object.getBehaviourScriptPeer(id) != nullptr) {
      continue;
    }
    const char* type_name = object.getBehaviourTypeName(id);
    if (type_name == nullptr || type_name[0] == '\0') {
      LOG_WARN("[SceneMount] skip Behaviour id={} with empty type on '{}'",
               static_cast<unsigned long long>(id), entity_name.c_str());
      continue;
    }

    BehaviourId mount_id = id;
    eastl::string err;
    if (!host.attachBehaviour(object.getId(), type_name, &mount_id, err)) {
      LOG_WARN("[SceneMount] AttachBehaviour failed type='{}' id={} on '{}': {}",
               type_name, static_cast<unsigned long long>(id),
               entity_name.c_str(), err.c_str());
      continue;
    }

    const eastl::vector<SceneBehaviourProperty>* properties =
        resolveMountProperties(object, id, scene, entity_name);
    if (properties == nullptr) {
      continue;
    }
    const eastl::string json = propertiesToJson(*properties);
    if (json == "{}") {
      continue;
    }
    if (!host.applyBehaviourProperties(object.getId(), mount_id, json.c_str(),
                                       err)) {
      LOG_WARN(
          "[SceneMount] ApplyBehaviourProperties failed type='{}' id={} on "
          "'{}': {}",
          type_name, static_cast<unsigned long long>(id), entity_name.c_str(),
          err.c_str());
    }
  }
}

}  // namespace

void mountSceneBehaviours(SceneInstance& instance, DotNetHost& host,
                          const Scene* scene) {
  if (!host.isRunning() || !host.hasGameAssembly()) {
    return;
  }

  instance.forEachEntity([&](EntityId entity_id, const Entity&) {
    Object* object = ObjectDB::findByEntityId(entity_id);
    if (object == nullptr || object->getBehaviourCount() == 0) {
      return;
    }
    mountObjectBehaviours(*object, host, scene);
  });
}

eastl::vector<SceneBehaviourPropertySnapshot> captureSceneBehaviourSnapshots(
    SceneInstance& instance, DotNetHost& host) {
  eastl::vector<SceneBehaviourPropertySnapshot> snapshots;
  if (!host.isRunning() || !host.hasGameAssembly()) {
    return snapshots;
  }

  instance.forEachEntity([&](EntityId entity_id, const Entity&) {
    Object* object = ObjectDB::findByEntityId(entity_id);
    if (object == nullptr || object->getBehaviourCount() == 0) {
      return;
    }
    const eastl::string& entity_name = object->getName();
    for (size_t i = 0; i < object->getBehaviourCount(); ++i) {
      const BehaviourId id = object->getBehaviourIdAt(i);
      if (!isValidBehaviourId(id)) {
        continue;
      }
      if (object->getBehaviourScriptPeer(id) == nullptr) {
        continue;
      }
      const char* type_name = object->getBehaviourTypeName(id);
      SceneBehaviourPropertySnapshot snap;
      snap.object_id = object->getId();
      snap.behaviour_id = id;
      snap.entity_name = entity_name;
      snap.type_name = type_name != nullptr ? type_name : "";
      eastl::string err;
      if (!host.captureBehaviourProperties(object->getId(), id,
                                           snap.captured_json, err)) {
        LOG_WARN(
            "[SceneMount] CaptureBehaviourProperties failed type='{}' id={} "
            "on '{}': {}",
            snap.type_name.c_str(), static_cast<unsigned long long>(id),
            entity_name.c_str(), err.c_str());
        snap.captured_json.clear();
      }
      snapshots.push_back(eastl::move(snap));
    }
  });

  return snapshots;
}

SceneBehaviourRemountReport remountSceneBehaviours(
    SceneInstance& instance, DotNetHost& host, const Scene* scene,
    const eastl::vector<SceneBehaviourPropertySnapshot>& snapshots) {
  SceneBehaviourRemountReport report;
  if (!host.isRunning() || !host.hasGameAssembly()) {
    return report;
  }

  auto findSnapshot = [&](ObjectId obj_id, BehaviourId bhv_id)
      -> const SceneBehaviourPropertySnapshot* {
    for (const SceneBehaviourPropertySnapshot& snap : snapshots) {
      if (snap.object_id == obj_id && snap.behaviour_id == bhv_id) {
        return &snap;
      }
    }
    return nullptr;
  };

  instance.forEachEntity([&](EntityId entity_id, const Entity&) {
    Object* object = ObjectDB::findByEntityId(entity_id);
    if (object == nullptr || object->getBehaviourCount() == 0) {
      return;
    }
    const eastl::string& entity_name = object->getName();
    for (size_t i = 0; i < object->getBehaviourCount(); ++i) {
      const BehaviourId id = object->getBehaviourIdAt(i);
      if (!isValidBehaviourId(id)) {
        continue;
      }
      const char* type_name = object->getBehaviourTypeName(id);
      if (type_name == nullptr || type_name[0] == '\0') {
        LOG_WARN("[SceneMount] reload skip Behaviour id={} with empty type on '{}'",
                 static_cast<unsigned long long>(id), entity_name.c_str());
        ++report.skipped_count;
        continue;
      }

      BehaviourId mount_id = id;
      eastl::string err;
      if (!host.attachBehaviour(object->getId(), type_name, &mount_id, err)) {
        LOG_WARN(
            "[SceneMount] reload skipped missing/unmountable type='{}' id={} "
            "on '{}': {}",
            type_name, static_cast<unsigned long long>(id), entity_name.c_str(),
            err.c_str());
        ++report.skipped_count;
        report.skipped_types.push_back(eastl::string(type_name));
        continue;
      }
      ++report.remounted_count;

      // Apply fallback inspector/object bag first, then overlay live snapshot.
      const eastl::vector<SceneBehaviourProperty>* properties =
          resolveMountProperties(*object, id, scene, entity_name);
      if (properties != nullptr) {
        const eastl::string bag_json = propertiesToJson(*properties);
        if (bag_json != "{}") {
          if (!host.applyBehaviourProperties(object->getId(), mount_id,
                                             bag_json.c_str(), err)) {
            LOG_WARN(
                "[SceneMount] reload apply bag failed type='{}' id={} on '{}': "
                "{}",
                type_name, static_cast<unsigned long long>(id),
                entity_name.c_str(), err.c_str());
          }
        }
      }

      if (const SceneBehaviourPropertySnapshot* snap =
              findSnapshot(object->getId(), id);
          snap != nullptr && !snap->captured_json.empty() &&
          snap->captured_json != "{}") {
        if (!host.applyBehaviourProperties(object->getId(), mount_id,
                                           snap->captured_json.c_str(), err)) {
          LOG_WARN(
              "[SceneMount] reload apply snapshot failed type='{}' id={} on "
              "'{}': {}",
              type_name, static_cast<unsigned long long>(id),
              entity_name.c_str(), err.c_str());
        }
      }
    }
  });

  return report;
}

SceneScriptsReloadReport reloadRuntimeScriptsInProcess(
    DotNetHost& host, SceneInstance* instance, const Scene* scene,
    const std::filesystem::path& game_dll) {
  SceneScriptsReloadReport report;
  if (!host.isRunning()) {
    report.old_alc_unloaded = false;
    report.error = "DotNetHost is not running";
    return report;
  }

  std::error_code ec;
  if (!std::filesystem::is_regular_file(game_dll, ec) || ec) {
    report.old_alc_unloaded = false;
    report.error = "Game assembly not found";
    return report;
  }
  const auto size = std::filesystem::file_size(game_dll, ec);
  if (ec || size == 0) {
    report.old_alc_unloaded = false;
    report.error = "Game assembly is empty or unreadable";
    return report;
  }

  eastl::vector<SceneBehaviourPropertySnapshot> snapshots;
  if (instance != nullptr && host.hasGameAssembly()) {
    snapshots = captureSceneBehaviourSnapshots(*instance, host);
  }

  const ScriptReloadResult reload = host.reloadGameAssembly(game_dll);
  report.old_alc_unloaded = reload.old_alc_unloaded;
  if (!reload.ok) {
    report.error = reload.error;
    return report;
  }

  if (instance != nullptr) {
    SceneBehaviourRemountReport remount =
        remountSceneBehaviours(*instance, host, scene, snapshots);
    report.remounted_count = remount.remounted_count;
    report.skipped_count = remount.skipped_count;
    report.skipped_types = eastl::move(remount.skipped_types);
  }

  report.ok = true;
  return report;
}

}  // namespace Blunder
