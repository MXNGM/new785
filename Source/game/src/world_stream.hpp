#pragma once

#include "scenery_visuals.hpp"
#include "track_visuals.hpp"
#include "vegetation.hpp"

#include "te/rail/track_network.hpp"
#include "te/world/scenery.hpp"

#include <glm/vec3.hpp>

#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace game {

struct ChunkStore {
    std::unordered_map<te::i64, SceneryChunkSource> chunks;
    std::size_t roads = 0;

    [[nodiscard]] static te::i64 key(int cx, int cz) noexcept { return (static_cast<te::i64>(cx) << 32) ^ static_cast<te::u32>(cz); }
    [[nodiscard]] static int cell(double v) noexcept;
    void add(const te::world::Scenery& scenery);
    void addTrack(const te::rail::TrackNetwork& track);
    void finish();
    [[nodiscard]] const SceneryChunkSource& at(int cx, int cz) const;
};

class SceneryStreamer {
public:
    SceneryStreamer() = default;
    SceneryStreamer(const SceneryStreamer&) = delete;
    SceneryStreamer& operator=(const SceneryStreamer&) = delete;
    ~SceneryStreamer();

    void start(std::shared_ptr<const ChunkStore> store, std::shared_ptr<const te::rail::TrackNetwork> track, SceneryVisuals* visuals,
               TrackVisuals* trackVisuals, std::shared_ptr<const VegetationField> vegetation);
    void stop(te::render::Renderer& renderer);
    void reloadNear(te::render::Renderer& renderer);
    [[nodiscard]] bool active() const noexcept { return m_store != nullptr; }
    void update(te::render::Renderer& renderer, const glm::dvec3& at, double budgetSeconds);
    [[nodiscard]] bool ready(const glm::dvec3& at, double radius) const;
    [[nodiscard]] float readyFraction(const glm::dvec3& at, double radius) const;
    [[nodiscard]] std::size_t loaded() const noexcept { return m_loaded.size(); }
    [[nodiscard]] std::size_t pending() const noexcept { return m_requested.size(); }

private:
    struct Job {
        int cx = 0, cz = 0;
        bool far = false;
    };
    struct Done {
        te::i64 key = 0;
        bool far = false;
        SceneryChunkBuild build;
        TrackChunkBuild track;
    };
    struct Uploading {
        te::i64 key = 0;
        bool far = false;
        SceneryChunkBuild build;
        TrackChunkBuild track;
        SceneryChunkGpu gpu;
        std::size_t next = 0;
    };
    bool uploadStep(te::render::Renderer& renderer, Uploading& u, double deadline);
    static double priority(const Job& j, const glm::dvec3& at);
    [[nodiscard]] bool wanted(te::i64 key, bool far, const glm::dvec3& at) const;
    void work();
    void shutdown();

    std::shared_ptr<const ChunkStore> m_store;
    std::shared_ptr<const te::rail::TrackNetwork> m_track;
    std::shared_ptr<const VegetationField> m_vegetation;
    SceneryVisuals* m_visuals = nullptr;
    TrackVisuals* m_trackVisuals = nullptr;
    std::unordered_map<te::i64, SceneryChunkGpu> m_loaded;
    std::unordered_set<te::i64> m_requested;
    std::unordered_map<te::i64, SceneryChunkGpu> m_far;
    std::unordered_set<te::i64> m_farRequested;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    std::vector<Job> m_queue;
    std::deque<Done> m_done;
    std::optional<Uploading> m_uploading;
    glm::dvec3 m_at{0.0};
    bool m_quit = false;
    std::vector<std::thread> m_threads;
};

} // namespace game
