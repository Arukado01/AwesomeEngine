// Consultas de solo lectura de los gestores.
#include "Managers/AnimationManager.h"
#include "Managers/AudioManager.h"
#include "Managers/ParticleManager.h"
#include "Managers/TimeManager.h"
#include "TestSupport.h"

#include <SFML/Audio/SoundBuffer.hpp>
#include <SFML/Audio/SoundChannel.hpp>

#include <cstdint>
#include <cstdlib>
#include <memory>
#include <vector>

namespace {
  // Un segundo de silencio que no se oye.
  std::shared_ptr<const sf::SoundBuffer> Silence() {
    const std::vector<std::int16_t> samples(44100, 0);
    auto buffer = std::make_shared<sf::SoundBuffer>();
    EXPECT_TRUE(buffer->loadFromSamples(samples.data(), samples.size(), 1, 44100, {sf::SoundChannel::Mono}));
    return buffer;
  }

  // Cuenta las fuentes para comparar con el gestor.
  AudioStats Count(const std::vector<std::shared_ptr<sf::Sound>> &sounds) {
    AudioStats stats;
    for (const auto &sound : sounds) {
      ++stats.sources;
      if (sound->getStatus() == sf::SoundSource::Status::Playing) {
        ++stats.playing;
      } else if (sound->getStatus() == sf::SoundSource::Status::Paused) {
        ++stats.paused;
      }
    }
    return stats;
  }

  const AnimationInfo *Find(const std::vector<AnimationInfo> &list, AnimationHandle handle) {
    for (const AnimationInfo &info : list) {
      if (info.handle == handle) {
        return &info;
      }
    }
    return nullptr;
  }
} // namespace

int main() {
  // La pausa se lee del reloj de juego.
  {
    TimeManager time;
    EXPECT_FALSE(time.IsPaused());
    time.SetPaused(true);
    EXPECT_TRUE(time.IsPaused());
    time.SetPaused(true); // repetir la orden no cambia la lectura
    EXPECT_TRUE(time.IsPaused());
    time.SetPaused(false);
    EXPECT_FALSE(time.IsPaused());
  }

  // Grupos de audio vivos y sus fuentes.
  {
    AudioManager audio;
    EXPECT_TRUE(audio.Stats().groups == 0 && audio.Stats().sources == 0);
    const auto buffer = Silence();
    {
      AudioGroup group = audio.CreateGroup();
      EXPECT_TRUE(audio.Stats().groups == 1 && audio.Stats().sources == 0);
      std::vector<std::shared_ptr<sf::Sound>> sounds{group.AddSound(buffer, 0.f), group.AddSound(buffer, 0.f)};
      EXPECT_TRUE(sounds[0] != nullptr && sounds[1] != nullptr);
      AudioStats stats = audio.Stats();
      EXPECT_TRUE(stats.sources == 2 && stats.playing == 0 && stats.paused == 0);

      group.Play(*sounds[0]);
      stats = audio.Stats();
      const AudioStats direct = Count(sounds); // sin audio se compara con lo que dice SFML
      EXPECT_TRUE(stats.sources == 2 && stats.playing == direct.playing && stats.paused == direct.paused);

      group.SetPaused(true);
      stats = audio.Stats();
      EXPECT_TRUE(stats.playing == 0 && stats.paused == Count(sounds).paused);
      EXPECT_TRUE(audio.Stats().groups == 1); // consultar no retira ni añade nada
    }
    EXPECT_TRUE(audio.Stats().groups == 0 && audio.Stats().sources == 0);
    // Una fuente retirada se detiene y se libera.
    {
      AudioGroup group = audio.CreateGroup();
      const std::shared_ptr<sf::Sound> kept = group.AddSound(buffer, 0.f);
      std::shared_ptr<sf::Sound> gone = group.AddSound(buffer, 0.f, true);
      EXPECT_TRUE(kept != nullptr && gone != nullptr && audio.Stats().sources == 2);
      if (kept != nullptr && gone != nullptr) {
        const std::weak_ptr<sf::Sound> watched = gone;
        group.Play(*gone);
        group.Remove(*gone);
        AudioStats stats = audio.Stats();
        EXPECT_TRUE(stats.sources == 1 && stats.playing == 0 && gone->getStatus() == sf::SoundSource::Status::Stopped);
        group.Remove(*gone); // repetir la retirada no quita otra
        group.Play(*gone); // ni el grupo la hace sonar
        EXPECT_TRUE(audio.Stats().sources == 1 && gone->getStatus() == sf::SoundSource::Status::Stopped);
        gone.reset();
        EXPECT_TRUE(watched.expired());
        group.Play(*kept);
        stats = audio.Stats();
        EXPECT_TRUE(stats.sources == 1 && stats.playing == (kept->getStatus() == sf::SoundSource::Status::Playing ? 1u : 0u));
      }
    }
    EXPECT_TRUE(audio.Stats().groups == 0 && audio.Stats().sources == 0);
  }

  // Estado de cada animador vivo.
  {
    AnimationManager animations;
    EXPECT_TRUE(animations.Snapshot().empty());
    const AnimationHandle walk = animations.Create(1);
    const AnimationHandle idle = animations.Create(2); // todavía sin clip
    const AnimationHandle hit = animations.Create(1);
    EXPECT_TRUE(animations.Configure(walk, {4, 8, 10.f}));
    EXPECT_TRUE(animations.Configure(hit, {0, 3, 10.f}, SpritePlaybackMode::Once));
    EXPECT_TRUE(animations.SetSpeed(walk, 2.f));
    animations.AdvanceGroup(1, 0.125f); // walk avanza 2,5 cuadros y hit 1,25

    std::vector<AnimationInfo> list = animations.Snapshot();
    EXPECT_TRUE(list.size() == 3 && list[0].handle == walk && list[1].handle == idle && list[2].handle == hit);
    if (const AnimationInfo *info = Find(list, walk)) {
      EXPECT_TRUE(info->group == 1 && info->clip.firstFrame == 4 && info->clip.frameCount == 8 && info->frame == 2);
      EXPECT_NEAR(info->speed, 2.0, 0.0001);
      EXPECT_TRUE(info->mode == SpritePlaybackMode::Loop && info->playing && !info->finished && !info->groupPaused);
    }
    if (const AnimationInfo *info = Find(list, idle)) {
      EXPECT_TRUE(info->group == 2 && info->clip.frameCount == 0 && info->frame == 0);
    }

    animations.AdvanceGroup(1, 1.f); // hit, de una sola vez, termina en su último cuadro
    animations.SetGroupPaused(1, true);
    list = animations.Snapshot();
    if (const AnimationInfo *info = Find(list, hit)) {
      EXPECT_TRUE(info->finished && !info->playing && info->frame == 2 && info->groupPaused);
    }
    if (const AnimationInfo *info = Find(list, walk)) {
      EXPECT_TRUE(!info->playing && info->groupPaused);
    }
    EXPECT_TRUE(list.size() == animations.Count());

    // Un animador retirado en su evento ya no se ve.
    animations.SetGroupPaused(1, false);
    std::size_t seen = 99;
    EXPECT_TRUE(animations.Configure(walk, {0, 2, 10.f}, SpritePlaybackMode::Loop, [&](int) {
      if (animations.Remove(hit)) {
        seen = animations.Snapshot().size();
      }
    }));
    animations.AdvanceGroup(1, 0.25f);
    EXPECT_TRUE(seen == 2);
    EXPECT_TRUE(animations.Snapshot().size() == 2 && Find(animations.Snapshot(), hit) == nullptr);
  }

  // Las partículas vivas no pasan del cupo.
  {
    ParticleManager particles(16);
    EXPECT_TRUE(particles.Capacity() == 16);
    for (int i = 0; i < 20; ++i) {
      particles.Emit({{0.f, 0.f}, {0.f, 0.f}, {0.f, 0.f}, 1.f, 1.f, 2.f, sf::Color::White});
    }
    EXPECT_TRUE(particles.Count() == particles.Capacity());
  }

  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false); // prueba negativa, el ejecutable sabe fallar
  }
  return TestSupport::Result();
}
