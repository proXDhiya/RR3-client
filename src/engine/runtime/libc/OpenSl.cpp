// OpenSL ES as FMOD uses it on Android, as the reference has it: an engine, an output mix and PCM audio
// players with Android's simple buffer queue, played through the PC's sound output. An interface handle
// is the address of a slot holding its vtable; the vtables hold the runtime's thunks. A sound thread
// keeps about 60 ms queued and calls FMOD's buffer-queue callback for each buffer it consumes. With no
// sound device it consumes buffers at the real-time pace, so the game (its race start among it) still
// moves on.
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <deque>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "engine/cpu/Cpu.h"
#include "engine/runtime/libc/Families.h"
#include "platform/Audio.h"

namespace rr3::engine::libc {
namespace {

constexpr std::uint64_t kOk = 0;
constexpr std::uint64_t kParameterInvalid = 2;
constexpr std::uint64_t kUnsupported = 12;
constexpr std::uint32_t kPcm = 2;          // SL_DATAFORMAT_PCM
constexpr std::uint32_t kPlaying = 3;      // SL_PLAYSTATE_PLAYING
constexpr std::uint32_t kStopped = 1;
constexpr std::uint32_t kRealized = 2;     // SL_OBJECT_STATE_REALIZED
constexpr int kQueuedMs = 60;
constexpr std::size_t kSoundStack = std::size_t{1} << 20U;
constexpr std::size_t kThreadBlock = 4096;

enum Interface : std::uint8_t { kObject, kEngine, kPlay, kBufferQueue, kConfig, kVolume, kInterfaces };

struct Methods {
  const char* iid;
  std::vector<const char*> names;
};

const std::array<Methods, kInterfaces>& methods() {
  static const std::array<Methods, kInterfaces> all{{
      {"SL_IID_OBJECT",
       {"Realize", "Resume", "GetState", "GetInterface", "RegisterCallback", "AbortAsyncOperation", "Destroy",
        "SetPriority", "GetPriority", "SetLossOfControlInterfaces"}},
      {"SL_IID_ENGINE",
       {"CreateLEDDevice", "CreateVibraDevice", "CreateAudioPlayer", "CreateAudioRecorder", "CreateMidiPlayer",
        "CreateListener", "Create3DGroup", "CreateOutputMix", "CreateMetadataExtractor", "CreateExtensionObject",
        "QueryNumSupportedInterfaces", "QuerySupportedInterfaces", "QueryNumSupportedExtensions",
        "QuerySupportedExtension", "IsExtensionSupported"}},
      {"SL_IID_PLAY",
       {"SetPlayState", "GetPlayState", "GetDuration", "GetPosition", "RegisterCallback", "SetCallbackEventsMask",
        "GetCallbackEventsMask", "SetMarkerPosition", "ClearMarkerPosition", "GetMarkerPosition",
        "SetPositionUpdatePeriod", "GetPositionUpdatePeriod"}},
      {"SL_IID_ANDROIDSIMPLEBUFFERQUEUE", {"Enqueue", "Clear", "GetState", "RegisterCallback"}},
      {"SL_IID_ANDROIDCONFIGURATION", {"SetConfiguration", "GetConfiguration", "AcquireJavaProxy", "ReleaseJavaProxy"}},
      {"SL_IID_VOLUME",
       {"SetVolumeLevel", "GetVolumeLevel", "GetMaxVolumeLevel", "SetMute", "GetMute", "EnableStereoPosition",
        "IsEnabledStereoPosition", "SetStereoPosition", "GetStereoPosition"}},
  }};
  return all;
}

const char* const kOtherIids[] = {"SL_IID_RECORD",       "SL_IID_BUFFERQUEUE", "SL_IID_NULL",      // NOLINT
                                  "SL_IID_EFFECTSEND",   "SL_IID_SEEK",        "SL_IID_PLAYBACKRATE",
                                  "SL_IID_MUTESOLO",     "SL_IID_ANDROIDEFFECT"};

struct Object {
  std::uintptr_t base = 0;  // slots, one per interface, each holding the interface's vtable
  bool engine = false;
  bool player = false;
  int channels = 2;
  int rate = 44100;
  int bits = 16;
  std::mutex lock;
  std::deque<std::pair<std::uint64_t, std::uint32_t>> queue;
  std::uint64_t callback = 0;
  std::uint64_t context = 0;
  std::atomic<std::uint32_t> state{kStopped};
  std::uint32_t played = 0;
  std::thread thread;
  std::atomic<bool> stop{false};
};

struct Sound {
  Runtime* runtime = nullptr;
  platform::Memory* memory = nullptr;
  int volume = 100;
  bool mute = false;
  std::array<std::uintptr_t, kInterfaces> vtables{};
  std::array<std::uintptr_t, kInterfaces> iids{};
  std::mutex lock;
  std::map<std::uintptr_t, Object*> bySlot;

  Object* of(std::uint64_t handle) {
    std::lock_guard guard(lock);
    auto found = bySlot.find(handle);
    return found == bySlot.end() ? nullptr : found->second;
  }
  Object* make(bool engine, bool player) {
    auto* o = new Object;  // NOLINT(cppcoreguidelines-owning-memory): lives as long as the game holds it
    o->base = memory->allocate(sizeof(std::uint64_t) * kInterfaces);
    o->engine = engine;
    o->player = player;
    std::lock_guard guard(lock);
    for (std::size_t i = 0; i < kInterfaces; ++i) {
      auto at = o->base + sizeof(std::uint64_t) * i;
      std::memcpy(reinterpret_cast<void*>(at), &vtables.at(i), sizeof(std::uint64_t));  // NOLINT(performance-no-int-to-ptr)
      bySlot[at] = o;
    }
    return o;
  }
  static std::uint64_t slot(const Object* o, Interface i) { return o->base + sizeof(std::uint64_t) * i; }
};

// the sound thread of one player: feed the device, call FMOD back for each buffer
void feed(Sound& s, Object* o) {
  auto cpu = dynarmicCpu(*s.runtime, *s.memory);
  auto stack = s.memory->allocate(kSoundStack);
  auto block = s.memory->allocate(kThreadBlock);
  std::memcpy(reinterpret_cast<void*>(block), &block, sizeof(block));  // NOLINT(performance-no-int-to-ptr)
  cpu->setThreadPointer(block);
  auto output = s.mute ? nullptr : platform::openAudio(o->rate, o->channels, o->bits);
  std::cout << "sound: " << o->rate << " Hz, " << o->channels << " channels, " << o->bits << " bit, "
            << (output ? "to the speakers" : s.mute ? "muted" : "no sound device: silent") << "\n";
  const auto bytesPerSecond = static_cast<std::uint64_t>(o->rate) * static_cast<std::uint64_t>(o->channels) *
                              static_cast<std::uint64_t>(o->bits / 8);
  const auto target = static_cast<std::uint32_t>(bytesPerSecond * kQueuedMs / 1000);
  auto silentStart = std::chrono::steady_clock::now();
  std::uint64_t silentBytes = 0;
  std::vector<std::int16_t> scaled;
  while (!o->stop) {
    std::uint32_t queued = 0;
    if (output) {
      queued = output->queued();
    } else {
      auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - silentStart).count();
      auto played = static_cast<std::uint64_t>(elapsed * static_cast<double>(bytesPerSecond));
      queued = silentBytes > played ? static_cast<std::uint32_t>(silentBytes - played) : 0;
    }
    bool fed = false;
    if (o->state == kPlaying && queued < target) {
      std::pair<std::uint64_t, std::uint32_t> buffer{0, 0};
      {
        std::lock_guard guard(o->lock);
        if (!o->queue.empty()) {
          buffer = o->queue.front();
          o->queue.pop_front();
          ++o->played;
        }
      }
      if (buffer.second != 0) {
        if (output) {
          const void* data = reinterpret_cast<const void*>(buffer.first);  // NOLINT(performance-no-int-to-ptr)
          if (s.volume < 100 && o->bits == 16) {  // the volume setting: a scaled copy, never the game's buffer
            scaled.resize(buffer.second / 2);
            const auto* in = static_cast<const std::int16_t*>(data);
            for (std::size_t i = 0; i < scaled.size(); ++i) {
              scaled[i] = static_cast<std::int16_t>(in[i] * s.volume / 100);  // NOLINT
            }
            output->queue(scaled.data(), static_cast<std::uint32_t>(scaled.size() * 2));
          } else {
            output->queue(data, buffer.second);
          }
        } else {
          silentBytes += buffer.second;
        }
        fed = true;
        if (o->callback != 0) {
          const std::uint64_t arguments[] = {Sound::slot(o, kBufferQueue), o->context};  // NOLINT
          cpu->call(o->callback, arguments, stack + kSoundStack);
        }
      }
    }
    if (!fed) std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
}

void start(Sound& s, Object* o) {
  if (o->thread.joinable()) return;
  o->stop = false;
  o->thread = std::thread([&s, o] { feed(s, o); });
}

void stop(Object* o) {
  o->stop = true;
  if (o->thread.joinable() && o->thread.get_id() != std::this_thread::get_id()) o->thread.join();
}

}  // namespace

void installOpenSl(Runtime& r, platform::Memory& memory, int volume, bool mute) {
  static Sound s;  // one per process, as Android's OpenSL ES engine
  s.runtime = &r;
  s.memory = &memory;
  s.volume = std::clamp(volume, 0, 100);
  s.mute = mute;
  auto put = [&memory](const void* data, std::size_t bytes) {
    auto at = memory.allocate(bytes);
    std::memcpy(reinterpret_cast<void*>(at), data, bytes);  // NOLINT(performance-no-int-to-ptr)
    return at;
  };
  auto guid = [&put](std::uint32_t first) {
    std::array<std::uint8_t, 16> bytes{};
    std::memcpy(bytes.data(), &first, 4);
    bytes[4] = 0x52;  // NOLINT: a fixed tail, as the reference
    bytes[5] = 0x52;  // NOLINT
    bytes[6] = 0x50;  // NOLINT
    bytes[7] = 0x33;  // NOLINT
    for (std::uint8_t k = 0; k < 8; ++k) bytes.at(8U + k) = k;
    return put(bytes.data(), bytes.size());
  };
  for (std::size_t i = 0; i < kInterfaces; ++i) {
    const auto& m = methods().at(i);
    std::vector<std::uint64_t> thunks;
    thunks.reserve(m.names.size());
    std::string area = std::string(m.iid).substr(7);  // SL_IID_ENGINE -> ENGINE
    for (const char* name : m.names) thunks.push_back(r.resolve("SL." + area + "." + name));
    s.vtables.at(i) = put(thunks.data(), thunks.size() * sizeof(std::uint64_t));
    s.iids.at(i) = guid(0xC0DE0000U + static_cast<std::uint32_t>(i));
    auto pointer = s.iids.at(i);
    r.variable(m.iid, put(&pointer, sizeof(pointer)));
  }
  std::uint32_t k = 0;
  for (const char* name : kOtherIids) {
    auto id = guid(0xC0DE1000U + k++);
    r.variable(name, put(&id, sizeof(id)));
  }
  // every method answers "done" unless named below
  for (std::size_t i = 0; i < kInterfaces; ++i) {
    std::string area = std::string(methods().at(i).iid).substr(7);
    for (const char* name : methods().at(i).names) {
      r.function("SL." + area + "." + name, [](Call& c) { c.returns(kOk); });
    }
  }
  for (const char* name : {"CreateLEDDevice", "CreateVibraDevice", "CreateAudioRecorder", "CreateMidiPlayer",
                           "CreateListener", "Create3DGroup", "CreateMetadataExtractor", "CreateExtensionObject"}) {
    r.function(std::string("SL.ENGINE.") + name, [](Call& c) { c.returns(kUnsupported); });
  }
  r.function("slCreateEngine", [](Call& c) {
    *c.pointer<std::uint64_t>(0) = Sound::slot(s.make(true, false), kObject);
    c.returns(kOk);
  });
  r.function("SL.OBJECT.GetState", [](Call& c) {
    *c.pointer<std::uint32_t>(1) = kRealized;
    c.returns(kOk);
  });
  r.function("SL.OBJECT.GetInterface", [](Call& c) {
    auto* o = s.of(c.u64(0));
    if (o == nullptr) return c.returns(kParameterInvalid);
    for (std::size_t i = 0; i < kInterfaces; ++i) {
      if (s.iids.at(i) != c.u64(1)) continue;
      bool offered = i == kObject || (i == kEngine && o->engine) ||
                     (o->player && (i == kPlay || i == kBufferQueue || i == kConfig || i == kVolume));
      if (!offered) break;
      *c.pointer<std::uint64_t>(2) = Sound::slot(o, static_cast<Interface>(i));
      return c.returns(kOk);
    }
    c.returns(kUnsupported);
  });
  r.function("SL.OBJECT.Destroy", [](Call& c) {
    if (auto* o = s.of(c.u64(0)); o != nullptr && o->player) stop(o);
  });
  r.function("SL.ENGINE.CreateOutputMix", [](Call& c) {
    *c.pointer<std::uint64_t>(1) = Sound::slot(s.make(false, false), kObject);
    c.returns(kOk);
  });
  // CreateAudioPlayer(engine, &player, source, sink, ...): source -> { locator, format }
  r.function("SL.ENGINE.CreateAudioPlayer", [](Call& c) {
    auto* o = s.make(false, true);
    auto source = c.u64(2);
    auto format = source != 0 ? *reinterpret_cast<const std::uint64_t*>(source + 8) : 0;  // NOLINT
    if (format != 0 && *reinterpret_cast<const std::uint32_t*>(format) == kPcm) {           // NOLINT
      o->channels = static_cast<int>(*reinterpret_cast<const std::uint32_t*>(format + 4));       // NOLINT
      o->rate = static_cast<int>(*reinterpret_cast<const std::uint32_t*>(format + 8) / 1000);    // NOLINT
      o->bits = static_cast<int>(*reinterpret_cast<const std::uint32_t*>(format + 12));          // NOLINT
    }
    *c.pointer<std::uint64_t>(1) = Sound::slot(o, kObject);
    c.returns(kOk);
  });
  r.function("SL.PLAY.SetPlayState", [](Call& c) {
    auto* o = s.of(c.u64(0));
    if (o == nullptr) return c.returns(kParameterInvalid);
    o->state = c.u32(1);
    if (o->state == kPlaying) start(s, o);
    c.returns(kOk);
  });
  r.function("SL.PLAY.GetPlayState", [](Call& c) {
    auto* o = s.of(c.u64(0));
    *c.pointer<std::uint32_t>(1) = o != nullptr ? o->state.load() : kStopped;
    c.returns(kOk);
  });
  r.function("SL.PLAY.GetPosition", [](Call& c) {
    *c.pointer<std::uint32_t>(1) = 0;
    c.returns(kOk);
  });
  r.function("SL.ANDROIDSIMPLEBUFFERQUEUE.Enqueue", [](Call& c) {
    auto* o = s.of(c.u64(0));
    if (o == nullptr) return c.returns(kParameterInvalid);
    std::lock_guard guard(o->lock);
    o->queue.emplace_back(c.u64(1), c.u32(2));
    c.returns(kOk);
  });
  r.function("SL.ANDROIDSIMPLEBUFFERQUEUE.Clear", [](Call& c) {
    if (auto* o = s.of(c.u64(0))) {
      std::lock_guard guard(o->lock);
      o->queue.clear();
    }
    c.returns(kOk);
  });
  r.function("SL.ANDROIDSIMPLEBUFFERQUEUE.GetState", [](Call& c) {
    if (auto* o = s.of(c.u64(0))) {
      std::lock_guard guard(o->lock);
      c.pointer<std::uint32_t>(1)[0] = static_cast<std::uint32_t>(o->queue.size());
      c.pointer<std::uint32_t>(1)[1] = o->played;
    }
    c.returns(kOk);
  });
  r.function("SL.ANDROIDSIMPLEBUFFERQUEUE.RegisterCallback", [](Call& c) {
    if (auto* o = s.of(c.u64(0))) {
      o->callback = c.u64(1);
      o->context = c.u64(2);
    }
    c.returns(kOk);
  });
}

}  // namespace rr3::engine::libc
