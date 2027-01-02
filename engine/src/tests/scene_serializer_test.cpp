#include "runtime/core/log/log_system.h"
#include "runtime/core/object/behaviour_id.h"
#include "runtime/core/reflection/variant.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/scene.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_serializer.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/resource/asset/guid.h"
#include "runtime/resource/asset_registry/asset_registry.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

bool float_near(float a, float b, float epsilon = 1e-5f) {
  return std::fabs(a - b) <= epsilon;
}

void ensureLogger() {
  using namespace Blunder;
  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }
}

fs::path makeTempProject() {
  const fs::path root =
      fs::temp_directory_path() /
      ("blunder_scene_serializer_test_" +
       std::to_string(
           static_cast<unsigned long long>(
               std::chrono::steady_clock::now().time_since_epoch().count())));
  fs::create_directories(root / "Assets" / "Meshes");
  fs::create_directories(root / "Assets" / "Scenes");
  return root;
}

void writeTextFile(const fs::path& path, const std::string& text) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out << text;
}

/// Round-trip scene top-level guid through SceneSerializer.
void serializeAndParseSceneGuid() {
  using namespace Blunder;
  ensureLogger();

  const char* kGuid = "aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee";

  Scene scene;
  scene.setGuid(eastl::string(kGuid));

  eastl::string json;
  expect_true("serialize scene with guid",
              SceneSerializer::serialize(scene, json));
  expect_true("serialized json contains guid key",
              json.find("\"guid\"") != eastl::string::npos);
  expect_true("serialized json contains guid value",
              json.find(kGuid) != eastl::string::npos);

  Scene loaded;
  expect_true("deserialize scene with guid",
              SceneSerializer::deserialize(json, loaded));
  expect_true("parsed guid matches", loaded.getGuid() == kGuid);
}

/// Entity mesh that is already a GUID is persisted as that GUID.
void serializeMeshAsGuid() {
  using namespace Blunder;
  ensureLogger();

  const char* kMeshGuid = "11111111-2222-4333-8444-555555555555";

  Scene scene;
  scene.setGuid("aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee");
  SceneEntityDefinition entity;
  entity.name = "Cube";
  entity.mesh_virtual_path = kMeshGuid;
  scene.getEntities().push_back(eastl::move(entity));

  eastl::string json;
  expect_true("serialize entity mesh guid",
              SceneSerializer::serialize(scene, json));
  const eastl::string mesh_field =
      eastl::string("\"mesh\": \"") + kMeshGuid + "\"";
  expect_true("json mesh field is guid",
              json.find(mesh_field) != eastl::string::npos);
  expect_true("json mesh field is not a path",
              json.find("assets/") == eastl::string::npos);

  Scene loaded;
  expect_true("deserialize mesh guid",
              SceneSerializer::deserialize(json, loaded));
  expect_true("one entity after deserialize",
              loaded.getEntities().size() == 1);
  expect_true("mesh field remains guid",
              loaded.getEntities()[0].mesh_virtual_path == kMeshGuid);
}

/// Legacy path mesh resolves via registry on load; save rewrites as GUID.
void loadLegacyPathMeshMigratesToGuidOnSave() {
  using namespace Blunder;
  ensureLogger();

  const fs::path project = makeTempProject();
  const char* kMeshGuid = "abcdef01-2345-4789-8abc-def012345678";
  const char* kMeshPath = "assets/Meshes/Cube.mesh.yaml";

  writeTextFile(project / "Assets" / "Meshes" / "Cube.mesh.yaml",
                std::string("type: Mesh\n") + "guid: " + kMeshGuid + "\n" +
                    "source: Resources/Models/Cube.gltf\n" +
                    "import:\n"
                    "  materials: true\n"
                    "  animations: false\n"
                    "  scale: 1.0\n");

  FileSystem file_system;
  FileSystemInitInfo init;
  init.project_root = project;
  file_system.initialize(init);

  AssetRegistry registry;
  registry.initialize(&file_system);
  registry.rebuildFromScan();
  expect_true("mesh registered for path",
              registry.findGuidForPath(kMeshPath) == kMeshGuid);

  const std::string legacy_json =
      std::string("{\n") + "  \"type\": \"Scene\",\n" +
      "  \"guid\": \"aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee\",\n" +
      "  \"entities\": [\n" + "    {\n" + "      \"name\": \"Cube\",\n" +
      "      \"position\": [0, 0, 0],\n" + "      \"rotation\": [0, 0, 0],\n" +
      "      \"rotationMode\": \"euler_degrees\",\n" + "      \"mesh\": \"" +
      kMeshPath + "\"\n" + "    }\n" + "  ]\n" + "}\n";

  Scene loaded;
  expect_true("deserialize legacy path mesh with registry",
              SceneSerializer::deserialize(eastl::string(legacy_json.c_str()),
                                           loaded, &registry));
  expect_true("legacy mesh migrated to guid in memory",
              loaded.getEntities().size() == 1 &&
                  loaded.getEntities()[0].mesh_virtual_path == kMeshGuid);

  eastl::string saved;
  expect_true("serialize migrated scene with registry",
              SceneSerializer::serialize(loaded, saved, &registry));
  expect_true("saved mesh is guid not path",
              saved.find(kMeshGuid) != eastl::string::npos &&
                  saved.find(kMeshPath) == eastl::string::npos);

  registry.shutdown();
  file_system.shutdown();
  fs::remove_all(project);
}

/// Round-trip ordered Behaviour declarations (type, id, property bag).
void serializeAndParseBehaviours() {
  using namespace Blunder;
  ensureLogger();

  Scene scene;
  scene.setGuid("aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee");

  SceneEntityDefinition entity;
  entity.name = "Actor";

  SceneBehaviourDeclaration motor;
  motor.type = "Game.Motor";
  motor.id = static_cast<BehaviourId>(1);
  motor.properties.push_back({"speed", Variant(1.5f)});
  motor.properties.push_back({"enabled", Variant(true)});
  motor.properties.push_back({"tag", Variant(eastl::string("a"))});

  SceneBehaviourDeclaration bark;
  bark.type = "Game.Bark";
  bark.id = static_cast<BehaviourId>(2);

  entity.behaviours.push_back(eastl::move(motor));
  entity.behaviours.push_back(eastl::move(bark));
  scene.getEntities().push_back(eastl::move(entity));

  eastl::string json;
  expect_true("serialize scene with behaviours",
              SceneSerializer::serialize(scene, json));
  expect_true("json contains behaviours key",
              json.find("\"behaviours\"") != eastl::string::npos);
  expect_true("json contains Motor type",
              json.find("Game.Motor") != eastl::string::npos);
  expect_true("json contains Bark type",
              json.find("Game.Bark") != eastl::string::npos);
  expect_true("json contains property speed",
              json.find("\"speed\"") != eastl::string::npos);

  Scene loaded;
  expect_true("deserialize scene with behaviours",
              SceneSerializer::deserialize(json, loaded));
  expect_true("one entity after behaviour deserialize",
              loaded.getEntities().size() == 1);

  const SceneEntityDefinition& out = loaded.getEntities()[0];
  expect_true("two behaviours restored", out.behaviours.size() == 2);
  expect_true("behaviour 0 type", out.behaviours[0].type == "Game.Motor");
  expect_true("behaviour 0 id", out.behaviours[0].id == static_cast<BehaviourId>(1));
  expect_true("behaviour 0 property count",
              out.behaviours[0].properties.size() == 3);
  expect_true("behaviour 0 speed key",
              out.behaviours[0].properties[0].key == "speed");
  expect_true("behaviour 0 speed value",
              out.behaviours[0].properties[0].value == Variant(1.5f));
  expect_true("behaviour 0 enabled",
              out.behaviours[0].properties[1].value == Variant(true));
  expect_true("behaviour 0 tag",
              out.behaviours[0].properties[2].value ==
                  Variant(eastl::string("a")));
  expect_true("behaviour 1 type", out.behaviours[1].type == "Game.Bark");
  expect_true("behaviour 1 id", out.behaviours[1].id == static_cast<BehaviourId>(2));
  expect_true("behaviour 1 empty properties",
              out.behaviours[1].properties.empty());
}

/// Legacy entities without a behaviours key deserialize to an empty list.
void deserializeLegacyEntityWithoutBehaviours() {
  using namespace Blunder;
  ensureLogger();

  const char* kLegacy = R"({
  "type": "Scene",
  "guid": "aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee",
  "entities": [
    {
      "name": "Cube",
      "position": [0, 0, 0],
      "rotation": [0, 0, 0],
      "rotationMode": "euler_degrees"
    }
  ]
}
)";

  Scene loaded;
  expect_true("deserialize legacy entity without behaviours",
              SceneSerializer::deserialize(eastl::string(kLegacy), loaded));
  expect_true("legacy entity present", loaded.getEntities().size() == 1);
  expect_true("legacy behaviours empty",
              loaded.getEntities()[0].behaviours.empty());
}

/// Hand-authored JSON: properties."id" before behaviour "id", and entity name
/// equal to "behaviours", must not steal first-match findKey hits.
void deserializeBehavioursScopedKeyLookup() {
  using namespace Blunder;
  ensureLogger();

  const char* kJson = R"({
  "type": "Scene",
  "guid": "aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee",
  "entities": [
    {
      "name": "behaviours",
      "position": [0, 0, 0],
      "rotation": [0, 0, 0],
      "rotationMode": "euler_degrees",
      "behaviours": [
        {
          "type": "Game.Motor",
          "properties": { "id": 999, "tag": "nested" },
          "id": 42
        }
      ]
    }
  ]
}
)";

  Scene loaded;
  expect_true("deserialize scoped key lookup json",
              SceneSerializer::deserialize(eastl::string(kJson), loaded));
  expect_true("scoped: one entity", loaded.getEntities().size() == 1);
  expect_true("scoped: entity name is behaviours",
              loaded.getEntities()[0].name == "behaviours");
  expect_true("scoped: one behaviour",
              loaded.getEntities()[0].behaviours.size() == 1);
  if (!loaded.getEntities().empty() &&
      loaded.getEntities()[0].behaviours.size() == 1) {
    const SceneBehaviourDeclaration& b = loaded.getEntities()[0].behaviours[0];
    expect_true("scoped: behaviour id is 42 not nested 999",
                b.id == static_cast<BehaviourId>(42));
    expect_true("scoped: type preserved", b.type == "Game.Motor");
    expect_true("scoped: nested property id kept as property",
                b.properties.size() == 2 && b.properties[0].key == "id" &&
                    b.properties[0].value ==
                        Variant(static_cast<int64_t>(999)));
  }
}

/// Entity with camera round-trips verticalFovDegrees/nearClip/farClip/isMain.
void serializeAndParseCamera() {
  using namespace Blunder;
  ensureLogger();

  Scene scene;
  scene.setGuid("aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee");

  SceneEntityDefinition entity;
  entity.name = "MainCamera";
  entity.has_camera = true;
  entity.camera.vertical_fov_degrees = 60.0f;
  entity.camera.near_clip = 0.25f;
  entity.camera.far_clip = 500.0f;
  entity.camera.is_main = true;
  entity.camera.dof_enabled = true;
  entity.camera.dof_near_distance = 6.5f;
  entity.camera.dof_transition = 2.5f;
  entity.camera.dof_amount = 0.4f;
  entity.camera.dof_far_enabled = true;
  entity.camera.dof_far_distance = 18.0f;
  entity.camera.dof_far_transition = 4.0f;
  scene.getEntities().push_back(eastl::move(entity));

  eastl::string json;
  expect_true("serialize scene with camera",
              SceneSerializer::serialize(scene, json));
  expect_true("json contains camera key",
              json.find("\"camera\"") != eastl::string::npos);
  expect_true("json contains verticalFovDegrees",
              json.find("\"verticalFovDegrees\"") != eastl::string::npos);
  expect_true("json contains nearClip",
              json.find("\"nearClip\"") != eastl::string::npos);
  expect_true("json contains farClip",
              json.find("\"farClip\"") != eastl::string::npos);
  expect_true("json contains isMain",
              json.find("\"isMain\"") != eastl::string::npos);
  expect_true("json contains dofEnabled",
              json.find("\"dofEnabled\"") != eastl::string::npos);

  Scene loaded;
  expect_true("deserialize scene with camera",
              SceneSerializer::deserialize(json, loaded));
  expect_true("one entity after camera deserialize",
              loaded.getEntities().size() == 1);

  const SceneEntityDefinition& out = loaded.getEntities()[0];
  expect_true("has_camera restored", out.has_camera);
  expect_true("verticalFovDegrees restored",
              out.camera.vertical_fov_degrees == 60.0f);
  expect_true("nearClip restored", out.camera.near_clip == 0.25f);
  expect_true("farClip restored", out.camera.far_clip == 500.0f);
  expect_true("isMain restored", out.camera.is_main);
  expect_true("dof enabled restored", out.camera.dof_enabled);
  expect_true("dof near restored", out.camera.dof_near_distance == 6.5f);
  expect_true("dof far enabled restored", out.camera.dof_far_enabled);
  expect_true("dof far distance restored", out.camera.dof_far_distance == 18.0f);
  expect_true("dof far transition restored", out.camera.dof_far_transition == 4.0f);
}

void fillLightForType(Blunder::SceneEntityDefinition& entity,
                      Blunder::LightType type) {
  entity.has_light = true;
  entity.light.type = type;
  entity.light.color = Blunder::Vec3(0.2f, 0.4f, 0.6f);
  entity.light.intensity = 2.5f;
  entity.light.enabled = true;
  entity.light.contribution = Blunder::LightContribution::illuminateOnly;
  entity.light.range = 12.0f;
  entity.light.inner_cone_degrees = 10.0f;
  entity.light.outer_cone_degrees = 35.0f;
  entity.light.width = 2.0f;
  entity.light.height = 1.5f;
  entity.light.shadow_blur = 3.25f;
  entity.light.angular_distance = 0.75f;
}

/// Light Component round-trips type/color/intensity/enabled/contribution and
/// type-specific fields; linking persists as entity names.
void serializeAndParseLightAllTypes() {
  using namespace Blunder;
  ensureLogger();

  const LightType types[] = {LightType::directional, LightType::point,
                             LightType::spot, LightType::area};
  const char* type_keys[] = {"directional", "point", "spot", "area"};
  for (int i = 0; i < 4; ++i) {
    Scene scene;
    scene.setGuid("bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbbbb");
    SceneEntityDefinition entity;
    entity.name = "Lamp";
    fillLightForType(entity, types[i]);
    entity.light_linking_names.push_back("Cube");
    scene.getEntities().push_back(eastl::move(entity));

    eastl::string json;
    expect_true("serialize light", SceneSerializer::serialize(scene, json));
    expect_true("json contains light key",
                json.find("\"light\"") != eastl::string::npos);
    expect_true("json contains type",
                json.find(type_keys[i]) != eastl::string::npos);
    expect_true("json contains linking name",
                json.find("\"Cube\"") != eastl::string::npos);

    Scene loaded;
    expect_true("deserialize light", SceneSerializer::deserialize(json, loaded));
    expect_true("one entity after light deserialize",
                loaded.getEntities().size() == 1);
    const SceneEntityDefinition& out = loaded.getEntities()[0];
    expect_true("has_light restored", out.has_light);
    expect_true("type restored", out.light.type == types[i]);
    expect_true("color restored", float_near(out.light.color.x, 0.2f) &&
                                      float_near(out.light.color.y, 0.4f) &&
                                      float_near(out.light.color.z, 0.6f));
    expect_true("intensity restored", float_near(out.light.intensity, 2.5f));
    expect_true("enabled restored", out.light.enabled);
    expect_true("contribution restored",
                out.light.contribution == LightContribution::illuminateOnly);
    expect_true("range restored", float_near(out.light.range, 12.0f));
    expect_true("inner cone restored",
                float_near(out.light.inner_cone_degrees, 10.0f));
    expect_true("outer cone restored",
                float_near(out.light.outer_cone_degrees, 35.0f));
    expect_true("width restored", float_near(out.light.width, 2.0f));
    expect_true("height restored", float_near(out.light.height, 1.5f));
    expect_true("shadowBlur restored", float_near(out.light.shadow_blur, 3.25f));
    expect_true("angularDistance restored",
                float_near(out.light.angular_distance, 0.75f));
    expect_true("linking name restored",
                out.light_linking_names.size() == 1 &&
                    out.light_linking_names[0] == "Cube");
  }
}

/// Fog Component round-trips present `"fog"`; defaults and custom fields survive.
void serializeAndParseFog() {
  using namespace Blunder;
  ensureLogger();

  Scene scene;
  scene.setGuid("cccccccc-cccc-4ccc-8ccc-cccccccccccc");
  SceneEntityDefinition entity;
  entity.name = "Volume";
  entity.has_fog = true;
  entity.fog.enabled = true;
  entity.fog.volumetric_enabled = true;
  entity.fog.density = 0.04f;
  entity.fog.height_falloff = 0.3f;
  entity.fog.view_distance = 80.0f;
  entity.fog.albedo = Vec3(0.8f, 0.9f, 1.0f);
  entity.fog.scattering_g = 0.4f;
  scene.getEntities().push_back(eastl::move(entity));

  eastl::string json;
  expect_true("serialize fog", SceneSerializer::serialize(scene, json));
  expect_true("json contains fog key", json.find("\"fog\"") != eastl::string::npos);
  expect_true("json contains volumetricEnabled",
              json.find("\"volumetricEnabled\"") != eastl::string::npos);

  Scene loaded;
  expect_true("deserialize fog", SceneSerializer::deserialize(json, loaded));
  expect_true("one entity after fog deserialize", loaded.getEntities().size() == 1);
  const SceneEntityDefinition& out = loaded.getEntities()[0];
  expect_true("has_fog restored", out.has_fog);
  expect_true("fog enabled restored", out.fog.enabled);
  expect_true("fog volumetric restored", out.fog.volumetric_enabled);
  expect_true("density restored", float_near(out.fog.density, 0.04f));
  expect_true("falloff restored", float_near(out.fog.height_falloff, 0.3f));
  expect_true("view distance restored", float_near(out.fog.view_distance, 80.0f));
  expect_true("albedo restored", float_near(out.fog.albedo.x, 0.8f) &&
                                     float_near(out.fog.albedo.y, 0.9f) &&
                                     float_near(out.fog.albedo.z, 1.0f));
  expect_true("g restored", float_near(out.fog.scattering_g, 0.4f));
}

/// Collider Unique, CCT Unique, and entity groups round-trip.
void serializeAndParseColliderCctAndGroups() {
  using namespace Blunder;
  ensureLogger();

  Scene scene;
  scene.setGuid("dddddddd-dddd-4ddd-8ddd-dddddddddddd");

  SceneEntityDefinition floor;
  floor.name = "Floor";
  floor.has_collider = true;
  floor.collider.shape = ColliderShapeKind::TriangleMesh;
  floor.collider.body_kind = ColliderBodyKind::Static;
  floor.collider.layer = 1u;
  floor.collider.mask = 0xFFFFFFFFu;
  ColliderTriangle tri{};
  tri.v0 = Vec3(-10, -10, 0);
  tri.v1 = Vec3(10, -10, 0);
  tri.v2 = Vec3(0, 10, 0);
  floor.collider.triangles.push_back(tri);

  SceneEntityDefinition ice;
  ice.name = "IceArea";
  ice.groups.push_back("TerrainIce");
  ice.has_collider = true;
  ice.collider.shape = ColliderShapeKind::Box;
  ice.collider.body_kind = ColliderBodyKind::Area;
  ice.collider.box_half_extents = Vec3(2.0f, 2.0f, 0.5f);

  SceneEntityDefinition walker;
  walker.name = "Walker";
  walker.has_character_controller = true;
  walker.character_controller.radius = 0.4f;
  walker.character_controller.height = 1.8f;
  walker.character_controller.slope_limit_degrees = 45.0f;
  walker.character_controller.step_height = 0.3f;
  walker.character_controller.snap_length = 0.2f;
  walker.character_controller.skin = 0.04f;
  walker.behaviours.push_back({"Tests.WalkProbe", static_cast<BehaviourId>(1), {}});

  scene.getEntities().push_back(eastl::move(floor));
  scene.getEntities().push_back(eastl::move(ice));
  scene.getEntities().push_back(eastl::move(walker));

  eastl::string json;
  expect_true("serialize collider/cct/groups", SceneSerializer::serialize(scene, json));
  expect_true("json contains collider", json.find("\"collider\"") != eastl::string::npos);
  expect_true("json contains triangleMesh",
              json.find("\"triangleMesh\"") != eastl::string::npos);
  expect_true("json contains characterController",
              json.find("\"characterController\"") != eastl::string::npos);
  expect_true("json contains groups", json.find("\"groups\"") != eastl::string::npos);
  expect_true("json contains TerrainIce",
              json.find("TerrainIce") != eastl::string::npos);
  expect_true("json contains WalkProbe",
              json.find("Tests.WalkProbe") != eastl::string::npos);

  Scene loaded;
  expect_true("deserialize collider/cct/groups",
              SceneSerializer::deserialize(json, loaded));
  expect_true("three entities", loaded.getEntities().size() == 3);
  const SceneEntityDefinition& out_floor = loaded.getEntities()[0];
  expect_true("floor collider", out_floor.has_collider &&
                                    out_floor.collider.shape ==
                                        ColliderShapeKind::TriangleMesh &&
                                    out_floor.collider.triangles.size() == 1);
  const SceneEntityDefinition& out_ice = loaded.getEntities()[1];
  expect_true("ice area", out_ice.has_collider &&
                              out_ice.collider.body_kind == ColliderBodyKind::Area);
  expect_true("ice group",
              out_ice.groups.size() == 1 && out_ice.groups[0] == "TerrainIce");
  const SceneEntityDefinition& out_walker = loaded.getEntities()[2];
  expect_true("walker cct",
              out_walker.has_character_controller &&
                  float_near(out_walker.character_controller.radius, 0.4f) &&
                  float_near(out_walker.character_controller.height, 1.8f));
  expect_true("walker behaviour",
              out_walker.behaviours.size() == 1 &&
                  out_walker.behaviours[0].type == "Tests.WalkProbe");
}

void instantiateColliderAndGroups() {
  using namespace Blunder;
  ensureLogger();

  Scene scene;
  SceneEntityDefinition ice;
  ice.name = "IceArea";
  ice.groups.push_back("TerrainIce");
  ice.has_collider = true;
  ice.collider.body_kind = ColliderBodyKind::Area;
  ice.collider.box_half_extents = Vec3(2.0f, 2.0f, 0.5f);
  scene.getEntities().push_back(eastl::move(ice));

  SceneEntityDefinition walker;
  walker.name = "Walker";
  walker.has_character_controller = true;
  scene.getEntities().push_back(eastl::move(walker));

  SceneInstance instance;
  instance.instantiate(scene);
  const EntityId ice_id = instance.findEntityByName("IceArea");
  const EntityId walker_id = instance.findEntityByName("Walker");
  expect_true("ice and walker spawned", isValid(ice_id) && isValid(walker_id));
  expect_true("ice collider attached", instance.getCollider(ice_id) != nullptr);
  expect_true("ice group attached", instance.isInGroup(ice_id, "TerrainIce"));
  expect_true("cct attached", instance.getCharacterController(walker_id) != nullptr);
}

/// instantiate() resolves linking names to EntityIds and drops stale names.
void instantiateLightLinkingResolvesNames() {
  using namespace Blunder;
  ensureLogger();

  Scene scene;
  SceneEntityDefinition cube;
  cube.name = "Cube";
  scene.getEntities().push_back(eastl::move(cube));

  SceneEntityDefinition lamp;
  lamp.name = "Lamp";
  lamp.has_light = true;
  lamp.light_linking_names.push_back("Cube");
  lamp.light_linking_names.push_back("Missing");
  scene.getEntities().push_back(eastl::move(lamp));

  SceneInstance instance;
  instance.instantiate(scene);
  const EntityId cube_id = instance.findEntityByName("Cube");
  const EntityId lamp_id = instance.findEntityByName("Lamp");
  expect_true("cube and lamp spawned", isValid(cube_id) && isValid(lamp_id));
  const LightComponent* light = instance.getLight(lamp_id);
  expect_true("light attached", light != nullptr);
  expect_true("stale name ignored",
              light != nullptr && light->linking.size() == 1 &&
                  light->linking[0] == cube_id);
}

/// AnimationPlayer clip map + Skeleton presence round-trip; clip GUID list stays
/// consistent with the map for dependency-graph edges.
void serializeAndParseAnimationPlayerAndSkeleton() {
  using namespace Blunder;
  ensureLogger();

  const char* kIdleGuid = "aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee";
  const char* kWalkGuid = "11111111-2222-4333-8444-555555555555";

  Scene scene;
  scene.setGuid("cccccccc-cccc-4ccc-8ccc-cccccccccccc");

  SceneEntityDefinition entity;
  entity.name = "Dog";
  entity.has_skeleton = true;
  entity.animation_player_clips.push_back({"idle", eastl::string(kIdleGuid)});
  entity.animation_player_clips.push_back({"walk", eastl::string(kWalkGuid)});
  scene.getEntities().push_back(eastl::move(entity));

  eastl::string json;
  expect_true("serialize animation player + skeleton",
              SceneSerializer::serialize(scene, json));
  expect_true("json contains hasSkeleton",
              json.find("\"hasSkeleton\"") != eastl::string::npos);
  expect_true("json contains animationPlayer",
              json.find("\"animationPlayer\"") != eastl::string::npos);
  expect_true("json contains clips map idle",
              json.find("\"idle\"") != eastl::string::npos);
  expect_true("json contains animation_clip_guids",
              json.find("\"animation_clip_guids\"") != eastl::string::npos);
  expect_true("json clip guids include idle",
              json.find(kIdleGuid) != eastl::string::npos);
  expect_true("json clip guids include walk",
              json.find(kWalkGuid) != eastl::string::npos);

  Scene loaded;
  expect_true("deserialize animation player + skeleton",
              SceneSerializer::deserialize(json, loaded));
  expect_true("one entity after animation deserialize",
              loaded.getEntities().size() == 1);

  const SceneEntityDefinition& out = loaded.getEntities()[0];
  expect_true("has_skeleton restored", out.has_skeleton);
  expect_true("two clip bindings restored",
              out.animation_player_clips.size() == 2);
  if (out.animation_player_clips.size() == 2) {
    expect_true("idle binding name", out.animation_player_clips[0].name == "idle");
    expect_true("idle binding guid",
                out.animation_player_clips[0].guid == kIdleGuid);
    expect_true("walk binding name", out.animation_player_clips[1].name == "walk");
    expect_true("walk binding guid",
                out.animation_player_clips[1].guid == kWalkGuid);
  }
  expect_true("animation_clip_guids size matches map",
              out.animation_clip_guids.size() == 2);
  expect_true("animation_clip_guids include idle",
              out.animation_clip_guids.size() >= 1 &&
                  (out.animation_clip_guids[0] == kIdleGuid ||
                   out.animation_clip_guids[1] == kIdleGuid));
  expect_true("animation_clip_guids include walk",
              out.animation_clip_guids.size() >= 2 &&
                  (out.animation_clip_guids[0] == kWalkGuid ||
                   out.animation_clip_guids[1] == kWalkGuid));
}

/// Phase 2 defaults (TimeScale, slot0/slot1, blendWeight) round-trip with clips map.
void serializeAndParseAnimationPlayerPhase2Defaults() {
  using namespace Blunder;
  ensureLogger();

  const char* kIdleGuid = "aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee";
  const char* kWalkGuid = "11111111-2222-4333-8444-555555555555";

  Scene scene;
  scene.setGuid("cccccccc-cccc-4ccc-8ccc-cccccccccccc");

  SceneEntityDefinition entity;
  entity.name = "Dog";
  entity.has_skeleton = true;
  entity.animation_player_clips.push_back({"idle", eastl::string(kIdleGuid)});
  entity.animation_player_clips.push_back({"walk", eastl::string(kWalkGuid)});
  entity.animation_player_time_scale = 0.5f;
  entity.animation_player_slot0 = "idle";
  entity.animation_player_slot1 = "walk";
  entity.animation_player_blend_weight = 0.35f;
  scene.getEntities().push_back(eastl::move(entity));

  eastl::string json;
  expect_true("serialize animation player phase 2 defaults",
              SceneSerializer::serialize(scene, json));
  expect_true("json contains timeScale",
              json.find("\"timeScale\"") != eastl::string::npos);
  expect_true("json contains slot0",
              json.find("\"slot0\"") != eastl::string::npos);
  expect_true("json contains slot1",
              json.find("\"slot1\"") != eastl::string::npos);
  expect_true("json contains blendWeight",
              json.find("\"blendWeight\"") != eastl::string::npos);

  Scene loaded;
  expect_true("deserialize animation player phase 2 defaults",
              SceneSerializer::deserialize(json, loaded));
  expect_true("one entity after phase 2 defaults deserialize",
              loaded.getEntities().size() == 1);

  const SceneEntityDefinition& out = loaded.getEntities()[0];
  expect_true("timeScale restored",
              float_near(out.animation_player_time_scale, 0.5f));
  expect_true("slot0 restored", out.animation_player_slot0 == "idle");
  expect_true("slot1 restored", out.animation_player_slot1 == "walk");
  expect_true("blendWeight restored",
              float_near(out.animation_player_blend_weight, 0.35f));
  expect_true("clips map still restored",
              out.animation_player_clips.size() == 2);
}

/// Legacy entities without animation keys deserialize with defaults.
void deserializeLegacyEntityWithoutAnimation() {
  using namespace Blunder;
  ensureLogger();

  const char* kLegacy = R"({
  "type": "Scene",
  "guid": "aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee",
  "entities": [
    {
      "name": "Cube",
      "position": [0, 0, 0],
      "rotation": [0, 0, 0],
      "rotationMode": "euler_degrees"
    }
  ]
}
)";

  Scene loaded;
  expect_true("deserialize legacy entity without animation",
              SceneSerializer::deserialize(eastl::string(kLegacy), loaded));
  expect_true("legacy entity present", loaded.getEntities().size() == 1);
  expect_true("legacy has_skeleton false",
              !loaded.getEntities()[0].has_skeleton);
  expect_true("legacy animation_player_clips empty",
              loaded.getEntities()[0].animation_player_clips.empty());
  expect_true("legacy animation_clip_guids empty",
              loaded.getEntities()[0].animation_clip_guids.empty());
  expect_true("legacy timeScale default",
              float_near(loaded.getEntities()[0].animation_player_time_scale, 1.0f));
  expect_true("legacy slot0 empty",
              loaded.getEntities()[0].animation_player_slot0.empty());
  expect_true("legacy slot1 empty",
              loaded.getEntities()[0].animation_player_slot1.empty());
  expect_true("legacy blendWeight default",
              float_near(loaded.getEntities()[0].animation_player_blend_weight, 0.0f));
}

/// Legacy entities without a camera key deserialize with has_camera false.
void deserializeLegacyEntityWithoutCamera() {
  using namespace Blunder;
  ensureLogger();

  const char* kLegacy = R"({
  "type": "Scene",
  "guid": "aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee",
  "entities": [
    {
      "name": "Cube",
      "position": [0, 0, 0],
      "rotation": [0, 0, 0],
      "rotationMode": "euler_degrees"
    }
  ]
}
)";

  Scene loaded;
  expect_true("deserialize legacy entity without camera",
              SceneSerializer::deserialize(eastl::string(kLegacy), loaded));
  expect_true("legacy entity present", loaded.getEntities().size() == 1);
  expect_true("legacy has_camera false",
              !loaded.getEntities()[0].has_camera);
  expect_true("legacy has_light false", !loaded.getEntities()[0].has_light);
  expect_true("legacy has_fog false", !loaded.getEntities()[0].has_fog);
}

/// Quotes / backslashes in type names and string property values must round-trip.
void serializeAndParseEscapedBehaviourStrings() {
  using namespace Blunder;
  ensureLogger();

  Scene scene;
  scene.setGuid("aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee");

  SceneEntityDefinition entity;
  entity.name = "Actor";

  SceneBehaviourDeclaration quoted;
  quoted.type = "Game.\"Quoted\"";
  quoted.id = static_cast<BehaviourId>(7);
  quoted.properties.push_back(
      {"msg", Variant(eastl::string("say \"hi\"\\there"))});
  quoted.properties.push_back(
      {"path", Variant(eastl::string("C:\\temp\\file"))});
  entity.behaviours.push_back(eastl::move(quoted));
  scene.getEntities().push_back(eastl::move(entity));

  eastl::string json;
  expect_true("serialize escaped behaviour strings",
              SceneSerializer::serialize(scene, json));
  expect_true("json escapes quote in type",
              json.find("Game.\\\"Quoted\\\"") != eastl::string::npos);
  expect_true("json escapes quote in property",
              json.find("say \\\"hi\\\"") != eastl::string::npos);
  expect_true("json escapes backslash in property",
              json.find("C:\\\\temp\\\\file") != eastl::string::npos);

  Scene loaded;
  expect_true("deserialize escaped behaviour strings",
              SceneSerializer::deserialize(json, loaded));
  expect_true("escaped: one entity", loaded.getEntities().size() == 1);
  expect_true(
      "escaped: one behaviour",
      !loaded.getEntities().empty() &&
          loaded.getEntities()[0].behaviours.size() == 1);
  if (!loaded.getEntities().empty() &&
      loaded.getEntities()[0].behaviours.size() == 1) {
    const SceneBehaviourDeclaration& out = loaded.getEntities()[0].behaviours[0];
    expect_true("escaped: type unescaped", out.type == "Game.\"Quoted\"");
    expect_true("escaped: id", out.id == static_cast<BehaviourId>(7));
    expect_true("escaped: msg property",
                out.properties.size() >= 2 &&
                    out.properties[0].value ==
                        Variant(eastl::string("say \"hi\"\\there")));
    expect_true("escaped: path property",
                out.properties[1].value ==
                    Variant(eastl::string("C:\\temp\\file")));
  }
}

/// Scene-embedded AnimationTree topology round-trips through serialize/deserialize.
void serializeAndParseAnimationTreeTopology() {
  using namespace Blunder;
  ensureLogger();

  const char* kIdleGuid = "aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee";
  const char* kWalkGuid = "11111111-2222-4333-8444-555555555555";
  const char* kTurnGuid = "22222222-3333-4444-8555-666666666666";
  const char* kTripGuid = "33333333-4444-4555-8666-777777777777";

  Scene scene;
  scene.setGuid("dddddddd-dddd-4ddd-8ddd-dddddddddddd");

  SceneEntityDefinition entity;
  entity.name = "Dog";
  entity.has_skeleton = true;
  entity.animation_player_clips.push_back({"idle", eastl::string(kIdleGuid)});
  entity.animation_player_clips.push_back({"walk", eastl::string(kWalkGuid)});
  entity.animation_player_clips.push_back({"turn", eastl::string(kTurnGuid)});
  entity.animation_player_clips.push_back({"trip", eastl::string(kTripGuid)});
  entity.has_animation_tree = true;
  entity.animation_tree_active = true;
  entity.animation_tree_current_state = "Locomotion";
  entity.animation_tree_base_blend_space_node = "Locomotion";
  SceneEntityDefinition::AnimationTreeBlendSpaceDef locomotion;
  locomotion.node_name = "Locomotion";
  locomotion.scalar = 1.0f;
  locomotion.points.push_back({"idle", 0.0f});
  locomotion.points.push_back({"walk", 1.0f});
  entity.animation_tree_blend_spaces.push_back(eastl::move(locomotion));
  SceneEntityDefinition::AnimationTreeStateDef locomotion_state;
  locomotion_state.name = "Locomotion";
  locomotion_state.kind = "blendSpace1D";
  locomotion_state.blend_space_node = "Locomotion";
  entity.animation_tree_states.push_back(eastl::move(locomotion_state));
  entity.animation_tree_add2_clip = "turn";
  entity.animation_tree_add2_weight = 0.4f;
  entity.animation_tree_oneshot_clip = "trip";
  scene.getEntities().push_back(eastl::move(entity));

  eastl::string json;
  expect_true("serialize animation tree topology",
              SceneSerializer::serialize(scene, json));
  expect_true("json contains animationTree",
              json.find("\"animationTree\"") != eastl::string::npos);
  expect_true("json contains blendSpaces",
              json.find("\"blendSpaces\"") != eastl::string::npos);
  expect_true("json contains oneShotClip",
              json.find("\"oneShotClip\"") != eastl::string::npos);

  Scene loaded;
  expect_true("deserialize animation tree topology",
              SceneSerializer::deserialize(json, loaded));
  expect_true("one entity after tree deserialize",
              loaded.getEntities().size() == 1);

  const SceneEntityDefinition& out = loaded.getEntities()[0];
  expect_true("has_animation_tree restored", out.has_animation_tree);
  expect_true("active restored", out.animation_tree_active);
  expect_true("current state restored",
              out.animation_tree_current_state == "Locomotion");
  expect_true("base blend space restored",
              out.animation_tree_base_blend_space_node == "Locomotion");
  expect_true("one blend space restored",
              out.animation_tree_blend_spaces.size() == 1);
  if (out.animation_tree_blend_spaces.size() == 1) {
    const SceneEntityDefinition::AnimationTreeBlendSpaceDef& space =
        out.animation_tree_blend_spaces[0];
    expect_true("blend space node name", space.node_name == "Locomotion");
    expect_true("blend space scalar", float_near(space.scalar, 1.0f));
    expect_true("two blend points", space.points.size() == 2);
  }
  expect_true("one state restored", out.animation_tree_states.size() == 1);
  expect_true("add2 clip restored", out.animation_tree_add2_clip == "turn");
  expect_true("add2 weight restored", float_near(out.animation_tree_add2_weight, 0.4f));
  expect_true("oneshot slot restored", out.animation_tree_oneshot_clip == "trip");
}

void serializeAndParseEnvironmentFogEmissionAndLightNegative() {
  using namespace Blunder;
  ensureLogger();

  Scene scene;
  scene.setGuid("eeeeeeee-eeee-4eee-8eee-eeeeeeeeeeee");

  SceneEntityDefinition env_entity;
  env_entity.name = "WorldEnvironment";
  env_entity.has_environment = true;
  env_entity.environment.enabled = true;
  env_entity.environment.sky_enabled = true;
  env_entity.environment.ssao_enabled = true;
  env_entity.environment.sdfgi_enabled = true;
  env_entity.environment.glow_enabled = true;
  env_entity.environment.lut_enabled = true;
  env_entity.environment.tonemap_mode = 2;
  env_entity.environment.color_lut_path = "Resources/Textures/test_lut.png";
  env_entity.environment.sky_top = Vec3(0.2f, 0.3f, 0.7f);
  env_entity.environment.sky_horizon = Vec3(0.5f, 0.7f, 0.9f);
  env_entity.environment.sky_curve = 0.25f;
  env_entity.environment.sky_energy = 4.5f;
  env_entity.environment.background_color = Vec3(0.1f, 0.2f, 0.3f);
  env_entity.environment.background_energy = 0.6f;
  env_entity.environment.ssao_radius = 1.5f;
  env_entity.environment.ssao_intensity = 2.2f;
  env_entity.environment.ssao_power = 1.8f;
  env_entity.environment.ssao_strength = 0.65f;
  env_entity.environment.glow_strength = 1.1f;
  env_entity.environment.glow_bloom = 0.12f;
  env_entity.environment.glow_level3 = 1.25f;
  env_entity.has_fog = true;
  env_entity.fog.emission = Vec3(0.89f, 0.65f, 0.40f);
  env_entity.fog.emission_energy = 2.0f;
  env_entity.fog.ambient_inject = 1.08f;

  SceneEntityDefinition neg_light;
  neg_light.name = "NegativeFill";
  neg_light.has_light = true;
  neg_light.light.type = LightType::directional;
  neg_light.light.negative = true;
  neg_light.light.intensity = 0.4f;

  scene.getEntities().push_back(eastl::move(env_entity));
  scene.getEntities().push_back(eastl::move(neg_light));

  eastl::string json;
  expect_true("serialize env/fog emission/light negative",
              SceneSerializer::serialize(scene, json));
  expect_true("json contains tonemapMode",
              json.find("\"tonemapMode\"") != eastl::string::npos);
  expect_true("json contains colorLutPath",
              json.find("\"colorLutPath\"") != eastl::string::npos);
  expect_true("json contains fog emission",
              json.find("\"emission\"") != eastl::string::npos);
  expect_true("json contains fog emissionEnergy",
              json.find("\"emissionEnergy\"") != eastl::string::npos);
  expect_true("json contains fog ambientInject",
              json.find("\"ambientInject\"") != eastl::string::npos);
  expect_true("json contains light negative",
              json.find("\"negative\"") != eastl::string::npos);

  Scene loaded;
  expect_true("deserialize env/fog emission/light negative",
              SceneSerializer::deserialize(json, loaded));
  expect_true("two entities restored", loaded.getEntities().size() == 2);
  if (loaded.getEntities().size() == 2) {
    const SceneEntityDefinition& out_env = loaded.getEntities()[0];
    expect_true("has_environment restored", out_env.has_environment);
    expect_true("tonemap mode restored", out_env.environment.tonemap_mode == 2);
    expect_true("colorLutPath restored",
                out_env.environment.color_lut_path ==
                    "Resources/Textures/test_lut.png");
    expect_true("sky top restored",
                float_near(out_env.environment.sky_top.x, 0.2f) &&
                    float_near(out_env.environment.sky_top.y, 0.3f) &&
                    float_near(out_env.environment.sky_top.z, 0.7f));
    expect_true("fog emission rgb restored",
                float_near(out_env.fog.emission.x, 0.89f) &&
                    float_near(out_env.fog.emission.y, 0.65f) &&
                    float_near(out_env.fog.emission.z, 0.40f));
    expect_true("fog emissionEnergy restored",
                float_near(out_env.fog.emission_energy, 2.0f));
    expect_true("fog ambientInject restored",
                float_near(out_env.fog.ambient_inject, 1.08f));

    const SceneEntityDefinition& out_light = loaded.getEntities()[1];
    expect_true("light negative restored",
                out_light.has_light && out_light.light.negative);
  }
}

void serializeAndParseCameraFollowAndTether() {
  using namespace Blunder;
  ensureLogger();

  Scene scene;
  scene.setGuid("ffffffff-ffff-4fff-8fff-ffffffffffff");

  SceneEntityDefinition cam;
  cam.name = "FollowCam";
  cam.has_camera = true;
  cam.has_camera_follow = true;
  cam.camera_follow.enabled = true;
  cam.camera_follow.mode = "action";
  cam.camera_follow.hybrid_blend = 0.75f;
  cam.camera_follow.smoothing = 4.5f;
  cam.camera_follow.near_arm_length = 7.5f;
  cam.camera_follow.far_arm_length = 11.5f;
  cam.camera_follow.near_pitch_degrees = 35.0f;
  cam.camera_follow.far_pitch_degrees = 48.0f;
  cam.camera_follow.near_fov = 40.0f;
  cam.camera_follow.far_fov = 34.0f;
  cam.camera_follow.look_height = 0.8f;
  cam.camera_follow.zoom_out_threshold = 2.5f;
  cam.camera_follow.max_tether_length = 7.0f;
  cam.camera_follow.close_share = 0.35f;
  cam.camera_follow.far_share = 1.15f;
  cam.camera_follow.pan_limit = 2.25f;
  cam.camera_follow.dof_enabled = true;
  cam.camera_follow.dof_transition = 2.5f;
  cam.camera_follow.dof_amount = 0.42f;
  cam.camera_follow.primary_group = "Dog";
  cam.camera_follow.secondary_group = "Kid";

  SceneEntityDefinition tether;
  tether.name = "Tether";
  tether.has_tether = true;
  tether.tether.enabled = true;
  tether.tether.primary_group = "Primary";
  tether.tether.handler_group = "Handler";
  tether.tether.pivot_group = "Pivots";
  tether.tether.secured_anchor_entity = "PostAnchor";
  tether.tether.max_length = 5.5f;
  tether.tether.locking_threshold = 4.25f;
  tether.tether.ribbon_width = 0.04f;
  tether.tether.color = Vec3(0.9f, 0.25f, 0.15f);
  tether.tether.fixed_height = 0.45f;
  tether.tether.start_secured = true;
  tether.tether.lit = false;

  scene.getEntities().push_back(eastl::move(cam));
  scene.getEntities().push_back(eastl::move(tether));

  eastl::string json;
  expect_true("serialize cameraFollow and tether",
              SceneSerializer::serialize(scene, json));
  expect_true("json contains cameraFollow",
              json.find("\"cameraFollow\"") != eastl::string::npos);
  expect_true("json contains maxTetherLength",
              json.find("\"maxTetherLength\"") != eastl::string::npos);
  expect_true("json contains tether",
              json.find("\"tether\"") != eastl::string::npos);

  Scene loaded;
  expect_true("deserialize cameraFollow and tether",
              SceneSerializer::deserialize(json, loaded));
  expect_true("two entities restored", loaded.getEntities().size() == 2);
  if (loaded.getEntities().size() == 2) {
    const CameraFollowComponent& f = loaded.getEntities()[0].camera_follow;
    expect_true("has_camera_follow restored",
                loaded.getEntities()[0].has_camera_follow);
    expect_true("follow mode restored", f.mode == "action");
    expect_true("follow hybrid blend restored", float_near(f.hybrid_blend, 0.75f));
    expect_true("follow near/far pitch restored",
                float_near(f.near_pitch_degrees, 35.0f) &&
                    float_near(f.far_pitch_degrees, 48.0f));
    expect_true("follow max tether length restored",
                float_near(f.max_tether_length, 7.0f));
    expect_true("follow pan limit restored", float_near(f.pan_limit, 2.25f));
    expect_true("follow groups restored",
                f.primary_group == "Dog" && f.secondary_group == "Kid");

    const TetherComponent& t = loaded.getEntities()[1].tether;
    expect_true("has_tether restored", loaded.getEntities()[1].has_tether);
    expect_true("tether groups restored",
                t.primary_group == "Primary" && t.handler_group == "Handler" &&
                    t.pivot_group == "Pivots");
    expect_true("tether anchor restored",
                t.secured_anchor_entity == "PostAnchor" && t.start_secured &&
                    !t.lit);
    expect_true("tether lengths restored",
                float_near(t.max_length, 5.5f) &&
                    float_near(t.locking_threshold, 4.25f) &&
                    float_near(t.ribbon_width, 0.04f) &&
                    float_near(t.fixed_height, 0.45f));
    expect_true("tether color restored",
                float_near(t.color.x, 0.9f) && float_near(t.color.y, 0.25f) &&
                    float_near(t.color.z, 0.15f));
  }

  // Legacy aliases ("leash", "dogGroup", "maxLeashLength") are removed and ignored.
  const char* kLegacyLeash = R"({
  "type": "Scene",
  "guid": "ffffffff-ffff-4fff-8fff-ffffffffffff",
  "entities": [
    {
      "name": "Cam",
      "position": [0, 0, 0],
      "rotation": [0, 0, 0],
      "rotationMode": "euler_degrees",
      "cameraFollow": {
        "enabled": true,
        "zoomOutThreshold": 2.0,
        "maxLeashLength": 8.5
      }
    },
    {
      "name": "TetherLegacy",
      "position": [0, 0, 0],
      "rotation": [0, 0, 0],
      "rotationMode": "euler_degrees",
      "leash": {
        "dogGroup": "Hero",
        "handlerGroup": "Partner",
        "maxLength": 6.0
      }
    },
    {
      "name": "TetherLegacyField",
      "position": [0, 0, 0],
      "rotation": [0, 0, 0],
      "rotationMode": "euler_degrees",
      "tether": {
        "dogGroup": "Hero",
        "handlerGroup": "Partner",
        "maxLength": 6.0
      }
    }
  ]
})";
  Scene legacy;
  expect_true("deserialize scene with removed legacy keys",
              SceneSerializer::deserialize(eastl::string(kLegacyLeash), legacy));
  expect_true("removed maxLeashLength is ignored",
              legacy.getEntities().size() == 3 &&
                  legacy.getEntities()[0].has_camera_follow &&
                  !float_near(legacy.getEntities()[0].camera_follow.max_tether_length, 8.5f));
  expect_true("removed legacy leash component key is ignored",
              legacy.getEntities().size() == 3 &&
                  !legacy.getEntities()[1].has_tether);
  expect_true("removed legacy dogGroup field is ignored",
              legacy.getEntities().size() == 3 &&
                  legacy.getEntities()[2].has_tether &&
                  legacy.getEntities()[2].tether.primary_group.empty() &&
                  legacy.getEntities()[2].tether.handler_group == "Partner" &&
                  float_near(legacy.getEntities()[2].tether.max_length, 6.0f));

  // Canonical "tether", "primaryGroup", and "maxTetherLength" parse cleanly
  // even if stale legacy keys also appear in JSON.
  const char* kBothKeys = R"({
  "type": "Scene",
  "guid": "ffffffff-ffff-4fff-8fff-ffffffffffff",
  "entities": [
    {
      "name": "Cam",
      "position": [0, 0, 0],
      "rotation": [0, 0, 0],
      "rotationMode": "euler_degrees",
      "cameraFollow": {
        "zoomOutThreshold": 2.0,
        "maxLeashLength": 9.0,
        "maxTetherLength": 5.5
      }
    },
    {
      "name": "Both",
      "position": [0, 0, 0],
      "rotation": [0, 0, 0],
      "rotationMode": "euler_degrees",
      "leash": {
        "primaryGroup": "LegacyPrimary",
        "maxLength": 3.0
      },
      "tether": {
        "primaryGroup": "CanonPrimary",
        "maxLength": 7.5
      }
    }
  ]
})";
  Scene both;
  expect_true("deserialize canonical keys alongside stale legacy keys",
              SceneSerializer::deserialize(eastl::string(kBothKeys), both));
  expect_true("canonical maxTetherLength parsed cleanly",
              both.getEntities().size() == 2 &&
                  both.getEntities()[0].has_camera_follow &&
                  float_near(both.getEntities()[0].camera_follow.max_tether_length, 5.5f));
  expect_true("canonical tether parsed cleanly",
              both.getEntities().size() == 2 &&
                  both.getEntities()[1].has_tether &&
                  both.getEntities()[1].tether.primary_group == "CanonPrimary" &&
                  float_near(both.getEntities()[1].tether.max_length, 7.5f));
}

}  // namespace

int main() {
  serializeAndParseSceneGuid();
  serializeMeshAsGuid();
  loadLegacyPathMeshMigratesToGuidOnSave();
  serializeAndParseBehaviours();
  deserializeLegacyEntityWithoutBehaviours();
  deserializeBehavioursScopedKeyLookup();
  serializeAndParseEscapedBehaviourStrings();
  serializeAndParseCamera();
  serializeAndParseLightAllTypes();
  serializeAndParseFog();
  serializeAndParseColliderCctAndGroups();
  instantiateColliderAndGroups();
  instantiateLightLinkingResolvesNames();
  serializeAndParseAnimationPlayerAndSkeleton();
  serializeAndParseAnimationPlayerPhase2Defaults();
  serializeAndParseAnimationTreeTopology();
  serializeAndParseEnvironmentFogEmissionAndLightNegative();
  serializeAndParseCameraFollowAndTether();
  deserializeLegacyEntityWithoutAnimation();
  deserializeLegacyEntityWithoutCamera();

  const int exit_code = g_failures != 0 ? 1 : 0;
  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
  } else {
    std::fprintf(stdout, "scene_serializer_test: all passed\n");
  }

  Blunder::g_runtime_global_context.m_logger_system.reset();
  return exit_code;
}
