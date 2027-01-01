#include "runtime/core/log/log_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/scene.h"
#include "runtime/function/scene/scene_document.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_serializer.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void expect_text(const char* label, const std::string& actual, const std::string& expected) {
  if (actual == expected) {
    return;
  }
  std::fprintf(stderr, "FAIL %s\n actual size %zu expected size %zu\n", label,
               actual.size(), expected.size());
  const size_t limit = actual.size() < expected.size() ? actual.size() : expected.size();
  size_t mismatch = limit;
  for (size_t i = 0; i < limit; ++i) {
    if (actual[i] != expected[i]) {
      mismatch = i;
      break;
    }
  }
  const size_t begin = mismatch > 40 ? mismatch - 40 : 0;
  std::fprintf(stderr, " mismatch at %zu\n actual: %s\n expected: %s\n", mismatch,
               actual.substr(begin, 120).c_str(), expected.substr(begin, 120).c_str());
  ++g_failures;
}

bool float_near(float a, float b) {
  return std::fabs(a - b) <= 1.0e-4f;
}

void ensureLogger() {
  using namespace Blunder;
  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }
}

std::string onlySpanReplaced(const std::string& original, const char* old_value,
                             const char* new_value) {
  const size_t at = original.find(old_value);
  if (at == std::string::npos) {
    return std::string();
  }
  std::string expected = original;
  expected.replace(at, std::strlen(old_value), new_value);
  return expected;
}

/// Field spans are readable before any Scene object exists, and one value
/// replace leaves every other byte alone.
void oneFieldEditPreservesUnchangedSpans() {
  using namespace Blunder;
  const char* original =
      "{\n"
      "  \"type\": \"Scene\",\n"
      "  \"note\": \"KEEP_HEADER_SPAN\",\n"
      "  \"entities\": [\n"
      "    {\n"
      "      \"name\": \"Mover\",\n"
      "      \"position\": [0, 1, 0],\n"
      "      \"marker\": \"KEEP_ENTITY_SPAN } still\"\n"
      "    }\n"
      "  ]\n"
      "}\n";

  SceneDocument document;
  expect_true("index opens without a scene tree",
              document.open(eastl::string(original)));
  expect_true("one entity indexed", document.entityCount() == 1);
  expect_true("position addressed from the index",
              document.fieldText(0, "position") == eastl::string("[0, 1, 0]"));
  expect_true("brace inside a string stays one field",
              document.fieldText(0, "marker") ==
                  eastl::string("\"KEEP_ENTITY_SPAN } still\""));
  expect_true("replace position",
              document.replaceField(0, "position", eastl::string("[99, 8, 7]")));

  const std::string expected =
      onlySpanReplaced(original, "[0, 1, 0]", "[99, 8, 7]");
  const std::string actual(document.text().c_str(), document.text().size());
  expect_text("one-field edit keeps every other byte", actual, expected);
  expect_true("edited field reads back",
              document.fieldText(0, "position") == eastl::string("[99, 8, 7]"));
  expect_true("marker span still the original text",
              document.fieldText(0, "marker") ==
                  eastl::string("\"KEEP_ENTITY_SPAN } still\""));
}

void attachCameras(Blunder::SceneInstance& world, const Blunder::Scene& scene) {
  using namespace Blunder;
  for (const SceneEntityDefinition& definition : scene.getEntities()) {
    if (!definition.has_camera) {
      continue;
    }
    const EntityId id = world.findEntityByName(definition.name);
    if (isValid(id)) {
      world.setCamera(id, definition.camera);
    }
  }
}

/// A transform written on the live entity, including across tick, is the
/// transform serialize writes. Other spans stay the loaded bytes.
void tickTransformIsWhatSerializeWrites() {
  using namespace Blunder;
  ensureLogger();
  const char* original =
      "{\n"
      "  \"type\": \"Scene\",\n"
      "  \"note\": \"KEEP_HEADER_SPAN\",\n"
      "  \"entities\": [\n"
      "    {\n"
      "      \"name\": \"Mover\",\n"
      "      \"position\": [0, 1, 0],\n"
      "      \"rotation\": [0, 0, 0],\n"
      "      \"rotationMode\": \"euler_degrees\",\n"
      "      \"marker\": \"KEEP_ENTITY_SPAN\",\n"
      "      \"camera\" : { \"verticalFovDegrees\" : 37.5 }\n"
      "    },\n"
      "    {\n"
      "      \"name\": \"Still\",\n"
      "      \"position\": [3, 4, 5],\n"
      "      \"tag\": \"KEEP_OTHER_ENTITY\"\n"
      "    }\n"
      "  ]\n"
      "}\n";

  auto document = eastl::make_shared<SceneDocument>();
  expect_true("tick fixture indexes", document->open(eastl::string(original)));
  expect_true("mover position from index before any scene tree",
              document->fieldText(0, "position") == eastl::string("[0, 1, 0]"));

  Scene scene;
  expect_true("existing scene text still opens",
              SceneSerializer::deserialize(eastl::string(original), scene));
  SceneInstance world;
  expect_true("instantiate live entities", world.instantiate(scene));
  attachCameras(world, scene);
  world.setSceneDocument(document);

  const EntityId mover = world.findEntityByName("Mover");
  Vec3 position(0.0f);
  Quat rotation = glm::identity<Quat>();
  Vec3 scale(1.0f);
  expect_true("read mover transform",
              world.getTransform(mover, position, rotation, scale));
  expect_true("tick moves the same entity",
              world.setTransform(mover, Vec3(4.0f, 5.0f, 6.0f), rotation, scale));
  world.tick(1.0f / 60.0f);
  expect_true("tick kept the transform",
              world.getTransform(mover, position, rotation, scale));
  expect_true("ticked position x", float_near(position.x, 4.0f));
  expect_true("ticked position y", float_near(position.y, 5.0f));
  expect_true("ticked position z", float_near(position.z, 6.0f));

  eastl::string written;
  expect_true("serialize live instance",
              SceneSerializer::writeInstance(world, eastl::string(), written));
  const std::string actual(written.c_str(), written.size());
  const std::string expected = onlySpanReplaced(original, "[0, 1, 0]", "[4, 5, 6]");
  expect_text("serialize writes the ticked transform and no other byte", actual,
              expected);

  Scene loaded;
  expect_true("written text still opens",
              SceneSerializer::deserialize(written, loaded));
  expect_true("two entities saved", loaded.getEntities().size() == 2);
  if (loaded.getEntities().size() == 2) {
    const Vec3 saved = loaded.getEntities()[0].position;
    expect_true("saved position is the ticked position",
                float_near(saved.x, 4.0f) && float_near(saved.y, 5.0f) &&
                    float_near(saved.z, 6.0f));
    const Vec3 still = loaded.getEntities()[1].position;
    expect_true("other entity position unchanged",
                float_near(still.x, 3.0f) && float_near(still.y, 4.0f) &&
                    float_near(still.z, 5.0f));
    expect_true("camera component stayed on the entity",
                loaded.getEntities()[0].has_camera);
    expect_true("camera fov unchanged",
                float_near(loaded.getEntities()[0].camera.vertical_fov_degrees, 37.5f));
  }
}

void componentEditWritesThatComponentOnly() {
  using namespace Blunder;
  ensureLogger();
  const char* original =
      "{\n"
      "  \"type\": \"Scene\",\n"
      "  \"note\": \"KEEP_HEADER_SPAN\",\n"
      "  \"entities\": [\n"
      "    {\n"
      "      \"name\": \"Mover\",\n"
      "      \"position\": [0, 1, 0],\n"
      "      \"camera\" : { \"verticalFovDegrees\" : 37.5 }\n"
      "    },\n"
      "    {\n"
      "      \"name\": \"Still\",\n"
      "      \"position\": [3, 4, 5],\n"
      "      \"tag\": \"KEEP_OTHER_ENTITY\"\n"
      "    }\n"
      "  ]\n"
      "}\n";

  auto document = eastl::make_shared<SceneDocument>();
  expect_true("component fixture indexes", document->open(eastl::string(original)));
  Scene scene;
  expect_true("component fixture opens",
              SceneSerializer::deserialize(eastl::string(original), scene));
  SceneInstance world;
  expect_true("component fixture instantiates", world.instantiate(scene));
  attachCameras(world, scene);
  world.setSceneDocument(document);

  const EntityId mover = world.findEntityByName("Mover");
  CameraComponent* camera = world.getCamera(mover);
  expect_true("live camera exists", camera != nullptr);
  if (camera == nullptr) {
    return;
  }
  camera->vertical_fov_degrees = 12.25f;

  eastl::string written;
  expect_true("serialize camera edit",
              SceneSerializer::writeInstance(world, eastl::string(), written));
  const std::string actual(written.c_str(), written.size());
  expect_true("header span preserved",
              actual.find("KEEP_HEADER_SPAN") != std::string::npos);
  expect_true("position span preserved",
              actual.find("\"position\": [0, 1, 0]") != std::string::npos);
  expect_true("other entity preserved",
              actual.find("KEEP_OTHER_ENTITY") != std::string::npos &&
                  actual.find("\"position\": [3, 4, 5]") != std::string::npos);
  expect_true("old fov span replaced", actual.find("37.5") == std::string::npos);
  expect_true("serialize writes the live fov",
              actual.find("12.25") != std::string::npos);

  const SceneEntityIndex& still = document->entities()[1];
  const std::string still_text(document->text().data() + still.object_begin,
                               still.object_end - still.object_begin);
  expect_true("unchanged entity object is the original span",
              actual.find(still_text) != std::string::npos);

  Scene loaded;
  expect_true("camera edit still opens",
              SceneSerializer::deserialize(written, loaded));
  if (!loaded.getEntities().empty() && loaded.getEntities()[0].has_camera) {
    expect_true("loaded fov is the live component",
                float_near(loaded.getEntities()[0].camera.vertical_fov_degrees,
                           12.25f));
  } else {
    expect_true("loaded camera present", false);
  }
}

/// Deleting one entity and creating another keeps the exported count the same.
/// The save must not paste the deleted entity's spans onto the survivor.
void deleteAndCreateDoesNotReuseOldSpans() {
  using namespace Blunder;
  ensureLogger();
  const char* original =
      "{\n"
      "  \"type\": \"Scene\",\n"
      "  \"entities\": [\n"
      "    {\n"
      "      \"name\": \"Gone\",\n"
      "      \"position\": [1, 0, 0],\n"
      "      \"marker\": \"KEEP_GONE_SPAN\"\n"
      "    },\n"
      "    {\n"
      "      \"name\": \"Stay\",\n"
      "      \"position\": [2, 0, 0],\n"
      "      \"marker\": \"KEEP_STAY_SPAN\"\n"
      "    }\n"
      "  ]\n"
      "}\n";

  auto document = eastl::make_shared<SceneDocument>();
  expect_true("structural fixture indexes", document->open(eastl::string(original)));
  Scene scene;
  expect_true("structural fixture opens",
              SceneSerializer::deserialize(eastl::string(original), scene));
  SceneInstance world;
  expect_true("structural fixture instantiates", world.instantiate(scene));
  world.setSceneDocument(document);

  const EntityId gone = world.findEntityByName("Gone");
  expect_true("soft-delete gone", world.softDeleteEntity(gone));
  const EntityId created = world.createEntity(
      "New", Vec3(9.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
  expect_true("created replacement", isValid(created));

  eastl::string written;
  expect_true("serialize after delete and create",
              SceneSerializer::writeInstance(world, eastl::string(), written));
  const std::string actual(written.c_str(), written.size());
  expect_true("deleted marker is not attached to a survivor",
              actual.find("KEEP_GONE_SPAN") == std::string::npos);

  Scene loaded;
  expect_true("structural save opens", SceneSerializer::deserialize(written, loaded));
  expect_true("two live entities saved", loaded.getEntities().size() == 2);
  if (loaded.getEntities().size() == 2) {
    expect_true("first saved entity is Stay",
                loaded.getEntities()[0].name == eastl::string("Stay"));
    expect_true("Stay kept its position",
                float_near(loaded.getEntities()[0].position.x, 2.0f));
    expect_true("second saved entity is New",
                loaded.getEntities()[1].name == eastl::string("New"));
    expect_true("New has its own position",
                float_near(loaded.getEntities()[1].position.x, 9.0f));
  }
}

/// Legacy "leash" spans stay byte-identical when unmodified, and patch
/// in-place without appending a duplicate "tether" key when edited.
void legacyLeashSpanPatchingPreservesKeyAndUnmodifiedBytes() {
  using namespace Blunder;
  ensureLogger();
  const char* original =
      "{\n"
      "  \"type\": \"Scene\",\n"
      "  \"note\": \"KEEP_LEGACY_HEADER\",\n"
      "  \"entities\": [\n"
      "    {\n"
      "      \"name\": \"LegacyTether\",\n"
      "      \"position\": [0, 0, 0],\n"
      "      \"rotation\": [0, 0, 0],\n"
      "      \"rotationMode\": \"euler_degrees\",\n"
      "      \"leash\": {\n"
      "        \"enabled\": true,\n"
      "        \"primaryGroup\": \"Hero\",\n"
      "        \"maxLength\": 6\n"
      "      }\n"
      "    },\n"
      "    {\n"
      "      \"name\": \"Sibling\",\n"
      "      \"position\": [1, 2, 3],\n"
      "      \"tag\": \"KEEP_SIBLING_SPAN\"\n"
      "    }\n"
      "  ]\n"
      "}\n";

  auto document = eastl::make_shared<SceneDocument>();
  expect_true("legacy tether fixture indexes",
              document->open(eastl::string(original)));

  Scene scene;
  expect_true("legacy tether fixture parses",
              SceneSerializer::deserialize(document->text(), scene));
  expect_true("legacy tether loaded",
              scene.getEntities().size() == 2 &&
                  scene.getEntities()[0].has_tether &&
                  float_near(scene.getEntities()[0].tether.max_length, 6.0f));

  SceneInstance world;
  expect_true("legacy tether instantiates", world.instantiate(scene));
  world.setSceneDocument(document);

  // Unmodified save keeps exact original bytes including legacy "leash".
  eastl::string unchanged;
  expect_true("unmodified legacy write succeeds",
              SceneSerializer::writeInstance(world, eastl::string(), unchanged));
  expect_text("unmodified legacy save is byte-identical",
              std::string(unchanged.c_str(), unchanged.size()),
              std::string(original));

  // Editing tether patches the legacy "leash" value span in-place.
  const EntityId id = world.findEntityByName("LegacyTether");
  expect_true("legacy tether entity found", isValid(id));
  TetherComponent* tether = world.getTether(id);
  expect_true("live tether component present", tether != nullptr);
  if (tether != nullptr) {
    tether->max_length = 9.25f;
    tether->handler_group = "Guide";
  }

  eastl::string patched;
  expect_true("edited legacy write succeeds",
              SceneSerializer::writeInstance(world, eastl::string(), patched));
  const std::string patched_str(patched.c_str(), patched.size());
  expect_true("header span untouched",
              patched_str.find("KEEP_LEGACY_HEADER") != std::string::npos);
  expect_true("sibling span untouched",
              patched_str.find("KEEP_SIBLING_SPAN") != std::string::npos);
  expect_true("no duplicate tether key inserted",
              patched_str.find("\"tether\"") == std::string::npos);
  expect_true("legacy leash key patched in-place",
              patched_str.find("\"leash\"") != std::string::npos);

  Scene reloaded;
  expect_true("patched legacy scene deserializes",
              SceneSerializer::deserialize(patched, reloaded));
  expect_true("patched tether values restored",
              reloaded.getEntities().size() == 2 &&
                  reloaded.getEntities()[0].has_tether &&
                  float_near(reloaded.getEntities()[0].tether.max_length, 9.25f) &&
                  reloaded.getEntities()[0].tether.handler_group == "Guide");
}

}  // namespace

int main() {
  std::fprintf(stderr, "scene_index_test: one-field\n");
  std::fflush(stderr);
  oneFieldEditPreservesUnchangedSpans();
  std::fprintf(stderr, "scene_index_test: tick\n");
  std::fflush(stderr);
  tickTransformIsWhatSerializeWrites();
  std::fprintf(stderr, "scene_index_test: component\n");
  std::fflush(stderr);
  componentEditWritesThatComponentOnly();
  std::fprintf(stderr, "scene_index_test: structural\n");
  std::fflush(stderr);
  deleteAndCreateDoesNotReuseOldSpans();
  std::fprintf(stderr, "scene_index_test: legacy-tether\n");
  std::fflush(stderr);
  legacyLeashSpanPatchingPreservesKeyAndUnmodifiedBytes();
  if (g_failures != 0) {
    std::fprintf(stderr, "scene_index_test: %d failure(s)\n", g_failures);
    std::fflush(stderr);
    Blunder::g_runtime_global_context.m_logger_system.reset();
    return 1;
  }
  std::fprintf(stderr, "scene_index_test: all passed\n");
  std::fflush(stderr);
  Blunder::g_runtime_global_context.m_logger_system.reset();
  return 0;
}
