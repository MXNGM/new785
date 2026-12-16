#include "te/audio/audio.hpp"

#include "te/core/log.hpp"

#include <miniaudio.h>

#include <algorithm>
#include <cmath>
#include <format>

namespace te::audio {

struct AudioEngine::Impl {
    ma_engine engine{};
    ma_lpf_node lpf{};
    bool ready = false;
    bool lpfReady = false;
    float cutoff = 0.f;
    std::vector<std::unique_ptr<ma_sound>> sounds;

    ma_sound* get(SoundId id) const { return id < sounds.size() ? sounds[id].get() : nullptr; }
};

AudioEngine::AudioEngine() : m_impl(std::make_unique<Impl>()) {
    m_impl->ready = ma_engine_init(nullptr, &m_impl->engine) == MA_SUCCESS;
    if (!m_impl->ready) {
        TE_LOG_WARN("audio", "no audio device (sound off)");
        return;
    }
    ma_engine& e = m_impl->engine;
    m_impl->cutoff = 0.45f * static_cast<float>(ma_engine_get_sample_rate(&e));
    const ma_lpf_node_config cfg = ma_lpf_node_config_init(ma_engine_get_channels(&e), ma_engine_get_sample_rate(&e), m_impl->cutoff, 1);
    m_impl->lpfReady = ma_lpf_node_init(ma_engine_get_node_graph(&e), &cfg, nullptr, &m_impl->lpf) == MA_SUCCESS &&
                       ma_node_attach_output_bus(&m_impl->lpf, 0, ma_engine_get_endpoint(&e), 0) == MA_SUCCESS;
}

AudioEngine::~AudioEngine() {
    unloadAll();
    if (m_impl->lpfReady) ma_lpf_node_uninit(&m_impl->lpf, nullptr);
    if (m_impl->ready) ma_engine_uninit(&m_impl->engine);
}

bool AudioEngine::ok() const noexcept { return m_impl->ready; }

Result<SoundId> AudioEngine::load(const std::filesystem::path& path, bool loop) {
    if (!m_impl->ready) return Error{"audio: no device"};
    auto sound = std::make_unique<ma_sound>();
    const ma_uint32 flags = MA_SOUND_FLAG_DECODE;
#ifdef _WIN32
    const ma_result r = ma_sound_init_from_file_w(&m_impl->engine, path.wstring().c_str(), flags, nullptr, nullptr, sound.get());
#else
    const ma_result r = ma_sound_init_from_file(&m_impl->engine, path.string().c_str(), flags, nullptr, nullptr, sound.get());
#endif
    if (r != MA_SUCCESS) return Error{std::format("audio: cannot load {} ({})", path.string(), static_cast<int>(r))};
    ma_sound_set_looping(sound.get(), loop ? MA_TRUE : MA_FALSE);
    ma_sound_set_rolloff(sound.get(), 1.0f);
    ma_sound_set_min_distance(sound.get(), 8.0f);
    ma_sound_set_max_distance(sound.get(), 400.0f);
    m_impl->sounds.push_back(std::move(sound));
    return static_cast<SoundId>(m_impl->sounds.size() - 1);
}

void AudioEngine::unload(SoundId id) {
    if (ma_sound* s = m_impl->get(id)) {
        ma_sound_uninit(s);
        m_impl->sounds[id].reset();
    }
}

void AudioEngine::unloadAll() {
    for (auto& s : m_impl->sounds) {
        if (s) ma_sound_uninit(s.get());
    }
    m_impl->sounds.clear();
}

void AudioEngine::setSpatial(SoundId id, bool spatial) {
    if (ma_sound* s = m_impl->get(id)) ma_sound_set_spatialization_enabled(s, spatial ? MA_TRUE : MA_FALSE);
}

void AudioEngine::play(SoundId id) {
    if (ma_sound* s = m_impl->get(id)) {
        ma_sound_seek_to_pcm_frame(s, 0);
        ma_sound_start(s);
    }
}

void AudioEngine::stop(SoundId id) {
    if (ma_sound* s = m_impl->get(id)) ma_sound_stop(s);
}

bool AudioEngine::playing(SoundId id) const {
    const ma_sound* s = m_impl->get(id);
    return s && ma_sound_is_playing(s);
}

void AudioEngine::setVolume(SoundId id, float volume) {
    if (ma_sound* s = m_impl->get(id)) ma_sound_set_volume(s, volume);
}

void AudioEngine::setPitch(SoundId id, float pitch) {
    if (ma_sound* s = m_impl->get(id)) ma_sound_set_pitch(s, pitch);
}

void AudioEngine::setPosition(SoundId id, const glm::vec3& p) {
    if (ma_sound* s = m_impl->get(id)) ma_sound_set_position(s, p.x, p.y, p.z);
}

void AudioEngine::setListener(const glm::vec3& forward, const glm::vec3& up) {
    if (!m_impl->ready) return;
    ma_engine_listener_set_position(&m_impl->engine, 0, 0.f, 0.f, 0.f);
    ma_engine_listener_set_direction(&m_impl->engine, 0, forward.x, forward.y, forward.z);
    ma_engine_listener_set_world_up(&m_impl->engine, 0, up.x, up.y, up.z);
}

void AudioEngine::setMasterVolume(float volume) {
    if (m_impl->ready) ma_engine_set_volume(&m_impl->engine, volume);
}

void AudioEngine::setMuffled(SoundId id, bool muffled) {
    ma_sound* s = m_impl->get(id);
    if (!s || !m_impl->lpfReady) return;
    ma_node* to = muffled ? static_cast<ma_node*>(&m_impl->lpf) : static_cast<ma_node*>(ma_engine_get_endpoint(&m_impl->engine));
    ma_node_attach_output_bus(s, 0, to, 0);
}

void AudioEngine::setMuffleCutoff(float hz) {
    if (!m_impl->lpfReady) return;
    ma_engine& e = m_impl->engine;
    hz = std::clamp(hz, 100.f, 0.45f * static_cast<float>(ma_engine_get_sample_rate(&e)));
    if (std::abs(hz - m_impl->cutoff) < 25.f) return;
    m_impl->cutoff = hz;
    const ma_lpf_config cfg = ma_lpf_config_init(ma_format_f32, ma_engine_get_channels(&e), ma_engine_get_sample_rate(&e), hz, 1);
    ma_lpf_node_reinit(&cfg, &m_impl->lpf);
}

} // namespace te::audio
