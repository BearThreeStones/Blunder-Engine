#include "runtime/core/reflection/engine_c_abi.h"
#include "runtime/core/reflection/native_abi_provider.h"

#include "runtime/core/log/console_ring.h"
#include "runtime/core/math/math_types.h"
#include "runtime/core/object/animation_player.h"
#include "runtime/core/object/animation_tree.h"
#include "runtime/core/object/animation_sync_group.h"
#include "runtime/core/object/cine_segment_service.h"
#include "runtime/core/object/object.h"
#include "runtime/core/object/object_db.h"
#include "runtime/core/object/object_id.h"
#include "runtime/core/object/skeleton_attach_modifier.h"
#include "runtime/core/object/skeleton_look_at_modifier.h"
#include "runtime/core/object/skeleton_modifier.h"
#include "runtime/core/object/skeleton_paper_mouth_modifier.h"
#include "runtime/core/object/skeleton_modifier_catalog.h"
#include "runtime/core/object/skeleton_spring_bone_modifier.h"
#include "runtime/core/reflection/class_db.h"
#include "runtime/core/reflection/lifecycle.h"
#include "runtime/core/reflection/message_dispatch.h"
#include "runtime/core/reflection/variant.h"
#include "runtime/function/scene/playtest_status.h"
#include "runtime/platform/input/gameplay_input.h"

#include "EASTL/hash_map.h"
#include "EASTL/string.h"
#include "EASTL/unique_ptr.h"
#include "EASTL/vector.h"

#include <cstring>

#if defined(_WIN32) || defined(_WIN64)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#else
#include <dlfcn.h>
#endif

using namespace Blunder;

namespace Blunder {
namespace detail {
void syncObjectEnabledToScene(Object* object, bool enabled);
}  // namespace detail
}  // namespace Blunder

namespace {

BlunderMessageHook g_blunder_message_hook = nullptr;

struct PoseAppliedCAbiBinding {
  BlunderObjectId object_id{0};
  BlunderPoseAppliedHook hook{nullptr};
  void* userdata{nullptr};
};

eastl::hash_map<BlunderObjectId,
                eastl::vector<eastl::unique_ptr<PoseAppliedCAbiBinding>>>
    g_pose_applied_bindings;

AnimationPlayer* animationPlayerForObject(BlunderObjectId id) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr) {
    return nullptr;
  }
  return object->ensureAnimationPlayer();
}

AnimationTree* animationTreeForObject(BlunderObjectId id) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr) {
    return nullptr;
  }
  return object->getAnimationTree();
}

AnimationTree* ensureAnimationTreeForObject(BlunderObjectId id) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr) {
    return nullptr;
  }
  return object->ensureAnimationTree();
}

bool copyAbiString(const eastl::string& src, char* out, int capacity) {
  if (out == nullptr || capacity <= 0) {
    return false;
  }
  out[0] = '\0';
  const size_t n = static_cast<size_t>(capacity - 1) < src.size()
                       ? static_cast<size_t>(capacity - 1)
                       : src.size();
  if (n > 0) {
    std::memcpy(out, src.c_str(), n);
  }
  out[n] = '\0';
  return true;
}

void pose_applied_c_abi_bridge(AnimationPlayer& /*player*/, void* userdata) {
  auto* binding = static_cast<PoseAppliedCAbiBinding*>(userdata);
  if (binding == nullptr || binding->hook == nullptr) {
    return;
  }
  binding->hook(binding->object_id, binding->userdata);
}

void removePoseAppliedBindingsForObject(BlunderObjectId id) {
  g_pose_applied_bindings.erase(id);
}

void* propertyInstance(Object* object, const char* class_name) {
  if (object == nullptr || class_name == nullptr) {
    return nullptr;
  }
  if (eastl::string(class_name) == "AnimationPlayer") {
    return object->getAnimationPlayer();
  }
  if (eastl::string(class_name) == "AnimationTree") {
    return object->getAnimationTree();
  }
  return object;
}

BlunderMessageArg toBlunderMessageArg(const MessageArg& arg) {
  BlunderMessageArg out{};
  out.kind = static_cast<uint8_t>(arg.kind);
  switch (arg.kind) {
    case MessageArgKind::Bool:
      out.b = arg.b ? 1 : 0;
      break;
    case MessageArgKind::Int:
      out.i = arg.i;
      break;
    case MessageArgKind::Float:
      out.f = arg.f;
      break;
    case MessageArgKind::ObjectId:
      out.object_id = static_cast<BlunderObjectId>(arg.object_id);
      break;
    case MessageArgKind::Nil:
      break;
  }
  return out;
}

MessageArg fromBlunderMessageArg(const BlunderMessageArg& arg) {
  MessageArg out{};
  out.kind = static_cast<MessageArgKind>(arg.kind);
  switch (out.kind) {
    case MessageArgKind::Bool:
      out.b = arg.b != 0;
      break;
    case MessageArgKind::Int:
      out.i = arg.i;
      break;
    case MessageArgKind::Float:
      out.f = arg.f;
      break;
    case MessageArgKind::ObjectId:
      out.object_id = static_cast<ObjectId>(arg.object_id);
      break;
    case MessageArgKind::Nil:
      break;
  }
  return out;
}

void message_hook_adapter(void* script_peer, MessageId id, const MessageArg* args,
                          int argc) {
  if (g_blunder_message_hook == nullptr) {
    return;
  }
  BlunderMessageArg c_args[4]{};
  const int n = argc < 0 ? 0 : (argc > 4 ? 4 : argc);
  if (args != nullptr) {
    for (int i = 0; i < n; ++i) {
      c_args[i] = toBlunderMessageArg(args[i]);
    }
  }
  g_blunder_message_hook(script_peer, id, c_args, argc);
}

}  // namespace

extern "C" {

int blunder_engine_abi_version(void) { return BLUNDER_ENGINE_C_ABI_VERSION; }

BlunderObjectId blunder_object_create(void) {
  return static_cast<BlunderObjectId>(ObjectDB::create());
}

int blunder_object_destroy(BlunderObjectId id) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationPlayer* player = object->getAnimationPlayer();
  if (player != nullptr) {
    player->clearPoseAppliedListeners();
  }
  removePoseAppliedBindingsForObject(id);
  ObjectDB::destroy(static_cast<ObjectId>(id));
  return BLUNDER_ENGINE_OK;
}

int blunder_object_is_valid(BlunderObjectId id) {
  return ObjectDB::get(static_cast<ObjectId>(id)) != nullptr ? 1 : 0;
}

int blunder_object_set_bool_property(BlunderObjectId id, const char* class_name,
                                     const char* property_name, int value) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  void* instance = propertyInstance(object, class_name);
  if (instance == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const bool ok = ClassDB::setProperty(instance, class_name, property_name,
                                       Variant(value != 0));
  if (ok && class_name != nullptr && property_name != nullptr &&
      std::strcmp(class_name, "Object") == 0 &&
      std::strcmp(property_name, "enabled") == 0) {
    Blunder::detail::syncObjectEnabledToScene(object, value != 0);
  }
  return ok ? BLUNDER_ENGINE_OK : BLUNDER_ENGINE_ERROR;
}

int blunder_object_get_bool_property(BlunderObjectId id, const char* class_name,
                                     const char* property_name,
                                     int* out_value) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr || out_value == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  void* instance = propertyInstance(object, class_name);
  if (instance == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  Variant value;
  if (!ClassDB::getProperty(instance, class_name, property_name, value)) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_value = value.asBool() ? 1 : 0;
  return BLUNDER_ENGINE_OK;
}

BlunderBehaviourId blunder_object_add_behaviour(BlunderObjectId id,
                                                const char* type_name) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr || type_name == nullptr) {
    return 0;
  }
  return static_cast<BlunderBehaviourId>(
      object->addBehaviour(eastl::string(type_name)));
}

int blunder_object_remove_behaviour(BlunderObjectId id,
                                    BlunderBehaviourId behaviour_id) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return object->removeBehaviour(static_cast<BehaviourId>(behaviour_id))
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_object_behaviour_count(BlunderObjectId id) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr) {
    return 0;
  }
  return static_cast<int>(object->getBehaviourCount());
}

BlunderBehaviourId blunder_object_behaviour_id_at(BlunderObjectId id,
                                                 int index) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr || index < 0) {
    return 0;
  }
  return static_cast<BlunderBehaviourId>(
      object->getBehaviourIdAt(static_cast<size_t>(index)));
}

int blunder_object_set_behaviour_peer(BlunderObjectId id,
                                      BlunderBehaviourId behaviour_id,
                                      void* peer) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr ||
      object->getBehaviourTypeName(static_cast<BehaviourId>(behaviour_id)) ==
          nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  object->setBehaviourScriptPeer(static_cast<BehaviourId>(behaviour_id), peer);
  return BLUNDER_ENGINE_OK;
}

void* blunder_object_get_behaviour_peer(BlunderObjectId id,
                                        BlunderBehaviourId behaviour_id) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr) {
    return nullptr;
  }
  return object->getBehaviourScriptPeer(
      static_cast<BehaviourId>(behaviour_id));
}

int blunder_object_set_vec3_property(BlunderObjectId id, const char* class_name,
                                     const char* property_name, float x,
                                     float y, float z) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return ClassDB::setProperty(object, class_name, property_name,
                              Variant(Vec3{x, y, z}))
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_object_get_vec3_property(BlunderObjectId id, const char* class_name,
                                     const char* property_name, float* x,
                                     float* y, float* z) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr || x == nullptr || y == nullptr || z == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  Variant value;
  if (!ClassDB::getProperty(object, class_name, property_name, value)) {
    return BLUNDER_ENGINE_ERROR;
  }
  if (value.getType() != VariantType::Vec3) {
    return BLUNDER_ENGINE_ERROR;
  }
  const Vec3 v = value.asVec3();
  *x = v.x;
  *y = v.y;
  *z = v.z;
  return BLUNDER_ENGINE_OK;
}

int blunder_object_set_quat_property(BlunderObjectId id, const char* class_name,
                                     const char* property_name, float x,
                                     float y, float z, float w) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return ClassDB::setProperty(object, class_name, property_name,
                              Variant(Quat(w, x, y, z)))
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_object_get_quat_property(BlunderObjectId id, const char* class_name,
                                     const char* property_name, float* x,
                                     float* y, float* z, float* w) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr || x == nullptr || y == nullptr || z == nullptr ||
      w == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  Variant value;
  if (!ClassDB::getProperty(object, class_name, property_name, value)) {
    return BLUNDER_ENGINE_ERROR;
  }
  if (value.getType() != VariantType::Quat) {
    return BLUNDER_ENGINE_ERROR;
  }
  const Quat q = value.asQuat();
  *x = q.x;
  *y = q.y;
  *z = q.z;
  *w = q.w;
  return BLUNDER_ENGINE_OK;
}

int blunder_lifecycle_set_tick_hook(const char* class_name,
                                    BlunderTickHook hook) {
  LifecycleDispatch::setTickHook(class_name, hook);
  return BLUNDER_ENGINE_OK;
}

int blunder_lifecycle_set_ready_hook(const char* class_name,
                                     BlunderReadyHook hook) {
  LifecycleDispatch::setReadyHook(class_name, hook);
  return BLUNDER_ENGINE_OK;
}

int blunder_lifecycle_set_destroy_hook(const char* class_name,
                                       BlunderDestroyHook hook) {
  LifecycleDispatch::setDestroyHook(class_name, hook);
  return BLUNDER_ENGINE_OK;
}

int blunder_lifecycle_clear_hooks(void) {
  LifecycleDispatch::clear();
  return BLUNDER_ENGINE_OK;
}

int blunder_lifecycle_invoke_ready(BlunderObjectId id) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  LifecycleDispatch::invokeReady(object);
  return BLUNDER_ENGINE_OK;
}

int blunder_lifecycle_invoke_tick(BlunderObjectId id, float delta_time) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  LifecycleDispatch::invokeTick(object, delta_time);
  return BLUNDER_ENGINE_OK;
}

int blunder_lifecycle_invoke_destroy(BlunderObjectId id) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  LifecycleDispatch::invokeDestroy(object);
  return BLUNDER_ENGINE_OK;
}

int blunder_ptrcall(const char* class_name, const char* method_name,
                    BlunderObjectId id, const void** args, void* ret) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  MethodBind* bind = ClassDB::getMethod(class_name, method_name);
  if (object == nullptr || bind == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  bind->ptrcall(object, args, ret);
  return BLUNDER_ENGINE_OK;
}

int blunder_gameplay_input_get_move(float* out_x, float* out_y) {
  if (out_x == nullptr || out_y == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const GameplayInputState& state = gameplayInputState();
  *out_x = state.locomotionX();
  *out_y = state.locomotionY();
  return BLUNDER_ENGINE_OK;
}

int blunder_gameplay_input_was_jump_pressed(int* out_pressed) {
  if (out_pressed == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_pressed = gameplayInputState().current().jump_pressed ? 1 : 0;
  return BLUNDER_ENGINE_OK;
}

int blunder_gameplay_input_get_mouse_delta(float* out_x, float* out_y) {
  if (out_x == nullptr || out_y == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const GameplayInputSnapshot snap = gameplayInputState().current();
  *out_x = snap.mouse_dx;
  *out_y = snap.mouse_dy;
  return BLUNDER_ENGINE_OK;
}

int blunder_gameplay_input_get_pan(float* out_x, float* out_y) {
  if (out_x == nullptr || out_y == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const GameplayInputSnapshot snap = gameplayInputState().current();
  *out_x = snap.pan_x;
  *out_y = snap.pan_y;
  return BLUNDER_ENGINE_OK;
}

int blunder_gameplay_input_get_pad(float* out_x, float* out_y, int* out_active) {
  if (out_x == nullptr || out_y == nullptr || out_active == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const GameplayInputState& state = gameplayInputState();
  *out_x = state.padX();
  *out_y = state.padY();
  *out_active = state.padActive() ? 1 : 0;
  return BLUNDER_ENGINE_OK;
}

int blunder_gameplay_input_set_locomotion(float move_x, float move_y, float aim_x,
                                          float aim_y, int active) {
  gameplayInputState().setLocomotion(move_x, move_y, aim_x, aim_y, active != 0);
  return BLUNDER_ENGINE_OK;
}

int blunder_gameplay_input_is_key_down(int sdl_scancode, int* out_down,
                                       int* out_virtual_active) {
  if (out_down == nullptr || out_virtual_active == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const GameplayInputState& state = gameplayInputState();
  const bool active = state.virtualKeysActive();
  *out_virtual_active = active ? 1 : 0;
  *out_down = active && state.isVirtualKeyDown(sdl_scancode) ? 1 : 0;
  return BLUNDER_ENGINE_OK;
}

int blunder_message_register(const char* name, BlunderMessageId* out_id) {
  if (out_id == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const MessageId id = MessageDispatch::registerName(name);
  if (id == k_invalid_message_id) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_id = id;
  return BLUNDER_ENGINE_OK;
}

int blunder_message_send(BlunderObjectId target, BlunderMessageId id,
                         const BlunderMessageArg* args, int argc) {
  MessageArg native_args[4]{};
  const int n = argc < 0 ? 0 : (argc > 4 ? 4 : argc);
  if (args != nullptr) {
    for (int i = 0; i < n; ++i) {
      native_args[i] = fromBlunderMessageArg(args[i]);
    }
  }
  return MessageDispatch::send(static_cast<ObjectId>(target), id, native_args,
                               argc)
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_message_set_hook(BlunderMessageHook hook) {
  g_blunder_message_hook = hook;
  MessageDispatch::setHook(hook != nullptr ? &message_hook_adapter : nullptr);
  return BLUNDER_ENGINE_OK;
}

int blunder_message_clear_hook(void) {
  g_blunder_message_hook = nullptr;
  MessageDispatch::setHook(nullptr);
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_player_play(BlunderObjectId id, const char* clip_name) {
  if (clip_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationPlayer* player = animationPlayerForObject(id);
  if (player == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return player->play(eastl::string(clip_name)) ? BLUNDER_ENGINE_OK
                                                : BLUNDER_ENGINE_ERROR;
}

int blunder_animation_player_play_with_fade(BlunderObjectId id,
                                          const char* clip_name,
                                          float fade_seconds) {
  if (clip_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationPlayer* player = animationPlayerForObject(id);
  if (player == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return player->play(eastl::string(clip_name), fade_seconds)
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_animation_player_set_slot(BlunderObjectId id, int slot_index,
                                      const char* clip_name) {
  if (clip_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationPlayer* player = animationPlayerForObject(id);
  if (player == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return player->setSlot(slot_index, eastl::string(clip_name))
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_animation_player_get_slot(BlunderObjectId id, int slot_index,
                                      char* out_name, int name_capacity) {
  if (out_name == nullptr || name_capacity <= 0) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationPlayer* player = animationPlayerForObject(id);
  if (player == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const eastl::string& slot_name = player->getSlotClipName(slot_index);
  out_name[0] = '\0';
  if (slot_name.empty()) {
    return BLUNDER_ENGINE_OK;
  }
  const size_t copy_len =
      static_cast<size_t>(name_capacity - 1) < slot_name.size()
          ? static_cast<size_t>(name_capacity - 1)
          : slot_name.size();
  std::memcpy(out_name, slot_name.c_str(), copy_len);
  out_name[copy_len] = '\0';
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_player_set_blend_weight(BlunderObjectId id,
                                              float weight) {
  AnimationPlayer* player = animationPlayerForObject(id);
  if (player == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  player->setBlendWeight(weight);
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_player_get_blend_weight(BlunderObjectId id,
                                              float* out_weight) {
  AnimationPlayer* player = animationPlayerForObject(id);
  if (player == nullptr || out_weight == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_weight = player->getBlendWeight();
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_player_set_time_scale(BlunderObjectId id, float scale) {
  AnimationPlayer* player = animationPlayerForObject(id);
  if (player == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  player->setTimeScale(scale);
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_player_get_time_scale(BlunderObjectId id,
                                            float* out_scale) {
  AnimationPlayer* player = animationPlayerForObject(id);
  if (player == nullptr || out_scale == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_scale = player->getTimeScale();
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_player_stop(BlunderObjectId id) {
  AnimationPlayer* player = animationPlayerForObject(id);
  if (player == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  player->stop();
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_player_set_loop(BlunderObjectId id, int loop) {
  AnimationPlayer* player = animationPlayerForObject(id);
  if (player == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  player->setLoop(loop != 0);
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_player_get_playback_position(BlunderObjectId id,
                                                   float* out_position) {
  AnimationPlayer* player = animationPlayerForObject(id);
  if (player == nullptr || out_position == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_position = player->getPlaybackPosition();
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_player_get_clip_length(BlunderObjectId id,
                                             float* out_length) {
  AnimationPlayer* player = animationPlayerForObject(id);
  if (player == nullptr || out_length == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_length = player->getClipLength();
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_player_add_pose_applied_listener(
    BlunderObjectId id, BlunderPoseAppliedHook hook, void* userdata) {
  if (hook == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationPlayer* player = animationPlayerForObject(id);
  if (player == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }

  auto binding = eastl::make_unique<PoseAppliedCAbiBinding>();
  binding->object_id = id;
  binding->hook = hook;
  binding->userdata = userdata;
  player->addPoseAppliedListener(&pose_applied_c_abi_bridge, binding.get());
  g_pose_applied_bindings[id].push_back(eastl::move(binding));
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_player_clear_pose_applied_listeners(BlunderObjectId id) {
  AnimationPlayer* player = animationPlayerForObject(id);
  if (player == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  player->clearPoseAppliedListeners();
  removePoseAppliedBindingsForObject(id);
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_set_active(BlunderObjectId id, int active) {
  AnimationTree* tree = animationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return tree->setActive(active != 0) ? BLUNDER_ENGINE_OK : BLUNDER_ENGINE_ERROR;
}

int blunder_animation_tree_get_active(BlunderObjectId id, int* out_active) {
  if (out_active == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = animationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_active = tree->isActive() ? 1 : 0;
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_travel(BlunderObjectId id, const char* state_name) {
  if (state_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = animationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return tree->travel(eastl::string(state_name)) ? BLUNDER_ENGINE_OK
                                                  : BLUNDER_ENGINE_ERROR;
}

int blunder_animation_tree_start(BlunderObjectId id, const char* state_name) {
  if (state_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = animationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return tree->start(eastl::string(state_name)) ? BLUNDER_ENGINE_OK
                                                : BLUNDER_ENGINE_ERROR;
}

int blunder_animation_tree_set_blend_space_scalar(BlunderObjectId id,
                                                  const char* node_name,
                                                  float scalar) {
  if (node_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = animationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  tree->setBlendSpaceScalar(eastl::string(node_name), scalar);
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_get_blend_space_scalar(BlunderObjectId id,
                                                  const char* node_name,
                                                  float* out_scalar) {
  if (node_name == nullptr || out_scalar == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = animationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_scalar = tree->getBlendSpaceScalar(eastl::string(node_name));
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_request_one_shot(BlunderObjectId id,
                                            const char* clip_name) {
  if (clip_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = animationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return tree->requestOneShot(eastl::string(clip_name)) ? BLUNDER_ENGINE_OK
                                                        : BLUNDER_ENGINE_ERROR;
}

int blunder_animation_tree_play(BlunderObjectId id, const char* clip_name) {
  if (clip_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = animationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return tree->clipPlay(eastl::string(clip_name)) ? BLUNDER_ENGINE_OK
                                                  : BLUNDER_ENGINE_ERROR;
}

int blunder_animation_tree_set_add2_weight(BlunderObjectId id, float weight) {
  AnimationTree* tree = animationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  tree->setAdd2Weight(weight);
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_get_add2_weight(BlunderObjectId id,
                                           float* out_weight) {
  if (out_weight == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = animationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_weight = tree->getAdd2Weight();
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_set_blend_space_2d_param(BlunderObjectId id,
                                                    const char* node_name,
                                                    float x, float y) {
  if (node_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = animationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  tree->setBlendSpace2DParam(eastl::string(node_name), x, y);
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_get_blend_space_2d_param(BlunderObjectId id,
                                                    const char* node_name,
                                                    float* out_x,
                                                    float* out_y) {
  if (node_name == nullptr || out_x == nullptr || out_y == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = animationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const BlendSpace2DParam param =
      tree->getBlendSpace2DParam(eastl::string(node_name));
  *out_x = param.x;
  *out_y = param.y;
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_set_asset_guid(BlunderObjectId id, const char* guid) {
  AnimationTree* tree = animationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  tree->setAssetGuid(guid != nullptr ? eastl::string(guid) : eastl::string());
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_get_asset_guid(BlunderObjectId id, char* out_guid,
                                          int guid_capacity) {
  if (out_guid == nullptr || guid_capacity <= 0) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = animationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const eastl::string& guid = tree->getAssetGuid();
  out_guid[0] = '\0';
  if (guid.empty()) {
    return BLUNDER_ENGINE_OK;
  }
  const size_t copy_len =
      static_cast<size_t>(guid_capacity - 1) < guid.size()
          ? static_cast<size_t>(guid_capacity - 1)
          : guid.size();
  std::memcpy(out_guid, guid.c_str(), copy_len);
  out_guid[copy_len] = '\0';
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_set_tree_param_bool(BlunderObjectId id,
                                               const char* name, int value) {
  if (name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = animationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  tree->setTreeParamBool(eastl::string(name), value != 0);
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_get_tree_param_bool(BlunderObjectId id,
                                               const char* name,
                                               int* out_value) {
  if (name == nullptr || out_value == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = animationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_value = tree->getTreeParamBool(eastl::string(name)) ? 1 : 0;
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_set_tree_param_float(BlunderObjectId id,
                                                const char* name, float value) {
  if (name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = animationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  tree->setTreeParamFloat(eastl::string(name), value);
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_get_tree_param_float(BlunderObjectId id,
                                                const char* name,
                                                float* out_value) {
  if (name == nullptr || out_value == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = animationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_value = tree->getTreeParamFloat(eastl::string(name));
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_count(BlunderObjectId id, int* out_count) {
  if (out_count == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_count = static_cast<int>(object->getSkeletonModifierCount());
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_set_enabled(BlunderObjectId id, int index,
                                          int enabled) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr || index < 0) {
    return BLUNDER_ENGINE_ERROR;
  }
  SkeletonModifier* modifier =
      object->getSkeletonModifierAt(static_cast<size_t>(index));
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  modifier->setEnabled(enabled != 0);
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_get_enabled(BlunderObjectId id, int index,
                                          int* out_enabled) {
  if (out_enabled == nullptr || index < 0) {
    return BLUNDER_ENGINE_ERROR;
  }
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const SkeletonModifier* modifier =
      object->getSkeletonModifierAt(static_cast<size_t>(index));
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_enabled = modifier->isEnabled() ? 1 : 0;
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_move(BlunderObjectId id, int from_index,
                                   int to_index) {
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr || from_index < 0 || to_index < 0) {
    return BLUNDER_ENGINE_ERROR;
  }
  return object->moveSkeletonModifier(static_cast<size_t>(from_index),
                                     static_cast<size_t>(to_index))
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

namespace {

SkeletonModifier* skeletonModifierAt(BlunderObjectId id, int index) {
  if (index < 0) {
    return nullptr;
  }
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr) {
    return nullptr;
  }
  return object->getSkeletonModifierAt(static_cast<size_t>(index));
}

SkeletonPaperMouthModifier* paperMouthModifierAt(BlunderObjectId id,
                                                 int index) {
  SkeletonModifier* modifier = skeletonModifierAt(id, index);
  if (modifier == nullptr ||
      std::strcmp(modifier->getTypeName(), "PaperMouth") != 0) {
    return nullptr;
  }
  return static_cast<SkeletonPaperMouthModifier*>(modifier);
}

SkeletonAttachModifier* attachModifierAt(BlunderObjectId id, int index) {
  SkeletonModifier* modifier = skeletonModifierAt(id, index);
  if (modifier == nullptr ||
      std::strcmp(modifier->getTypeName(), "SkeletonAttachModifier") != 0) {
    return nullptr;
  }
  return static_cast<SkeletonAttachModifier*>(modifier);
}

SkeletonLookAtModifier* lookAtModifierAt(BlunderObjectId id, int index) {
  SkeletonModifier* modifier = skeletonModifierAt(id, index);
  if (modifier == nullptr ||
      std::strcmp(modifier->getTypeName(), "SkeletonLookAtModifier") != 0) {
    return nullptr;
  }
  return static_cast<SkeletonLookAtModifier*>(modifier);
}

SkeletonSpringBoneModifier* springBoneModifierAt(BlunderObjectId id, int index) {
  SkeletonModifier* modifier = skeletonModifierAt(id, index);
  if (modifier == nullptr ||
      std::strcmp(modifier->getTypeName(), "SpringBone") != 0) {
    return nullptr;
  }
  return static_cast<SkeletonSpringBoneModifier*>(modifier);
}

void copyStringToBuffer(const eastl::string& value, char* out_buffer,
                        int capacity) {
  if (out_buffer == nullptr || capacity <= 0) {
    return;
  }
  out_buffer[0] = '\0';
  if (value.empty()) {
    return;
  }
  const size_t copy_len =
      static_cast<size_t>(capacity - 1) < value.size()
          ? static_cast<size_t>(capacity - 1)
          : value.size();
  std::memcpy(out_buffer, value.c_str(), copy_len);
  out_buffer[copy_len] = '\0';
}

}  // namespace

int blunder_skeleton_modifier_set_paper_mouth_open_amount(
    BlunderObjectId id, int index, float open_amount) {
  SkeletonPaperMouthModifier* modifier = paperMouthModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  modifier->setOpenAmount(open_amount);
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_get_paper_mouth_open_amount(
    BlunderObjectId id, int index, float* out_open_amount) {
  if (out_open_amount == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const SkeletonPaperMouthModifier* modifier = paperMouthModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_open_amount = modifier->getOpenAmount();
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_set_paper_mouth_bone_name(BlunderObjectId id,
                                                        int index,
                                                        const char* bone_name) {
  if (bone_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  SkeletonPaperMouthModifier* modifier = paperMouthModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  modifier->setBoneName(eastl::string(bone_name));
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_get_paper_mouth_bone_name(
    BlunderObjectId id, int index, char* out_bone_name, int name_capacity) {
  if (out_bone_name == nullptr || name_capacity <= 0) {
    return BLUNDER_ENGINE_ERROR;
  }
  const SkeletonPaperMouthModifier* modifier = paperMouthModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  copyStringToBuffer(modifier->getBoneName(), out_bone_name, name_capacity);
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_set_attach_bone_name(BlunderObjectId id,
                                                   int index,
                                                   const char* bone_name) {
  if (bone_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  SkeletonAttachModifier* modifier = attachModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  modifier->setBoneName(eastl::string(bone_name));
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_get_attach_bone_name(BlunderObjectId id,
                                                   int index,
                                                   char* out_bone_name,
                                                   int name_capacity) {
  if (out_bone_name == nullptr || name_capacity <= 0) {
    return BLUNDER_ENGINE_ERROR;
  }
  const SkeletonAttachModifier* modifier = attachModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  copyStringToBuffer(modifier->getBoneName(), out_bone_name, name_capacity);
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_set_attach_child_object_id(
    BlunderObjectId id, int index, BlunderObjectId child_object_id) {
  SkeletonAttachModifier* modifier = attachModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  modifier->setChildObjectId(static_cast<ObjectId>(child_object_id));
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_get_attach_child_object_id(
    BlunderObjectId id, int index, BlunderObjectId* out_child_object_id) {
  if (out_child_object_id == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const SkeletonAttachModifier* modifier = attachModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_child_object_id =
      static_cast<BlunderObjectId>(modifier->getChildObjectId());
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_set_look_at_target(BlunderObjectId id, int index,
                                               float x, float y, float z) {
  SkeletonLookAtModifier* modifier = lookAtModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  modifier->setTarget(Vec3(x, y, z));
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_get_look_at_target(BlunderObjectId id, int index,
                                                 float* out_x, float* out_y,
                                                 float* out_z) {
  if (out_x == nullptr || out_y == nullptr || out_z == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const SkeletonLookAtModifier* modifier = lookAtModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const Vec3& target = modifier->getTarget();
  *out_x = target.x;
  *out_y = target.y;
  *out_z = target.z;
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_set_look_at_bone_name(BlunderObjectId id,
                                                  int index,
                                                  const char* bone_name) {
  if (bone_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  SkeletonLookAtModifier* modifier = lookAtModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  modifier->setBoneName(eastl::string(bone_name));
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_get_look_at_bone_name(BlunderObjectId id,
                                                    int index,
                                                    char* out_bone_name,
                                                    int name_capacity) {
  if (out_bone_name == nullptr || name_capacity <= 0) {
    return BLUNDER_ENGINE_ERROR;
  }
  const SkeletonLookAtModifier* modifier = lookAtModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  copyStringToBuffer(modifier->getBoneName(), out_bone_name, name_capacity);
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_set_spring_bone_root_bone_name(
    BlunderObjectId id, int index, const char* bone_name) {
  if (bone_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  SkeletonSpringBoneModifier* modifier = springBoneModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  modifier->setRootBoneName(eastl::string(bone_name));
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_get_spring_bone_root_bone_name(
    BlunderObjectId id, int index, char* out_bone_name, int name_capacity) {
  if (out_bone_name == nullptr || name_capacity <= 0) {
    return BLUNDER_ENGINE_ERROR;
  }
  const SkeletonSpringBoneModifier* modifier = springBoneModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  copyStringToBuffer(modifier->getRootBoneName(), out_bone_name, name_capacity);
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_set_spring_bone_end_bone_name(
    BlunderObjectId id, int index, const char* bone_name) {
  if (bone_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  SkeletonSpringBoneModifier* modifier = springBoneModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  modifier->setEndBoneName(eastl::string(bone_name));
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_get_spring_bone_end_bone_name(
    BlunderObjectId id, int index, char* out_bone_name, int name_capacity) {
  if (out_bone_name == nullptr || name_capacity <= 0) {
    return BLUNDER_ENGINE_ERROR;
  }
  const SkeletonSpringBoneModifier* modifier = springBoneModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  copyStringToBuffer(modifier->getEndBoneName(), out_bone_name, name_capacity);
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_set_spring_bone_stiffness(BlunderObjectId id,
                                                       int index,
                                                       float stiffness) {
  SkeletonSpringBoneModifier* modifier = springBoneModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  modifier->setStiffness(stiffness);
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_get_spring_bone_stiffness(BlunderObjectId id,
                                                       int index,
                                                       float* out_stiffness) {
  if (out_stiffness == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const SkeletonSpringBoneModifier* modifier = springBoneModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_stiffness = modifier->getStiffness();
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_set_spring_bone_drag(BlunderObjectId id, int index,
                                                  float drag) {
  SkeletonSpringBoneModifier* modifier = springBoneModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  modifier->setDrag(drag);
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_get_spring_bone_drag(BlunderObjectId id, int index,
                                                  float* out_drag) {
  if (out_drag == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const SkeletonSpringBoneModifier* modifier = springBoneModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_drag = modifier->getDrag();
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_set_spring_bone_gravity(BlunderObjectId id,
                                                     int index, float x, float y,
                                                     float z) {
  SkeletonSpringBoneModifier* modifier = springBoneModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  modifier->setGravity(Vec3(x, y, z));
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_get_spring_bone_gravity(BlunderObjectId id,
                                                     int index, float* out_x,
                                                     float* out_y, float* out_z) {
  if (out_x == nullptr || out_y == nullptr || out_z == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const SkeletonSpringBoneModifier* modifier = springBoneModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const Vec3& gravity = modifier->getGravity();
  *out_x = gravity.x;
  *out_y = gravity.y;
  *out_z = gravity.z;
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_set_spring_bone_end_length(BlunderObjectId id,
                                                        int index, float length) {
  SkeletonSpringBoneModifier* modifier = springBoneModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  modifier->setEndBoneLength(length);
  return BLUNDER_ENGINE_OK;
}

int blunder_skeleton_modifier_get_spring_bone_end_length(BlunderObjectId id,
                                                        int index,
                                                        float* out_length) {
  if (out_length == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const SkeletonSpringBoneModifier* modifier = springBoneModifierAt(id, index);
  if (modifier == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_length = modifier->getEndBoneLength();
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_player_get_method_key_count(BlunderObjectId id,
                                                  const char* clip_name,
                                                  int* out_count) {
  if (clip_name == nullptr || out_count == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationPlayer* player = animationPlayerForObject(id);
  if (player == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const AnimationClipData* clip =
      player->resolveClipForName(eastl::string(clip_name));
  if (clip == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_count = static_cast<int>(clip->method_keys.size());
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_player_get_method_key(BlunderObjectId id,
                                            const char* clip_name, int index,
                                            char* out_name, int name_capacity,
                                            float* out_time) {
  if (clip_name == nullptr || out_name == nullptr || name_capacity <= 0 ||
      out_time == nullptr || index < 0) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationPlayer* player = animationPlayerForObject(id);
  if (player == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  const AnimationClipData* clip =
      player->resolveClipForName(eastl::string(clip_name));
  if (clip == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  if (static_cast<size_t>(index) >= clip->method_keys.size()) {
    return BLUNDER_ENGINE_ERROR;
  }
  const AnimationMethodKey& key = clip->method_keys[static_cast<size_t>(index)];
  *out_time = key.time;
  out_name[0] = '\0';
  const size_t copy_len =
      static_cast<size_t>(name_capacity - 1) < key.name.size()
          ? static_cast<size_t>(name_capacity - 1)
          : key.name.size();
  std::memcpy(out_name, key.name.c_str(), copy_len);
  out_name[copy_len] = '\0';
  return BLUNDER_ENGINE_OK;
}

BlunderSyncGroupId blunder_sync_group_create(void) {
  return animationSyncGroupService().create();
}

int blunder_sync_group_destroy(BlunderSyncGroupId id) {
  return animationSyncGroupService().destroy(id) ? BLUNDER_ENGINE_OK
                                                   : BLUNDER_ENGINE_ERROR;
}

int blunder_sync_group_join(BlunderSyncGroupId id,
                            BlunderObjectId player_object_id) {
  AnimationPlayer* player = animationPlayerForObject(player_object_id);
  if (player == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return animationSyncGroupService().join(id, player) ? BLUNDER_ENGINE_OK
                                                      : BLUNDER_ENGINE_ERROR;
}

int blunder_sync_group_leave(BlunderSyncGroupId id,
                             BlunderObjectId player_object_id) {
  AnimationPlayer* player = animationPlayerForObject(player_object_id);
  if (player == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return animationSyncGroupService().leave(id, player) ? BLUNDER_ENGINE_OK
                                                       : BLUNDER_ENGINE_ERROR;
}

int blunder_sync_group_fire(BlunderSyncGroupId id,
                            const BlunderSyncGroupFireInstruction* instructions,
                            int instruction_count) {
  if (instruction_count < 0 || (instruction_count > 0 && instructions == nullptr)) {
    return BLUNDER_ENGINE_ERROR;
  }

  eastl::vector<SyncGroupFireInstruction> native_instructions;
  native_instructions.reserve(static_cast<size_t>(instruction_count));

  for (int i = 0; i < instruction_count; ++i) {
    const BlunderSyncGroupFireInstruction& src = instructions[i];
    if (src.clip_name == nullptr) {
      return BLUNDER_ENGINE_ERROR;
    }

    AnimationPlayer* player = animationPlayerForObject(src.player_object_id);
    if (player == nullptr) {
      return BLUNDER_ENGINE_ERROR;
    }

    SyncGroupFireInstruction instruction;
    instruction.player = player;
    instruction.clip_name = eastl::string(src.clip_name);
    if (src.has_seek != 0) {
      instruction.seek_seconds = src.seek_seconds;
      instruction.has_seek = true;
    }
    native_instructions.push_back(instruction);
  }

  return animationSyncGroupService().fire(id, native_instructions)
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_sync_group_fire_same_name(BlunderSyncGroupId id,
                                      const char* clip_name) {
  if (clip_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return animationSyncGroupService().fireSameName(id, eastl::string(clip_name))
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_sync_group_fire_same_name_seek(BlunderSyncGroupId id,
                                           const char* clip_name,
                                           float seek_seconds) {
  if (clip_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return animationSyncGroupService()
             .fireSameName(id, eastl::string(clip_name), seek_seconds)
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_cine_enter(int suppress_gameplay_input) {
  return cineSegmentService().enter(suppress_gameplay_input != 0)
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_cine_end(void) {
  return cineSegmentService().end() ? BLUNDER_ENGINE_OK : BLUNDER_ENGINE_ERROR;
}

int blunder_cine_is_in_cine(int* out_value) {
  if (out_value == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_value = cineSegmentService().isInCine() ? 1 : 0;
  return BLUNDER_ENGINE_OK;
}

int blunder_cine_is_gameplay_input_suppressed(int* out_value) {
  if (out_value == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_value = cineSegmentService().isGameplayInputSuppressed() ? 1 : 0;
  return BLUNDER_ENGINE_OK;
}

int blunder_log(int severity, const char* text, const char* stack) {
  if (text == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  // Playtest title readings and note. Kept out of the console ring so they do
  // not bury gameplay logs.
  if (std::strncmp(text, "PN ", 3) == 0) {
    setPlaytestReadings(text + 3);
    return BLUNDER_ENGINE_OK;
  }
  if (std::strncmp(text, "PT ", 3) == 0) {
    setPlaytestNote(text + 3);
    return BLUNDER_ENGINE_OK;
  }
  ConsoleSeverity console_sev = ConsoleSeverity::Log;
  switch (severity) {
    case BLUNDER_LOG_SEVERITY_LOG:
      console_sev = ConsoleSeverity::Log;
      break;
    case BLUNDER_LOG_SEVERITY_WARNING:
      console_sev = ConsoleSeverity::Warning;
      break;
    case BLUNDER_LOG_SEVERITY_ERROR:
      console_sev = ConsoleSeverity::Error;
      break;
    default:
      return BLUNDER_ENGINE_ERROR;
  }
  ConsoleRing::instance().append(console_sev, consoleOriginForHost(), text,
                                 stack != nullptr ? stack : "");
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_set_time_seek_request(BlunderObjectId id,
                                                 float seconds) {
  AnimationTree* tree = ensureAnimationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  tree->setTimeSeekRequest(seconds);
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_get_time_seek_request(BlunderObjectId id,
                                                 float* out_seconds) {
  if (out_seconds == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = ensureAnimationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_seconds = tree->getTimeSeekRequest();
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_set_time_seek_explicit_elapse(BlunderObjectId id,
                                                         int enabled) {
  AnimationTree* tree = ensureAnimationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  tree->setTimeSeekExplicitElapse(enabled != 0);
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_get_time_seek_explicit_elapse(BlunderObjectId id,
                                                         int* out_enabled) {
  if (out_enabled == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = ensureAnimationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_enabled = tree->getTimeSeekExplicitElapse() ? 1 : 0;
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_set_blend2_clips(BlunderObjectId id,
                                            const char* node_name,
                                            const char* clip_a,
                                            const char* clip_b) {
  if (node_name == nullptr || clip_a == nullptr || clip_b == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = ensureAnimationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return tree->setBlend2Clips(eastl::string(node_name), eastl::string(clip_a),
                              eastl::string(clip_b))
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_animation_tree_set_blend2_amount(BlunderObjectId id,
                                             const char* node_name,
                                             float amount) {
  if (node_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = ensureAnimationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  tree->setBlend2Amount(eastl::string(node_name), amount);
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_get_blend2_amount(BlunderObjectId id,
                                             const char* node_name,
                                             float* out_amount) {
  if (node_name == nullptr || out_amount == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = ensureAnimationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_amount = tree->getBlend2Amount(eastl::string(node_name));
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_set_blend2_bone_filter_enabled(
    BlunderObjectId id, const char* node_name, int enabled) {
  if (node_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = ensureAnimationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  tree->setBlend2BoneFilterEnabled(eastl::string(node_name), enabled != 0);
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_add_blend2_bone_filter_bone(BlunderObjectId id,
                                                       const char* node_name,
                                                       const char* bone) {
  if (node_name == nullptr || bone == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = ensureAnimationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return tree->addBlend2BoneFilterBone(eastl::string(node_name),
                                       eastl::string(bone))
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_animation_tree_clear_blend2_bone_filter(BlunderObjectId id,
                                                    const char* node_name) {
  if (node_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = ensureAnimationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  tree->clearBlend2BoneFilter(eastl::string(node_name));
  return BLUNDER_ENGINE_OK;
}

int blunder_animation_tree_add_blend_space_point(BlunderObjectId id,
                                                 const char* node_name,
                                                 const char* clip_name,
                                                 float scalar) {
  if (node_name == nullptr || clip_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = ensureAnimationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return tree->addBlendSpacePoint(eastl::string(node_name),
                                  eastl::string(clip_name), scalar)
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_animation_tree_add_blend_space_2d_point(BlunderObjectId id,
                                                    const char* node_name,
                                                    const char* clip_name,
                                                    float x, float y) {
  if (node_name == nullptr || clip_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = ensureAnimationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return tree->addBlendSpace2DPoint(eastl::string(node_name),
                                    eastl::string(clip_name), x, y)
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_animation_tree_set_state_clip(BlunderObjectId id,
                                          const char* state_name,
                                          const char* clip_name) {
  if (state_name == nullptr || clip_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = ensureAnimationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return tree->setStateClip(eastl::string(state_name), eastl::string(clip_name))
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_animation_tree_set_state_blend_space(BlunderObjectId id,
                                                 const char* state_name,
                                                 const char* node_name) {
  if (state_name == nullptr || node_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = ensureAnimationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return tree->setStateBlendSpace(eastl::string(state_name),
                                  eastl::string(node_name))
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_animation_tree_set_state_blend_space_2d(BlunderObjectId id,
                                                    const char* state_name,
                                                    const char* node_name) {
  if (state_name == nullptr || node_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = ensureAnimationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return tree->setStateBlendSpace2D(eastl::string(state_name),
                                    eastl::string(node_name))
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_animation_tree_set_state_blend2(BlunderObjectId id,
                                            const char* state_name,
                                            const char* node_name) {
  if (state_name == nullptr || node_name == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  AnimationTree* tree = ensureAnimationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return tree->setStateBlend2(eastl::string(state_name), eastl::string(node_name))
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_animation_tree_get_current_state(BlunderObjectId id, char* out_name,
                                             int name_capacity) {
  AnimationTree* tree = ensureAnimationTreeForObject(id);
  if (tree == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  return copyAbiString(tree->getCurrentStateName(), out_name, name_capacity)
             ? BLUNDER_ENGINE_OK
             : BLUNDER_ENGINE_ERROR;
}

int blunder_skeleton_modifier_add(BlunderObjectId id, const char* type_name,
                                  int* out_index) {
  if (type_name == nullptr || out_index == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  Object* object = ObjectDB::get(static_cast<ObjectId>(id));
  if (object == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  eastl::unique_ptr<SkeletonModifier> created =
      SkeletonModifierCatalog::construct(type_name);
  if (created == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  if (object->addSkeletonModifier(eastl::move(created)) == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }
  *out_index = static_cast<int>(object->getSkeletonModifierCount()) - 1;
  return BLUNDER_ENGINE_OK;
}

namespace {
struct NativeAbiFillerRegistrar {
  NativeAbiFillerRegistrar() {
    Blunder::setProcessNativeAbiFiller(&blunder_native_abi_fill_from_process);
  }
  ~NativeAbiFillerRegistrar() {
    Blunder::clearProcessNativeAbiFiller(&blunder_native_abi_fill_from_process);
  }
};
const NativeAbiFillerRegistrar g_native_abi_filler_registrar{};
}  // namespace

void blunder_native_abi_fill_from_process(BlunderNativeAbi* out) {
  if (out == nullptr) {
    return;
  }
  out->engine_abi_version = &blunder_engine_abi_version;
  out->object_create = &blunder_object_create;
  out->object_destroy = &blunder_object_destroy;
  out->object_is_valid = &blunder_object_is_valid;
  out->object_set_bool_property = &blunder_object_set_bool_property;
  out->object_get_bool_property = &blunder_object_get_bool_property;
  out->object_add_behaviour = &blunder_object_add_behaviour;
  out->object_remove_behaviour = &blunder_object_remove_behaviour;
  out->object_behaviour_count = &blunder_object_behaviour_count;
  out->object_behaviour_id_at = &blunder_object_behaviour_id_at;
  out->object_set_behaviour_peer = &blunder_object_set_behaviour_peer;
  out->object_get_behaviour_peer = &blunder_object_get_behaviour_peer;
  out->object_set_vec3_property = &blunder_object_set_vec3_property;
  out->object_get_vec3_property = &blunder_object_get_vec3_property;
  out->object_set_quat_property = &blunder_object_set_quat_property;
  out->object_get_quat_property = &blunder_object_get_quat_property;
  out->lifecycle_set_tick_hook = &blunder_lifecycle_set_tick_hook;
  out->lifecycle_set_ready_hook = &blunder_lifecycle_set_ready_hook;
  out->lifecycle_clear_hooks = &blunder_lifecycle_clear_hooks;
  out->gameplay_input_get_move = &blunder_gameplay_input_get_move;
  out->gameplay_input_was_jump_pressed =
      &blunder_gameplay_input_was_jump_pressed;
  out->message_register = &blunder_message_register;
  out->message_send = &blunder_message_send;
  out->message_set_hook = &blunder_message_set_hook;
  out->message_clear_hook = &blunder_message_clear_hook;
  out->animation_player_play = &blunder_animation_player_play;
  out->animation_player_play_with_fade = &blunder_animation_player_play_with_fade;
  out->animation_player_stop = &blunder_animation_player_stop;
  out->animation_player_set_slot = &blunder_animation_player_set_slot;
  out->animation_player_get_slot = &blunder_animation_player_get_slot;
  out->animation_player_set_blend_weight =
      &blunder_animation_player_set_blend_weight;
  out->animation_player_get_blend_weight =
      &blunder_animation_player_get_blend_weight;
  out->animation_player_set_time_scale = &blunder_animation_player_set_time_scale;
  out->animation_player_get_time_scale = &blunder_animation_player_get_time_scale;
  out->animation_player_set_loop = &blunder_animation_player_set_loop;
  out->animation_player_get_playback_position =
      &blunder_animation_player_get_playback_position;
  out->animation_player_get_clip_length =
      &blunder_animation_player_get_clip_length;
  out->animation_player_add_pose_applied_listener =
      &blunder_animation_player_add_pose_applied_listener;
  out->animation_player_clear_pose_applied_listeners =
      &blunder_animation_player_clear_pose_applied_listeners;
  out->animation_tree_set_active = &blunder_animation_tree_set_active;
  out->animation_tree_get_active = &blunder_animation_tree_get_active;
  out->animation_tree_travel = &blunder_animation_tree_travel;
  out->animation_tree_start = &blunder_animation_tree_start;
  out->animation_tree_set_blend_space_scalar =
      &blunder_animation_tree_set_blend_space_scalar;
  out->animation_tree_get_blend_space_scalar =
      &blunder_animation_tree_get_blend_space_scalar;
  out->animation_tree_request_one_shot = &blunder_animation_tree_request_one_shot;
  out->animation_tree_set_add2_weight = &blunder_animation_tree_set_add2_weight;
  out->animation_tree_get_add2_weight = &blunder_animation_tree_get_add2_weight;
  out->animation_tree_set_blend_space_2d_param =
      &blunder_animation_tree_set_blend_space_2d_param;
  out->animation_tree_get_blend_space_2d_param =
      &blunder_animation_tree_get_blend_space_2d_param;
  out->animation_tree_set_asset_guid = &blunder_animation_tree_set_asset_guid;
  out->animation_tree_get_asset_guid = &blunder_animation_tree_get_asset_guid;
  out->animation_tree_set_tree_param_bool =
      &blunder_animation_tree_set_tree_param_bool;
  out->animation_tree_get_tree_param_bool =
      &blunder_animation_tree_get_tree_param_bool;
  out->animation_tree_set_tree_param_float =
      &blunder_animation_tree_set_tree_param_float;
  out->animation_tree_get_tree_param_float =
      &blunder_animation_tree_get_tree_param_float;
  out->skeleton_modifier_count = &blunder_skeleton_modifier_count;
  out->skeleton_modifier_set_enabled = &blunder_skeleton_modifier_set_enabled;
  out->skeleton_modifier_get_enabled = &blunder_skeleton_modifier_get_enabled;
  out->skeleton_modifier_move = &blunder_skeleton_modifier_move;
  out->skeleton_modifier_set_paper_mouth_open_amount =
      &blunder_skeleton_modifier_set_paper_mouth_open_amount;
  out->skeleton_modifier_get_paper_mouth_open_amount =
      &blunder_skeleton_modifier_get_paper_mouth_open_amount;
  out->skeleton_modifier_set_paper_mouth_bone_name =
      &blunder_skeleton_modifier_set_paper_mouth_bone_name;
  out->skeleton_modifier_get_paper_mouth_bone_name =
      &blunder_skeleton_modifier_get_paper_mouth_bone_name;
  out->skeleton_modifier_set_attach_bone_name =
      &blunder_skeleton_modifier_set_attach_bone_name;
  out->skeleton_modifier_get_attach_bone_name =
      &blunder_skeleton_modifier_get_attach_bone_name;
  out->skeleton_modifier_set_attach_child_object_id =
      &blunder_skeleton_modifier_set_attach_child_object_id;
  out->skeleton_modifier_get_attach_child_object_id =
      &blunder_skeleton_modifier_get_attach_child_object_id;
  out->skeleton_modifier_set_look_at_target =
      &blunder_skeleton_modifier_set_look_at_target;
  out->skeleton_modifier_get_look_at_target =
      &blunder_skeleton_modifier_get_look_at_target;
  out->skeleton_modifier_set_look_at_bone_name =
      &blunder_skeleton_modifier_set_look_at_bone_name;
  out->skeleton_modifier_get_look_at_bone_name =
      &blunder_skeleton_modifier_get_look_at_bone_name;
  out->animation_player_get_method_key_count =
      &blunder_animation_player_get_method_key_count;
  out->animation_player_get_method_key =
      &blunder_animation_player_get_method_key;
  out->sync_group_create = &blunder_sync_group_create;
  out->sync_group_destroy = &blunder_sync_group_destroy;
  out->sync_group_join = &blunder_sync_group_join;
  out->sync_group_leave = &blunder_sync_group_leave;
  out->sync_group_fire = &blunder_sync_group_fire;
  out->sync_group_fire_same_name = &blunder_sync_group_fire_same_name;
  out->sync_group_fire_same_name_seek = &blunder_sync_group_fire_same_name_seek;
  out->cine_enter = &blunder_cine_enter;
  out->cine_end = &blunder_cine_end;
  out->cine_is_in_cine = &blunder_cine_is_in_cine;
  out->cine_is_gameplay_input_suppressed =
      &blunder_cine_is_gameplay_input_suppressed;
  out->log = &blunder_log;
  out->animation_tree_play = &blunder_animation_tree_play;
  out->physics_raycast = &blunder_physics_raycast;
  out->physics_shapecast = &blunder_physics_shapecast;
  out->object_add_group = &blunder_object_add_group;
  out->object_remove_group = &blunder_object_remove_group;
  out->object_is_in_group = &blunder_object_is_in_group;
  out->object_group_count = &blunder_object_group_count;
  out->object_group_at = &blunder_object_group_at;
  out->find_objects_in_group = &blunder_find_objects_in_group;
  out->object_has_character_controller = &blunder_object_has_character_controller;
  out->character_controller_move_and_slide =
      &blunder_character_controller_move_and_slide;
  out->character_controller_set_velocity =
      &blunder_character_controller_set_velocity;
  out->character_controller_get_velocity =
      &blunder_character_controller_get_velocity;
  out->character_controller_is_on_floor =
      &blunder_character_controller_is_on_floor;
  out->character_controller_is_on_wall = &blunder_character_controller_is_on_wall;
  out->character_controller_is_on_ceiling =
      &blunder_character_controller_is_on_ceiling;
  out->scene_find_object = &blunder_scene_find_object;
  out->object_get_name = &blunder_object_get_name;
  out->object_get_parent = &blunder_object_get_parent;
  out->object_child_count = &blunder_object_child_count;
  out->object_child_at = &blunder_object_child_at;
  out->object_get_world_position = &blunder_object_get_world_position;
  out->debug_draw_line = &blunder_debug_draw_line;
  out->debug_draw_ray = &blunder_debug_draw_ray;
  out->debug_draw_arrow = &blunder_debug_draw_arrow;
  out->debug_draw_wire_box = &blunder_debug_draw_wire_box;
  out->debug_draw_wire_sphere = &blunder_debug_draw_wire_sphere;
  out->debug_draw_wire_capsule = &blunder_debug_draw_wire_capsule;
  out->debug_draw_cross = &blunder_debug_draw_cross;
  out->debug_draw_set_ingame_enabled = &blunder_debug_draw_set_ingame_enabled;
  out->debug_draw_get_ingame_enabled = &blunder_debug_draw_get_ingame_enabled;
  out->skeleton_modifier_set_spring_bone_root_bone_name =
      &blunder_skeleton_modifier_set_spring_bone_root_bone_name;
  out->skeleton_modifier_get_spring_bone_root_bone_name =
      &blunder_skeleton_modifier_get_spring_bone_root_bone_name;
  out->skeleton_modifier_set_spring_bone_end_bone_name =
      &blunder_skeleton_modifier_set_spring_bone_end_bone_name;
  out->skeleton_modifier_get_spring_bone_end_bone_name =
      &blunder_skeleton_modifier_get_spring_bone_end_bone_name;
  out->skeleton_modifier_set_spring_bone_stiffness =
      &blunder_skeleton_modifier_set_spring_bone_stiffness;
  out->skeleton_modifier_get_spring_bone_stiffness =
      &blunder_skeleton_modifier_get_spring_bone_stiffness;
  out->skeleton_modifier_set_spring_bone_drag =
      &blunder_skeleton_modifier_set_spring_bone_drag;
  out->skeleton_modifier_get_spring_bone_drag =
      &blunder_skeleton_modifier_get_spring_bone_drag;
  out->skeleton_modifier_set_spring_bone_gravity =
      &blunder_skeleton_modifier_set_spring_bone_gravity;
  out->skeleton_modifier_get_spring_bone_gravity =
      &blunder_skeleton_modifier_get_spring_bone_gravity;
  out->skeleton_modifier_set_spring_bone_end_length =
      &blunder_skeleton_modifier_set_spring_bone_end_length;
  out->skeleton_modifier_get_spring_bone_end_length =
      &blunder_skeleton_modifier_get_spring_bone_end_length;
  out->object_set_world_position = &blunder_object_set_world_position;
  out->camera_set_view = &blunder_camera_set_view;
  out->line3d_set = &blunder_line3d_set;
  out->scene_create_object = &blunder_scene_create_object;
  out->label3d_show = &blunder_label3d_show;
  out->character_controller_move_displacement =
      &blunder_character_controller_move_displacement;
  out->game_shell_get_state = &blunder_game_shell_get_state;
  out->game_shell_command = &blunder_game_shell_command;
  out->animation_tree_set_time_seek_request =
      &blunder_animation_tree_set_time_seek_request;
  out->animation_tree_get_time_seek_request =
      &blunder_animation_tree_get_time_seek_request;
  out->animation_tree_set_time_seek_explicit_elapse =
      &blunder_animation_tree_set_time_seek_explicit_elapse;
  out->animation_tree_get_time_seek_explicit_elapse =
      &blunder_animation_tree_get_time_seek_explicit_elapse;
  out->animation_tree_set_blend2_clips = &blunder_animation_tree_set_blend2_clips;
  out->animation_tree_set_blend2_amount =
      &blunder_animation_tree_set_blend2_amount;
  out->animation_tree_get_blend2_amount =
      &blunder_animation_tree_get_blend2_amount;
  out->animation_tree_set_blend2_bone_filter_enabled =
      &blunder_animation_tree_set_blend2_bone_filter_enabled;
  out->animation_tree_add_blend2_bone_filter_bone =
      &blunder_animation_tree_add_blend2_bone_filter_bone;
  out->animation_tree_clear_blend2_bone_filter =
      &blunder_animation_tree_clear_blend2_bone_filter;
  out->animation_tree_add_blend_space_point =
      &blunder_animation_tree_add_blend_space_point;
  out->animation_tree_add_blend_space_2d_point =
      &blunder_animation_tree_add_blend_space_2d_point;
  out->animation_tree_set_state_clip = &blunder_animation_tree_set_state_clip;
  out->animation_tree_set_state_blend_space =
      &blunder_animation_tree_set_state_blend_space;
  out->animation_tree_set_state_blend_space_2d =
      &blunder_animation_tree_set_state_blend_space_2d;
  out->animation_tree_set_state_blend2 = &blunder_animation_tree_set_state_blend2;
  out->animation_tree_get_current_state =
      &blunder_animation_tree_get_current_state;
  out->skeleton_modifier_add = &blunder_skeleton_modifier_add;
  out->walk_submit = &blunder_walk_submit;
  out->line3d_path_length = &blunder_line3d_path_length;
  out->audio_set_bus_volumes = &blunder_audio_set_bus_volumes;
  out->audio_get_bus_volumes = &blunder_audio_get_bus_volumes;
  out->audio_get_dogwalk_stats = &blunder_audio_get_dogwalk_stats;
  out->particles_get_stats = &blunder_particles_get_stats;
  out->world_content_get_item_state = &blunder_world_content_get_item_state;
  out->world_content_set_item_state = &blunder_world_content_set_item_state;
  out->world_content_get_gate_opened = &blunder_world_content_get_gate_opened;
  out->world_content_set_gate_opened = &blunder_world_content_set_gate_opened;
  out->world_content_show_label = &blunder_world_content_show_label;
  out->game_shell_show_subtitle = &blunder_game_shell_show_subtitle;
  out->localization_tr = &blunder_localization_tr;
  out->flow_set_hook = &blunder_flow_set_hook;
  out->shell_active = &blunder_shell_active;
  out->shell_get_screen = &blunder_shell_get_screen;
  out->shell_set_screen = &blunder_shell_set_screen;
  out->shell_set_fade = &blunder_shell_set_fade;
  out->shell_set_body = &blunder_shell_set_body;
  out->shell_set_hold = &blunder_shell_set_hold;
  out->shell_set_ending = &blunder_shell_set_ending;
  out->shell_set_subtitle = &blunder_shell_set_subtitle;
  out->shell_take_command = &blunder_shell_take_command;
  out->shell_set_quit_label = &blunder_shell_set_quit_label;
  out->shell_prefs_line = &blunder_shell_prefs_line;
  out->shell_quit = &blunder_shell_quit;
  out->play_set_paused = &blunder_play_set_paused;
  out->audio_play = &blunder_audio_play;
  out->shell_set_flag = &blunder_shell_set_flag;
  out->shell_query = &blunder_shell_query;
  out->gameplay_input_get_mouse_delta = &blunder_gameplay_input_get_mouse_delta;
  out->gameplay_input_get_pan = &blunder_gameplay_input_get_pan;
  out->gameplay_input_get_pad = &blunder_gameplay_input_get_pad;
  out->gameplay_input_set_locomotion = &blunder_gameplay_input_set_locomotion;
  out->camera_get_view = &blunder_camera_get_view;
  out->camera_get_follow = &blunder_camera_get_follow;
  out->leash_get_config = &blunder_leash_get_config;
  out->gameplay_input_get_frame_id = &blunder_gameplay_input_get_frame_id;
  out->gameplay_input_get_settings = &blunder_gameplay_input_get_settings;
  out->object_get_bone_world_transform =
      &blunder_object_get_bone_world_transform;
  out->camera_cycle_debug_override = &blunder_camera_cycle_debug_override;
  out->camera_get_debug_override = &blunder_camera_get_debug_override;
  out->shell_play_video = &blunder_shell_play_video;
  out->shell_stop_video = &blunder_shell_stop_video;
  out->shell_set_world_prompt = &blunder_shell_set_world_prompt;
  out->object_get_bone_world_rest_transform =
      &blunder_object_get_bone_world_rest_transform;
  out->gameplay_input_is_key_down = &blunder_gameplay_input_is_key_down;
  out->shell_save_directory = &blunder_shell_save_directory;
  out->gpu_particle_configure = &blunder_gpu_particle_configure;
  out->gpu_particle_set_emitting = &blunder_gpu_particle_set_emitting;
  out->gpu_particle_set_collision_box = &blunder_gpu_particle_set_collision_box;
  out->multimesh_configure = &blunder_multimesh_configure;
  out->multimesh_stamp = &blunder_multimesh_stamp;
  out->shell_peek_requests = &blunder_shell_peek_requests;
  out->shell_ack_request = &blunder_shell_ack_request;
  out->shell_request_action = &blunder_shell_request_action;
  out->hud_is_dynamic = &blunder_hud_is_dynamic;
  out->hud_set_bool = &blunder_hud_set_bool;
  out->hud_get_bool = &blunder_hud_get_bool;
  out->hud_set_int = &blunder_hud_set_int;
  out->hud_get_int = &blunder_hud_get_int;
  out->hud_set_float = &blunder_hud_set_float;
  out->hud_get_float = &blunder_hud_get_float;
  out->hud_set_string = &blunder_hud_set_string;
  out->hud_get_string = &blunder_hud_get_string;
  out->hud_set_image = &blunder_hud_set_image;
  out->hud_poll_callback = &blunder_hud_poll_callback;
  out->lifecycle_set_destroy_hook = &blunder_lifecycle_set_destroy_hook;
}

int blunder_native_abi_fill_from_module(BlunderNativeAbi* out, void* module) {
  if (out == nullptr || module == nullptr) {
    return BLUNDER_ENGINE_ERROR;
  }

#if defined(_WIN32) || defined(_WIN64)
  auto load = [module](const char* name) -> void* {
    return reinterpret_cast<void*>(
        ::GetProcAddress(static_cast<HMODULE>(module), name));
  };
#else
  auto load = [module](const char* name) -> void* {
    return ::dlsym(module, name);
  };
#endif

#define BLUNDER_NATIVE_ABI_LOAD(field, symbol)                          \
  do {                                                                  \
    out->field = reinterpret_cast<decltype(out->field)>(load(symbol)); \
    if (out->field == nullptr) {                                        \
      return BLUNDER_ENGINE_ERROR;                                      \
    }                                                                   \
  } while (0)

  BLUNDER_NATIVE_ABI_LOAD(engine_abi_version, "blunder_engine_abi_version");
  BLUNDER_NATIVE_ABI_LOAD(object_create, "blunder_object_create");
  BLUNDER_NATIVE_ABI_LOAD(object_destroy, "blunder_object_destroy");
  BLUNDER_NATIVE_ABI_LOAD(object_is_valid, "blunder_object_is_valid");
  BLUNDER_NATIVE_ABI_LOAD(object_set_bool_property,
                          "blunder_object_set_bool_property");
  BLUNDER_NATIVE_ABI_LOAD(object_get_bool_property,
                          "blunder_object_get_bool_property");
  BLUNDER_NATIVE_ABI_LOAD(object_add_behaviour, "blunder_object_add_behaviour");
  BLUNDER_NATIVE_ABI_LOAD(object_remove_behaviour,
                          "blunder_object_remove_behaviour");
  BLUNDER_NATIVE_ABI_LOAD(object_behaviour_count,
                          "blunder_object_behaviour_count");
  BLUNDER_NATIVE_ABI_LOAD(object_behaviour_id_at,
                          "blunder_object_behaviour_id_at");
  BLUNDER_NATIVE_ABI_LOAD(object_set_behaviour_peer,
                          "blunder_object_set_behaviour_peer");
  BLUNDER_NATIVE_ABI_LOAD(object_get_behaviour_peer,
                          "blunder_object_get_behaviour_peer");
  BLUNDER_NATIVE_ABI_LOAD(object_set_vec3_property,
                          "blunder_object_set_vec3_property");
  BLUNDER_NATIVE_ABI_LOAD(object_get_vec3_property,
                          "blunder_object_get_vec3_property");
  BLUNDER_NATIVE_ABI_LOAD(object_set_quat_property,
                          "blunder_object_set_quat_property");
  BLUNDER_NATIVE_ABI_LOAD(object_get_quat_property,
                          "blunder_object_get_quat_property");
  BLUNDER_NATIVE_ABI_LOAD(lifecycle_set_tick_hook,
                          "blunder_lifecycle_set_tick_hook");
  BLUNDER_NATIVE_ABI_LOAD(lifecycle_set_ready_hook,
                          "blunder_lifecycle_set_ready_hook");
  BLUNDER_NATIVE_ABI_LOAD(lifecycle_clear_hooks,
                          "blunder_lifecycle_clear_hooks");
  BLUNDER_NATIVE_ABI_LOAD(gameplay_input_get_move,
                          "blunder_gameplay_input_get_move");
  BLUNDER_NATIVE_ABI_LOAD(gameplay_input_was_jump_pressed,
                          "blunder_gameplay_input_was_jump_pressed");
  BLUNDER_NATIVE_ABI_LOAD(message_register, "blunder_message_register");
  BLUNDER_NATIVE_ABI_LOAD(message_send, "blunder_message_send");
  BLUNDER_NATIVE_ABI_LOAD(message_set_hook, "blunder_message_set_hook");
  BLUNDER_NATIVE_ABI_LOAD(message_clear_hook, "blunder_message_clear_hook");
  BLUNDER_NATIVE_ABI_LOAD(animation_player_play, "blunder_animation_player_play");
  BLUNDER_NATIVE_ABI_LOAD(animation_player_play_with_fade,
                          "blunder_animation_player_play_with_fade");
  BLUNDER_NATIVE_ABI_LOAD(animation_player_stop, "blunder_animation_player_stop");
  BLUNDER_NATIVE_ABI_LOAD(animation_player_set_slot,
                          "blunder_animation_player_set_slot");
  BLUNDER_NATIVE_ABI_LOAD(animation_player_get_slot,
                          "blunder_animation_player_get_slot");
  BLUNDER_NATIVE_ABI_LOAD(animation_player_set_blend_weight,
                          "blunder_animation_player_set_blend_weight");
  BLUNDER_NATIVE_ABI_LOAD(animation_player_get_blend_weight,
                          "blunder_animation_player_get_blend_weight");
  BLUNDER_NATIVE_ABI_LOAD(animation_player_set_time_scale,
                          "blunder_animation_player_set_time_scale");
  BLUNDER_NATIVE_ABI_LOAD(animation_player_get_time_scale,
                          "blunder_animation_player_get_time_scale");
  BLUNDER_NATIVE_ABI_LOAD(animation_player_set_loop,
                          "blunder_animation_player_set_loop");
  BLUNDER_NATIVE_ABI_LOAD(animation_player_get_playback_position,
                          "blunder_animation_player_get_playback_position");
  BLUNDER_NATIVE_ABI_LOAD(animation_player_get_clip_length,
                          "blunder_animation_player_get_clip_length");
  BLUNDER_NATIVE_ABI_LOAD(animation_player_add_pose_applied_listener,
                          "blunder_animation_player_add_pose_applied_listener");
  BLUNDER_NATIVE_ABI_LOAD(animation_player_clear_pose_applied_listeners,
                          "blunder_animation_player_clear_pose_applied_listeners");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_set_active,
                          "blunder_animation_tree_set_active");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_get_active,
                          "blunder_animation_tree_get_active");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_travel, "blunder_animation_tree_travel");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_start, "blunder_animation_tree_start");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_set_blend_space_scalar,
                          "blunder_animation_tree_set_blend_space_scalar");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_get_blend_space_scalar,
                          "blunder_animation_tree_get_blend_space_scalar");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_request_one_shot,
                          "blunder_animation_tree_request_one_shot");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_set_add2_weight,
                          "blunder_animation_tree_set_add2_weight");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_get_add2_weight,
                          "blunder_animation_tree_get_add2_weight");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_set_blend_space_2d_param,
                          "blunder_animation_tree_set_blend_space_2d_param");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_get_blend_space_2d_param,
                          "blunder_animation_tree_get_blend_space_2d_param");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_set_asset_guid,
                          "blunder_animation_tree_set_asset_guid");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_get_asset_guid,
                          "blunder_animation_tree_get_asset_guid");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_set_tree_param_bool,
                          "blunder_animation_tree_set_tree_param_bool");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_get_tree_param_bool,
                          "blunder_animation_tree_get_tree_param_bool");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_set_tree_param_float,
                          "blunder_animation_tree_set_tree_param_float");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_get_tree_param_float,
                          "blunder_animation_tree_get_tree_param_float");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_count,
                          "blunder_skeleton_modifier_count");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_set_enabled,
                          "blunder_skeleton_modifier_set_enabled");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_get_enabled,
                          "blunder_skeleton_modifier_get_enabled");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_move,
                          "blunder_skeleton_modifier_move");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_set_paper_mouth_open_amount,
                          "blunder_skeleton_modifier_set_paper_mouth_open_amount");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_get_paper_mouth_open_amount,
                          "blunder_skeleton_modifier_get_paper_mouth_open_amount");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_set_paper_mouth_bone_name,
                          "blunder_skeleton_modifier_set_paper_mouth_bone_name");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_get_paper_mouth_bone_name,
                          "blunder_skeleton_modifier_get_paper_mouth_bone_name");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_set_attach_bone_name,
                          "blunder_skeleton_modifier_set_attach_bone_name");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_get_attach_bone_name,
                          "blunder_skeleton_modifier_get_attach_bone_name");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_set_attach_child_object_id,
                          "blunder_skeleton_modifier_set_attach_child_object_id");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_get_attach_child_object_id,
                          "blunder_skeleton_modifier_get_attach_child_object_id");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_set_look_at_target,
                          "blunder_skeleton_modifier_set_look_at_target");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_get_look_at_target,
                          "blunder_skeleton_modifier_get_look_at_target");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_set_look_at_bone_name,
                          "blunder_skeleton_modifier_set_look_at_bone_name");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_get_look_at_bone_name,
                          "blunder_skeleton_modifier_get_look_at_bone_name");
  BLUNDER_NATIVE_ABI_LOAD(animation_player_get_method_key_count,
                          "blunder_animation_player_get_method_key_count");
  BLUNDER_NATIVE_ABI_LOAD(animation_player_get_method_key,
                          "blunder_animation_player_get_method_key");
  BLUNDER_NATIVE_ABI_LOAD(sync_group_create, "blunder_sync_group_create");
  BLUNDER_NATIVE_ABI_LOAD(sync_group_destroy, "blunder_sync_group_destroy");
  BLUNDER_NATIVE_ABI_LOAD(sync_group_join, "blunder_sync_group_join");
  BLUNDER_NATIVE_ABI_LOAD(sync_group_leave, "blunder_sync_group_leave");
  BLUNDER_NATIVE_ABI_LOAD(sync_group_fire, "blunder_sync_group_fire");
  BLUNDER_NATIVE_ABI_LOAD(sync_group_fire_same_name,
                          "blunder_sync_group_fire_same_name");
  BLUNDER_NATIVE_ABI_LOAD(sync_group_fire_same_name_seek,
                          "blunder_sync_group_fire_same_name_seek");
  BLUNDER_NATIVE_ABI_LOAD(cine_enter, "blunder_cine_enter");
  BLUNDER_NATIVE_ABI_LOAD(cine_end, "blunder_cine_end");
  BLUNDER_NATIVE_ABI_LOAD(cine_is_in_cine, "blunder_cine_is_in_cine");
  BLUNDER_NATIVE_ABI_LOAD(cine_is_gameplay_input_suppressed,
                          "blunder_cine_is_gameplay_input_suppressed");
  BLUNDER_NATIVE_ABI_LOAD(log, "blunder_log");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_play, "blunder_animation_tree_play");
  BLUNDER_NATIVE_ABI_LOAD(physics_raycast, "blunder_physics_raycast");
  BLUNDER_NATIVE_ABI_LOAD(physics_shapecast, "blunder_physics_shapecast");
  BLUNDER_NATIVE_ABI_LOAD(object_add_group, "blunder_object_add_group");
  BLUNDER_NATIVE_ABI_LOAD(object_remove_group, "blunder_object_remove_group");
  BLUNDER_NATIVE_ABI_LOAD(object_is_in_group, "blunder_object_is_in_group");
  BLUNDER_NATIVE_ABI_LOAD(object_group_count, "blunder_object_group_count");
  BLUNDER_NATIVE_ABI_LOAD(object_group_at, "blunder_object_group_at");
  BLUNDER_NATIVE_ABI_LOAD(find_objects_in_group, "blunder_find_objects_in_group");
  BLUNDER_NATIVE_ABI_LOAD(object_has_character_controller,
                          "blunder_object_has_character_controller");
  BLUNDER_NATIVE_ABI_LOAD(character_controller_move_and_slide,
                          "blunder_character_controller_move_and_slide");
  BLUNDER_NATIVE_ABI_LOAD(character_controller_set_velocity,
                          "blunder_character_controller_set_velocity");
  BLUNDER_NATIVE_ABI_LOAD(character_controller_get_velocity,
                          "blunder_character_controller_get_velocity");
  BLUNDER_NATIVE_ABI_LOAD(character_controller_is_on_floor,
                          "blunder_character_controller_is_on_floor");
  BLUNDER_NATIVE_ABI_LOAD(character_controller_is_on_wall,
                          "blunder_character_controller_is_on_wall");
  BLUNDER_NATIVE_ABI_LOAD(character_controller_is_on_ceiling,
                          "blunder_character_controller_is_on_ceiling");
  BLUNDER_NATIVE_ABI_LOAD(scene_find_object, "blunder_scene_find_object");
  BLUNDER_NATIVE_ABI_LOAD(object_get_name, "blunder_object_get_name");
  BLUNDER_NATIVE_ABI_LOAD(object_get_parent, "blunder_object_get_parent");
  BLUNDER_NATIVE_ABI_LOAD(object_child_count, "blunder_object_child_count");
  BLUNDER_NATIVE_ABI_LOAD(object_child_at, "blunder_object_child_at");
  BLUNDER_NATIVE_ABI_LOAD(object_get_world_position,
                          "blunder_object_get_world_position");
  BLUNDER_NATIVE_ABI_LOAD(debug_draw_line, "blunder_debug_draw_line");
  BLUNDER_NATIVE_ABI_LOAD(debug_draw_ray, "blunder_debug_draw_ray");
  BLUNDER_NATIVE_ABI_LOAD(debug_draw_arrow, "blunder_debug_draw_arrow");
  BLUNDER_NATIVE_ABI_LOAD(debug_draw_wire_box, "blunder_debug_draw_wire_box");
  BLUNDER_NATIVE_ABI_LOAD(debug_draw_wire_sphere,
                          "blunder_debug_draw_wire_sphere");
  BLUNDER_NATIVE_ABI_LOAD(debug_draw_wire_capsule,
                          "blunder_debug_draw_wire_capsule");
  BLUNDER_NATIVE_ABI_LOAD(debug_draw_cross, "blunder_debug_draw_cross");
  BLUNDER_NATIVE_ABI_LOAD(debug_draw_set_ingame_enabled,
                          "blunder_debug_draw_set_ingame_enabled");
  BLUNDER_NATIVE_ABI_LOAD(debug_draw_get_ingame_enabled,
                          "blunder_debug_draw_get_ingame_enabled");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_set_spring_bone_root_bone_name,
                          "blunder_skeleton_modifier_set_spring_bone_root_bone_name");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_get_spring_bone_root_bone_name,
                          "blunder_skeleton_modifier_get_spring_bone_root_bone_name");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_set_spring_bone_end_bone_name,
                          "blunder_skeleton_modifier_set_spring_bone_end_bone_name");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_get_spring_bone_end_bone_name,
                          "blunder_skeleton_modifier_get_spring_bone_end_bone_name");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_set_spring_bone_stiffness,
                          "blunder_skeleton_modifier_set_spring_bone_stiffness");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_get_spring_bone_stiffness,
                          "blunder_skeleton_modifier_get_spring_bone_stiffness");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_set_spring_bone_drag,
                          "blunder_skeleton_modifier_set_spring_bone_drag");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_get_spring_bone_drag,
                          "blunder_skeleton_modifier_get_spring_bone_drag");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_set_spring_bone_gravity,
                          "blunder_skeleton_modifier_set_spring_bone_gravity");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_get_spring_bone_gravity,
                          "blunder_skeleton_modifier_get_spring_bone_gravity");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_set_spring_bone_end_length,
                          "blunder_skeleton_modifier_set_spring_bone_end_length");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_get_spring_bone_end_length,
                          "blunder_skeleton_modifier_get_spring_bone_end_length");
  BLUNDER_NATIVE_ABI_LOAD(object_set_world_position,
                          "blunder_object_set_world_position");
  BLUNDER_NATIVE_ABI_LOAD(camera_set_view, "blunder_camera_set_view");
  BLUNDER_NATIVE_ABI_LOAD(line3d_set, "blunder_line3d_set");
  BLUNDER_NATIVE_ABI_LOAD(scene_create_object, "blunder_scene_create_object");
  BLUNDER_NATIVE_ABI_LOAD(label3d_show, "blunder_label3d_show");
  BLUNDER_NATIVE_ABI_LOAD(character_controller_move_displacement,
                          "blunder_character_controller_move_displacement");
  BLUNDER_NATIVE_ABI_LOAD(game_shell_get_state, "blunder_game_shell_get_state");
  BLUNDER_NATIVE_ABI_LOAD(game_shell_command, "blunder_game_shell_command");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_set_time_seek_request,
                          "blunder_animation_tree_set_time_seek_request");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_get_time_seek_request,
                          "blunder_animation_tree_get_time_seek_request");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_set_time_seek_explicit_elapse,
                          "blunder_animation_tree_set_time_seek_explicit_elapse");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_get_time_seek_explicit_elapse,
                          "blunder_animation_tree_get_time_seek_explicit_elapse");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_set_blend2_clips,
                          "blunder_animation_tree_set_blend2_clips");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_set_blend2_amount,
                          "blunder_animation_tree_set_blend2_amount");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_get_blend2_amount,
                          "blunder_animation_tree_get_blend2_amount");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_set_blend2_bone_filter_enabled,
                          "blunder_animation_tree_set_blend2_bone_filter_enabled");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_add_blend2_bone_filter_bone,
                          "blunder_animation_tree_add_blend2_bone_filter_bone");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_clear_blend2_bone_filter,
                          "blunder_animation_tree_clear_blend2_bone_filter");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_add_blend_space_point,
                          "blunder_animation_tree_add_blend_space_point");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_add_blend_space_2d_point,
                          "blunder_animation_tree_add_blend_space_2d_point");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_set_state_clip,
                          "blunder_animation_tree_set_state_clip");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_set_state_blend_space,
                          "blunder_animation_tree_set_state_blend_space");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_set_state_blend_space_2d,
                          "blunder_animation_tree_set_state_blend_space_2d");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_set_state_blend2,
                          "blunder_animation_tree_set_state_blend2");
  BLUNDER_NATIVE_ABI_LOAD(animation_tree_get_current_state,
                          "blunder_animation_tree_get_current_state");
  BLUNDER_NATIVE_ABI_LOAD(skeleton_modifier_add, "blunder_skeleton_modifier_add");
  BLUNDER_NATIVE_ABI_LOAD(walk_submit, "blunder_walk_submit");
  BLUNDER_NATIVE_ABI_LOAD(line3d_path_length, "blunder_line3d_path_length");
  BLUNDER_NATIVE_ABI_LOAD(audio_set_bus_volumes, "blunder_audio_set_bus_volumes");
  BLUNDER_NATIVE_ABI_LOAD(audio_get_bus_volumes, "blunder_audio_get_bus_volumes");
  BLUNDER_NATIVE_ABI_LOAD(audio_get_dogwalk_stats,
                          "blunder_audio_get_dogwalk_stats");
  BLUNDER_NATIVE_ABI_LOAD(particles_get_stats, "blunder_particles_get_stats");
  BLUNDER_NATIVE_ABI_LOAD(world_content_get_item_state,
                          "blunder_world_content_get_item_state");
  BLUNDER_NATIVE_ABI_LOAD(world_content_set_item_state,
                          "blunder_world_content_set_item_state");
  BLUNDER_NATIVE_ABI_LOAD(world_content_get_gate_opened,
                          "blunder_world_content_get_gate_opened");
  BLUNDER_NATIVE_ABI_LOAD(world_content_set_gate_opened,
                          "blunder_world_content_set_gate_opened");
  BLUNDER_NATIVE_ABI_LOAD(world_content_show_label,
                          "blunder_world_content_show_label");
  BLUNDER_NATIVE_ABI_LOAD(game_shell_show_subtitle,
                          "blunder_game_shell_show_subtitle");
  BLUNDER_NATIVE_ABI_LOAD(localization_tr, "blunder_localization_tr");
  BLUNDER_NATIVE_ABI_LOAD(flow_set_hook, "blunder_flow_set_hook");
  BLUNDER_NATIVE_ABI_LOAD(shell_active, "blunder_shell_active");
  BLUNDER_NATIVE_ABI_LOAD(shell_get_screen, "blunder_shell_get_screen");
  BLUNDER_NATIVE_ABI_LOAD(shell_set_screen, "blunder_shell_set_screen");
  BLUNDER_NATIVE_ABI_LOAD(shell_set_fade, "blunder_shell_set_fade");
  BLUNDER_NATIVE_ABI_LOAD(shell_set_body, "blunder_shell_set_body");
  BLUNDER_NATIVE_ABI_LOAD(shell_set_hold, "blunder_shell_set_hold");
  BLUNDER_NATIVE_ABI_LOAD(shell_set_ending, "blunder_shell_set_ending");
  BLUNDER_NATIVE_ABI_LOAD(shell_set_subtitle, "blunder_shell_set_subtitle");
  BLUNDER_NATIVE_ABI_LOAD(shell_take_command, "blunder_shell_take_command");
  BLUNDER_NATIVE_ABI_LOAD(shell_set_quit_label, "blunder_shell_set_quit_label");
  BLUNDER_NATIVE_ABI_LOAD(shell_prefs_line, "blunder_shell_prefs_line");
  BLUNDER_NATIVE_ABI_LOAD(shell_quit, "blunder_shell_quit");
  BLUNDER_NATIVE_ABI_LOAD(play_set_paused, "blunder_play_set_paused");
  BLUNDER_NATIVE_ABI_LOAD(audio_play, "blunder_audio_play");
  BLUNDER_NATIVE_ABI_LOAD(shell_set_flag, "blunder_shell_set_flag");
  BLUNDER_NATIVE_ABI_LOAD(shell_query, "blunder_shell_query");
  BLUNDER_NATIVE_ABI_LOAD(gameplay_input_get_mouse_delta,
                          "blunder_gameplay_input_get_mouse_delta");
  BLUNDER_NATIVE_ABI_LOAD(gameplay_input_get_pan,
                          "blunder_gameplay_input_get_pan");
  BLUNDER_NATIVE_ABI_LOAD(gameplay_input_get_pad,
                          "blunder_gameplay_input_get_pad");
  BLUNDER_NATIVE_ABI_LOAD(gameplay_input_set_locomotion,
                          "blunder_gameplay_input_set_locomotion");
  BLUNDER_NATIVE_ABI_LOAD(camera_get_view, "blunder_camera_get_view");
  BLUNDER_NATIVE_ABI_LOAD(camera_get_follow, "blunder_camera_get_follow");
  BLUNDER_NATIVE_ABI_LOAD(leash_get_config, "blunder_leash_get_config");
  BLUNDER_NATIVE_ABI_LOAD(gameplay_input_get_frame_id,
                          "blunder_gameplay_input_get_frame_id");
  BLUNDER_NATIVE_ABI_LOAD(gameplay_input_get_settings,
                          "blunder_gameplay_input_get_settings");
  BLUNDER_NATIVE_ABI_LOAD(object_get_bone_world_transform,
                          "blunder_object_get_bone_world_transform");
  BLUNDER_NATIVE_ABI_LOAD(camera_cycle_debug_override,
                          "blunder_camera_cycle_debug_override");
  BLUNDER_NATIVE_ABI_LOAD(camera_get_debug_override,
                          "blunder_camera_get_debug_override");
  BLUNDER_NATIVE_ABI_LOAD(shell_play_video, "blunder_shell_play_video");
  BLUNDER_NATIVE_ABI_LOAD(shell_stop_video, "blunder_shell_stop_video");
  BLUNDER_NATIVE_ABI_LOAD(shell_set_world_prompt, "blunder_shell_set_world_prompt");
  BLUNDER_NATIVE_ABI_LOAD(object_get_bone_world_rest_transform,
                          "blunder_object_get_bone_world_rest_transform");
  BLUNDER_NATIVE_ABI_LOAD(gameplay_input_is_key_down,
                          "blunder_gameplay_input_is_key_down");
  BLUNDER_NATIVE_ABI_LOAD(shell_save_directory, "blunder_shell_save_directory");
  BLUNDER_NATIVE_ABI_LOAD(gpu_particle_configure, "blunder_gpu_particle_configure");
  BLUNDER_NATIVE_ABI_LOAD(gpu_particle_set_emitting, "blunder_gpu_particle_set_emitting");
  BLUNDER_NATIVE_ABI_LOAD(gpu_particle_set_collision_box, "blunder_gpu_particle_set_collision_box");
  BLUNDER_NATIVE_ABI_LOAD(multimesh_configure, "blunder_multimesh_configure");
  BLUNDER_NATIVE_ABI_LOAD(multimesh_stamp, "blunder_multimesh_stamp");
  BLUNDER_NATIVE_ABI_LOAD(shell_peek_requests, "blunder_shell_peek_requests");
  BLUNDER_NATIVE_ABI_LOAD(shell_ack_request, "blunder_shell_ack_request");
  BLUNDER_NATIVE_ABI_LOAD(shell_request_action, "blunder_shell_request_action");
  BLUNDER_NATIVE_ABI_LOAD(hud_is_dynamic, "blunder_hud_is_dynamic");
  BLUNDER_NATIVE_ABI_LOAD(hud_set_bool, "blunder_hud_set_bool");
  BLUNDER_NATIVE_ABI_LOAD(hud_get_bool, "blunder_hud_get_bool");
  BLUNDER_NATIVE_ABI_LOAD(hud_set_int, "blunder_hud_set_int");
  BLUNDER_NATIVE_ABI_LOAD(hud_get_int, "blunder_hud_get_int");
  BLUNDER_NATIVE_ABI_LOAD(hud_set_float, "blunder_hud_set_float");
  BLUNDER_NATIVE_ABI_LOAD(hud_get_float, "blunder_hud_get_float");
  BLUNDER_NATIVE_ABI_LOAD(hud_set_string, "blunder_hud_set_string");
  BLUNDER_NATIVE_ABI_LOAD(hud_get_string, "blunder_hud_get_string");
  BLUNDER_NATIVE_ABI_LOAD(hud_set_image, "blunder_hud_set_image");
  BLUNDER_NATIVE_ABI_LOAD(hud_poll_callback, "blunder_hud_poll_callback");
  BLUNDER_NATIVE_ABI_LOAD(lifecycle_set_destroy_hook,
                          "blunder_lifecycle_set_destroy_hook");

#undef BLUNDER_NATIVE_ABI_LOAD
  return BLUNDER_ENGINE_OK;
}

}  // extern "C"
