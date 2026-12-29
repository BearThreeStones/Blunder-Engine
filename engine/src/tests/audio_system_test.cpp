#include "runtime/core/log/log_system.h"
#include "runtime/core/object/object_db.h"
#include "runtime/function/audio/audio_system.h"
#include "runtime/function/audio/scene_audio_ambience.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/camera_component.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/scene/scene_instance.h"

#include "EASTL/shared_ptr.h"

#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void expect_near(const char* label, float got, float want, float eps) {
  if (std::fabs(got - want) > eps) {
    std::fprintf(stderr, "FAIL %s got=%g want=%g\n", label, got, want);
    ++g_failures;
  }
}

void ensureLogger() {
  using namespace Blunder;
  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }
}

float mixPeak(Blunder::AudioSystem& audio, int frames = 2048) {
  std::vector<float> buf(static_cast<size_t>(frames * 2), 0.0f);
  audio.mixFrames(buf.data(), frames);
  return audio.lastMixPeak();
}

}  // namespace

int main() {
  using namespace Blunder;
  ensureLogger();
  std::fprintf(stderr, "step kernel\n");
  std::fflush(stderr);

  {
    AudioSystem& audio = AudioSystem::instance();
    audio.shutdown();
    audio.initialize(false);
    audio.clearSources();
    const AudioClipId clip = audio.makeTone("kernel-tone", 440.0f, 0.25f);
    expect_true("tone clip", clip != k_invalid_audio_clip);

    AudioSourceDesc desc{};
    desc.name = "sfx-tone";
    desc.bus = AudioBus::SFX;
    desc.spatial = false;
    desc.looping = true;
    const AudioSourceId src = audio.createSource(desc);
    audio.addSourceClip(src, clip);
    audio.play(src, true);
    AudioBusVolumes volumes{};
    audio.applyBusVolumes(volumes);
    const float peak_on = mixPeak(audio);
    expect_true("sfx mix audible", peak_on > 0.01f);

    volumes.sfx = 0.0f;
    audio.applyBusVolumes(volumes);
    const float peak_sfx_off = mixPeak(audio);
    expect_true("sfx slider silences sfx", peak_sfx_off < peak_on * 0.05f);

    volumes.sfx = 1.0f;
    volumes.master = 0.0f;
    audio.applyBusVolumes(volumes);
    const float peak_master_off = mixPeak(audio);
    expect_true("master slider silences sfx", peak_master_off < peak_on * 0.05f);

    volumes.master = 1.0f;
    audio.applyBusVolumes(volumes);
    audio.stop(src);

    AudioSourceDesc music{};
    music.name = "music-tone";
    music.bus = AudioBus::Music;
    music.spatial = false;
    music.looping = true;
    const AudioSourceId mus = audio.createSource(music);
    audio.addSourceClip(mus, clip);
    audio.play(mus, true);
    volumes = AudioBusVolumes{};
    volumes.music = 0.0f;
    audio.applyBusVolumes(volumes);
    expect_true("music slider silences music", mixPeak(audio) < 0.002f);
    audio.stop(mus);
  }

  {
    AudioSystem& audio = AudioSystem::instance();
    audio.clearSources();
    const AudioClipId a = audio.makeTone("rand-a", 220.0f, 0.2f);
    const AudioClipId b = audio.makeTone("rand-b", 880.0f, 0.2f);
    AudioSourceDesc desc{};
    desc.name = "randomizer";
    desc.bus = AudioBus::SFX;
    desc.spatial = false;
    desc.random_pitch = 1.08f;
    const AudioSourceId src = audio.createSource(desc);
    audio.addSourceClip(src, a);
    audio.addSourceClip(src, b);
    audio.setRandomSeed(7);
    bool saw_a = false;
    bool saw_b = false;
    for (int i = 0; i < 64; ++i) {
      audio.play(src, true);
      const AudioClipId picked = audio.sourceActiveClip(src);
      saw_a = saw_a || picked == a;
      saw_b = saw_b || picked == b;
    }
    expect_true("randomizer uses clip a", saw_a);
    expect_true("randomizer uses clip b", saw_b);
  }

  {
    AudioSystem& audio = AudioSystem::instance();
    audio.clearSources();
    const AudioClipId clip = audio.makeTone("spatial-tone", 330.0f, 0.3f);
    audio.setListener(Vec3(0.0f, 0.0f, 0.0f), Vec3(0.0f, 1.0f, 0.0f),
                      Vec3(0.0f, 0.0f, 1.0f));
    AudioSourceDesc near{};
    near.name = "near";
    near.bus = AudioBus::Ambience;
    near.spatial = true;
    near.position = Vec3(0.0f, 1.0f, 0.0f);
    near.unit_size = 10.0f;
    near.max_distance = 80.0f;
    near.looping = true;
    const AudioSourceId near_id = audio.createSource(near);
    audio.addSourceClip(near_id, clip);
    audio.play(near_id, true);
    AudioBusVolumes volumes{};
    audio.applyBusVolumes(volumes);
    const float peak_near = mixPeak(audio);
    audio.stop(near_id);

    AudioSourceDesc far{};
    far.name = "far";
    far.bus = AudioBus::Ambience;
    far.spatial = true;
    far.position = Vec3(0.0f, 90.0f, 0.0f);
    far.unit_size = 10.0f;
    far.max_distance = 40.0f;
    far.looping = true;
    const AudioSourceId far_id = audio.createSource(far);
    audio.addSourceClip(far_id, clip);
    audio.play(far_id, true);
    const float peak_far = mixPeak(audio);
    expect_true("3d near audible", peak_near > 0.005f);
    expect_true("3d far beyond max_distance silent", peak_far < 0.0005f);
  }

  {
    const char* preset_yaml = R"(
actors:
  primary_actor: "ActorPrimary"
  secondary_actor: "ActorSecondary"
  secondary_actor_group: "SecondaryGroup"
  anchor_entity: "AnchorNode"
intro_clip: "music/INTRO.ogg"
outro_clip: "music/OUTRO.ogg"
music_move_bits: [3, 15, 27, 57, 65, 129, 384, 896]
music_move_written: [1023, 511, 1023, 1023, 1023, 1023, 1023, 16383]
music_zone_bits: [0, 0, 1024, 129, 2048, 2050, 4096, 8192]
music_zone_written: [15360, 15360, 15360, 16383, 15360, 16383, 16383, 16383]
ignore_move_zones: [3, 5, 6, 7]
music_layers:
  - "music/LAYER_0.ogg"
  - "music/LAYER_1.ogg"
  - "music/LAYER_2.ogg"
clips:
  - "sfx/__blunder_missing__/ambient.ogg"
  - "sfx/__blunder_missing__/step_primary.ogg"
  - "sfx/__blunder_missing__/step_secondary.ogg"
music_zones:
  - name: "ZoneForest"
    layer: 2
    position: [-33.96, -45.76, 0.0]
    radius: 12.0
    custom_bits: 0
    custom_written: 0
  - name: "ZoneHint"
    layer: 5
    position: [56.0, -28.0, 0.0]
    radius: 26.0
    custom_bits: 0
    custom_written: 0
sources:
  - name: "WorldWind"
    follow: "world"
    follow_name: ""
    position: [0.0, 0.0, 0.0]
    volume_db: -6.0
    pitch: 1.0
    unit_size: 4.0
    max_db: 0.0
    max_distance: 40.0
    panning_strength: 1.0
    bus: 2
    autoplay: true
    looping: true
    footstep: false
    random_pitch: 0.0
    clip_offset: 0
    clip_count: 1
  - name: "PrimaryStep"
    follow: "primary"
    follow_name: ""
    position: [0.0, 0.0, 0.0]
    volume_db: -4.0
    pitch: 1.0
    unit_size: 3.0
    max_db: 0.0
    max_distance: 25.0
    panning_strength: 1.0
    bus: 3
    autoplay: false
    looping: true
    footstep: true
    random_pitch: 0.0
    clip_offset: 1
    clip_count: 1
  - name: "SecondaryStep"
    follow: "secondary"
    follow_name: ""
    position: [0.0, 0.0, 0.0]
    volume_db: -4.0
    pitch: 1.0
    unit_size: 3.0
    max_db: 0.0
    max_distance: 25.0
    panning_strength: 1.0
    bus: 3
    autoplay: false
    looping: true
    footstep: true
    random_pitch: 0.0
    clip_offset: 2
    clip_count: 1
)";

    SceneAudioPreset bad_preset{};
    expect_true("invalid audio yaml rejected",
                !loadSceneAudioPresetFromText("sources: [unclosed", bad_preset));
    expect_true("missing audio yaml file rejected",
                !loadSceneAudioPresetFile("nonexistent_audio_preset.yaml",
                                          bad_preset));

    SceneAudioPreset preset{};
    expect_true("inline audio yaml loads",
                loadSceneAudioPresetFromText(preset_yaml, preset));
    expect_true("preset counts match",
                preset.clips.size() == 3u && preset.sources.size() == 3u &&
                    preset.music_zones.size() == 2u &&
                    preset.music_layers.size() == 3u);

    AudioSystem& audio = AudioSystem::instance();
    audio.shutdown();
    audio.initialize(false);
    clearSceneAudioPreset();
    setSceneAudioPreset(preset);
    resetSceneAudioAmbience();
    std::fprintf(stderr, "step ensure-world\n");
    std::fflush(stderr);
    ensureSceneAudioAmbience(nullptr, false);
    std::fprintf(stderr, "step ensure-world done sources=%d\n",
                 sceneAudioPlacedSourceCount());
    std::fflush(stderr);
    expect_true("placed 3 spatial sources from preset",
                sceneAudioPlacedSourceCount() == 3);
    expect_true("engine source count includes preset",
                audio.sourceCount() >= 3u);
    expect_true("music layers from preset", sceneAudioMusicLayerCount() == 3);
    expect_true("music zones from preset", sceneAudioMusicZoneCount() == 2);
    expect_true("intro clip source created",
                audio.findSource("BGM_Intro") != k_invalid_audio_source);
    expect_true("primary footstep source created",
                audio.findSource("PrimaryStep") != k_invalid_audio_source);
    expect_true("secondary footstep source created",
                audio.findSource("SecondaryStep") != k_invalid_audio_source);
    expect_true("missing clip stays invalid, not a beep",
                audio.loadClip("sfx/__blunder_missing__/nope.ogg") ==
                    k_invalid_audio_clip);
  }

  {
    const auto tmp =
        std::filesystem::temp_directory_path() / "blunder-audio-shell-test";
    std::filesystem::create_directories(tmp);
    GameShell::setSaveDirectoryOverride(tmp.string().c_str());
    GameShell::instance().reset();
    GameShell::instance().onPlayerBoot();
    std::fprintf(stderr, "step shell-volume\n");
    std::fflush(stderr);
    GameShell::instance().settings().master_volume = 0.0f;
    GameShell::instance().settings().music_volume = 0.25f;
    GameShell::instance().applySettings();
    expect_near("shell master drives bus",
                AudioSystem::instance().shellVolume(AudioBus::Master), 0.0f,
                0.001f);
    expect_near("shell music drives bus",
                AudioSystem::instance().shellVolume(AudioBus::Music), 0.25f,
                0.001f);

    AudioSystem& audio = AudioSystem::instance();
    const AudioClipId clip = audio.makeTone("shell-tone", 523.0f, 0.2f);
    AudioSourceDesc desc{};
    desc.name = "shell-sfx";
    desc.bus = AudioBus::SFX;
    desc.spatial = false;
    desc.looping = true;
    const AudioSourceId src = audio.createSource(desc);
    audio.addSourceClip(src, clip);
    audio.play(src, true);
    expect_true("master 0 mutes playback", mixPeak(audio) < 0.0005f);
    GameShell::instance().settings().master_volume = 1.0f;
    GameShell::instance().applySettings();
    expect_true("master 1 restores playback", mixPeak(audio) > 0.01f);
    GameShell::setSaveDirectoryOverride(nullptr);
    std::filesystem::remove_all(tmp);
  }

  {
    std::fprintf(stderr, "step missing-clip-silence\n");
    std::fflush(stderr);
    AudioSystem& audio = AudioSystem::instance();
    audio.shutdown();
    audio.initialize(false);
    resetSceneAudioAmbience();
    GameShell::instance().reset();
    GameShell::instance().onPlayerBoot();
    ensureSceneAudioAmbience(nullptr, true);
    AudioBusVolumes volumes{};
    audio.applyBusVolumes(volumes);
    expect_true("missing preset clips do not beep", mixPeak(audio) < 0.0005f);
    expect_true("autoplay without files does not start voices",
                audio.playingCount() == 0);

    SceneInstance silent_scene;
    const EntityId silent_actor = silent_scene.createEntity(
        "ActorPrimary", Vec3(-33.96f, -45.76f, 0.0f), glm::identity<Quat>(),
        Vec3(1.0f));
    silent_scene.ensureWorldMatrices();
    tickSceneAudioAmbience(&silent_scene, 0.05f, false, true);
    silent_scene.setTransform(silent_actor, Vec3(-32.0f, -44.0f, 0.0f),
                              glm::identity<Quat>(), Vec3(1.0f));
    silent_scene.ensureWorldMatrices();
    for (int i = 0; i < 8; ++i) {
      tickSceneAudioAmbience(&silent_scene, 0.05f, false, true);
    }
    expect_true("missing footsteps do not retrigger",
                sceneAudioFootstepPlayingCount() == 0);
    expect_true("missing clips stay silent while moving", mixPeak(audio) < 0.0005f);
  }

  {
    std::fprintf(stderr, "step zone-footstep\n");
    std::fflush(stderr);
    AudioSystem& audio = AudioSystem::instance();
    audio.shutdown();
    audio.initialize(false);
    resetSceneAudioAmbience();
    GameShell::instance().reset();
    GameShell::instance().onPlayerBoot();
    GameShell::instance().newGame();

    SceneInstance scene;
    const EntityId primary_actor = scene.createEntity(
        "ActorPrimary", Vec3(-33.96f, -45.76f, 0.0f), glm::identity<Quat>(),
        Vec3(1.0f));
    // Decoy node must be ignored in favor of ActorSecondary.
    (void)scene.createEntity("DecoySecondary", Vec3(999.0f, 999.0f, 0.0f),
                             glm::identity<Quat>(), Vec3(1.0f));
    const EntityId secondary_actor = scene.createEntity(
        "ActorSecondary", Vec3(-35.0f, -45.76f, 0.0f), glm::identity<Quat>(),
        Vec3(1.0f));
    scene.addGroup(secondary_actor, "SecondaryGroup");
    CameraComponent cam{};
    cam.is_main = true;
    const EntityId cam_id = scene.createEntity(
        "Main Camera", Vec3(-33.96f, -47.0f, 2.0f), glm::identity<Quat>(),
        Vec3(1.0f));
    scene.setCamera(cam_id, cam);
    scene.ensureWorldMatrices();

    std::fprintf(stderr, "step tick1\n");
    std::fflush(stderr);
    tickSceneAudioAmbience(&scene, 0.05f, false, true);
    std::fprintf(stderr, "step tick1 done zone=%d\n",
                 sceneAudioActiveMusicZone());
    std::fflush(stderr);
    const AudioSourceId foot = audio.findSource("PrimaryStep");
    const AudioSourceId secondary_foot = audio.findSource("SecondaryStep");
    const AudioSourceId layer0 = audio.findSource("music/LAYER_0.ogg");
    expect_true("primary footstep source after tick",
                foot != k_invalid_audio_source);
    expect_true("secondary footstep source after tick",
                secondary_foot != k_invalid_audio_source);
    if (audio.sourceClipCount(foot) == 0) {
      audio.addSourceClip(foot, audio.makeTone("foot-tone", 180.0f, 0.4f));
      audio.setSourceLooping(foot, true);
    }
    if (audio.sourceClipCount(secondary_foot) == 0) {
      audio.addSourceClip(secondary_foot,
                          audio.makeTone("secondary-foot-tone", 210.0f, 0.4f));
      audio.setSourceLooping(secondary_foot, true);
    }
    if (layer0 != k_invalid_audio_source && audio.sourceClipCount(layer0) == 0) {
      audio.addSourceClip(layer0, audio.makeTone("layer0-tone", 260.0f, 0.4f));
      audio.setSourceLooping(layer0, true);
    }
    scene.setTransform(primary_actor, Vec3(-32.0f, -44.0f, 0.0f),
                       glm::identity<Quat>(), Vec3(1.0f));
    scene.setTransform(secondary_actor, Vec3(-33.5f, -44.5f, 0.0f),
                       glm::identity<Quat>(), Vec3(1.0f));
    scene.ensureWorldMatrices();
    std::fprintf(stderr, "step tick2\n");
    std::fflush(stderr);
    tickSceneAudioAmbience(&scene, 0.05f, false, true);
    std::fprintf(stderr, "step tick2 done feet=%d playing=%u\n",
                 sceneAudioFootstepPlayingCount(), audio.playingCount());
    std::fflush(stderr);
    expect_true("forest zone from primary actor",
                sceneAudioActiveMusicZone() == 2);
    expect_true("both primary and secondary footsteps play when moving",
                sceneAudioFootstepPlayingCount() >= 2);
    expect_true("gameplay music layers playing",
                audio.playingCount() > 0);
    // Move to ZoneHint and confirm music zone switches.
    scene.setTransform(primary_actor, Vec3(56.0f, -28.0f, 0.0f),
                       glm::identity<Quat>(), Vec3(1.0f));
    scene.ensureWorldMatrices();
    tickSceneAudioAmbience(&scene, 0.05f, false, true);
    expect_true("hint zone from primary actor",
                sceneAudioActiveMusicZone() == 5);
    std::fprintf(stderr, "step expects done\n");
    std::fflush(stderr);
  }

  std::fprintf(stderr, "step shutdown\n");
  std::fflush(stderr);
  AudioSystem::instance().shutdown();
  resetSceneAudioAmbience();
  clearSceneAudioPreset();
  GameShell::instance().reset();
  ObjectDB::clear();
  g_runtime_global_context.m_logger_system.reset();
  std::fprintf(stderr, "step shutdown done\n");
  std::fflush(stderr);

  std::fprintf(stderr, "step return failures=%d\n", g_failures);
  std::fflush(stderr);
  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("audio_system_test: all passed\n");
  return 0;
}
