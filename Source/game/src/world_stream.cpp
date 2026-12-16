#include "world_stream.hpp"

#include "te/core/clock.hpp"
#include "te/core/log.hpp"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr double kLoadRadius = 2600.0;
constexpr double kDropRadius = 3600.0;
constexpr double kFarRadius = 8000.0;
constexpr double kFarDropRadius = 9000.0;

double chunkDistance(int cx, int cz, const glm::dvec3& at) {
    const double x0 = static_cast<double>(cx) * kStreamChunk, z0 = static_cast<double>(cz) * kStreamChunk;
    const double dx = std::max({x0 - at.x, 0.0, at.x - (x0 + kStreamChunk)});
    const double dz = std::max({z0 - at.z, 0.0, at.z - (z0 + kStreamChunk)});
    return std::hypot(dx, dz);
}

std::pair<int, int> unpack(te::i64 key) {
    return {static_cast<int>(key >> 32), static_cast<int>(static_cast<te::u32>(key & 0xffffffffu))};
}

} // namespace

int ChunkStore::cell(double v) noexcept { return static_cast<int>(std::floor(v / kStreamChunk)); }

const SceneryChunkSource& ChunkStore::at(int cx, int cz) const {
    static const SceneryChunkSource empty;
    const auto it = chunks.find(key(cx, cz));
    return it == chunks.end() ? empty : it->second;
}

void ChunkStore::add(const te::world::Scenery& scenery) {
    auto bucket = [&](double x, double z) -> SceneryChunkSource& { return chunks[key(cell(x), cell(z))]; };
    for (const te::world::GroundPolygon& g : scenery.ground) {
        const std::vector<te::u32> tris = te::world::triangulatePolygon(g.points);
        for (std::size_t i = 0; i + 2 < tris.size(); i += 3) {
            const std::array<te::world::Point2, 3> t{g.points[tris[i]], g.points[tris[i + 1]], g.points[tris[i + 2]]};
            const int x0 = cell(std::min({t[0].x, t[1].x, t[2].x})), x1 = cell(std::max({t[0].x, t[1].x, t[2].x}));
            const int z0 = cell(std::min({t[0].z, t[1].z, t[2].z})), z1 = cell(std::max({t[0].z, t[1].z, t[2].z}));
            for (int cx = x0; cx <= x1; ++cx) {
                for (int cz = z0; cz <= z1; ++cz) chunks[key(cx, cz)].ground.push_back(t);
            }
        }
    }
    for (const te::world::Road& r : scenery.roads) {
        if (r.points.empty()) continue;
        bucket(r.points.front().x, r.points.front().z).roads.emplace_back(r, roads++);
    }
    for (const te::world::Building& b : scenery.buildings) {
        if (!b.points.empty()) bucket(b.points.front().x, b.points.front().z).buildings.push_back(b);
    }
    for (const te::world::Tree& t : scenery.trees) bucket(t.x, t.z).trees.push_back(t);
    for (const te::world::Fence& f : scenery.fences) {
        if (!f.points.empty()) bucket(f.points.front().x, f.points.front().z).fences.push_back(f);
    }
    for (const te::world::PaintCell& p : scenery.paint) bucket(p.x + 0.5, p.z + 0.5).paint.push_back(p);
    for (const te::world::VegetationZone& z : scenery.zones) {
        if (!z.points.empty()) bucket(z.points.front().x, z.points.front().z).zones.push_back(z);
    }
}

void ChunkStore::addTrack(const te::rail::TrackNetwork& track) {
    const auto& segments = track.segments();
    for (std::size_t i = 0; i < segments.size(); ++i) {
        const glm::dvec3 mid = segments[i].curve.position(segments[i].curve.length() * 0.5);
        chunks[key(cell(mid.x), cell(mid.z))].segments.push_back(static_cast<te::u32>(i));
    }
}

void ChunkStore::finish() {
    for (auto& [key, c] : chunks) {
        std::stable_sort(c.paint.begin(), c.paint.end(),
                         [](const te::world::PaintCell& a, const te::world::PaintCell& b) { return a.z != b.z ? a.z < b.z : a.x < b.x; });
    }
}

SceneryStreamer::~SceneryStreamer() { shutdown(); }

void SceneryStreamer::shutdown() {
    {
        std::lock_guard lock(m_mutex);
        m_quit = true;
        m_queue.clear();
    }
    m_wake.notify_all();
    for (std::thread& t : m_threads) t.join();
    m_threads.clear();
    m_done.clear();
    m_quit = false;
}

void SceneryStreamer::start(std::shared_ptr<const ChunkStore> store, std::shared_ptr<const te::rail::TrackNetwork> track, SceneryVisuals* visuals,
                            TrackVisuals* trackVisuals, std::shared_ptr<const VegetationField> vegetation) {
    m_trackVisuals = trackVisuals;
    m_store = std::move(store);
    m_vegetation = std::move(vegetation);
    m_track = std::move(track);
    m_visuals = visuals;
    const unsigned hw = std::max(2u, std::thread::hardware_concurrency());
    const unsigned workers = std::clamp(hw - 2u, 1u, 4u);
    for (unsigned i = 0; i < workers; ++i) m_threads.emplace_back([this] { work(); });
}

void SceneryStreamer::stop(te::render::Renderer& renderer) {
    shutdown();
    for (auto& [key, gpu] : m_loaded) SceneryVisuals::destroyChunk(renderer, gpu);
    for (auto& [key, gpu] : m_far) SceneryVisuals::destroyChunk(renderer, gpu);
    if (m_uploading) SceneryVisuals::destroyChunk(renderer, m_uploading->gpu);
    m_uploading.reset();
    m_loaded.clear();
    m_far.clear();
    m_requested.clear();
    m_farRequested.clear();
    m_store.reset();
    m_track.reset();
    m_vegetation.reset();
}

void SceneryStreamer::reloadNear(te::render::Renderer& renderer) {
    for (auto& [key, gpu] : m_loaded) SceneryVisuals::destroyChunk(renderer, gpu);
    m_loaded.clear();
}

double SceneryStreamer::priority(const Job& j, const glm::dvec3& at) { return chunkDistance(j.cx, j.cz, at) + (j.far ? 1e7 : 0.0); }

void SceneryStreamer::work() {
    for (;;) {
        Job job;
        {
            std::unique_lock lock(m_mutex);
            m_wake.wait(lock, [&] { return m_quit || !m_queue.empty(); });
            if (m_quit) return;
            auto best = m_queue.begin();
            double bestPriority = 1e300;
            for (auto it = m_queue.begin(); it != m_queue.end(); ++it) {
                const double p = priority(*it, m_at);
                if (p < bestPriority) {
                    bestPriority = p;
                    best = it;
                }
            }
            job = *best;
            m_queue.erase(best);
        }
        const SceneryChunkSource& source = m_store->at(job.cx, job.cz);
        Done done{ChunkStore::key(job.cx, job.cz), job.far, {}, {}};
        if (job.far) {
            done.build = m_visuals->buildFarChunk(source, job.cx, job.cz);
            done.track = m_trackVisuals->buildChunk(*m_track, source.segments, true);
        } else {
            std::vector<te::world::Tree> zone;
            if (m_vegetation) {
                const double x0 = static_cast<double>(job.cx) * kStreamChunk, z0 = static_cast<double>(job.cz) * kStreamChunk;
                m_vegetation->trees(x0, z0, x0 + kStreamChunk, z0 + kStreamChunk, zone);
            }
            done.build = m_visuals->buildChunk(source, *m_track, job.cx, job.cz, zone);
            done.track = m_trackVisuals->buildChunk(*m_track, source.segments);
        }
        std::lock_guard lock(m_mutex);
        if (m_quit) return;
        m_done.push_back(std::move(done));
    }
}

bool SceneryStreamer::wanted(te::i64 key, bool far, const glm::dvec3& at) const {
    const auto [cx, cz] = unpack(key);
    if (!far) return chunkDistance(cx, cz, at) <= kDropRadius && !m_loaded.contains(key);
    return chunkDistance(cx, cz, at) <= kFarDropRadius && !m_loaded.contains(key) && !m_far.contains(key);
}

void SceneryStreamer::update(te::render::Renderer& renderer, const glm::dvec3& at, double budgetSeconds) {
    if (!m_store) return;
    const double started = te::nowSeconds();
    std::deque<Done> done;
    {
        std::lock_guard lock(m_mutex);
        m_at = at;
        std::erase_if(m_queue, [&](const Job& j) {
            const te::i64 k = ChunkStore::key(j.cx, j.cz);
            if (wanted(k, j.far, at)) return false;
            (j.far ? m_farRequested : m_requested).erase(k);
            return true;
        });
        auto request = [&](double radius, bool far) {
            const int x0 = ChunkStore::cell(at.x - radius), x1 = ChunkStore::cell(at.x + radius);
            const int z0 = ChunkStore::cell(at.z - radius), z1 = ChunkStore::cell(at.z + radius);
            auto& requested = far ? m_farRequested : m_requested;
            for (int cx = x0; cx <= x1; ++cx) {
                for (int cz = z0; cz <= z1; ++cz) {
                    const te::i64 k = ChunkStore::key(cx, cz);
                    if (chunkDistance(cx, cz, at) > radius || requested.contains(k) || m_loaded.contains(k) || (far && m_far.contains(k))) continue;
                    requested.insert(k);
                    m_queue.push_back({cx, cz, far});
                }
            }
        };
        request(kLoadRadius, false);
        request(kFarRadius, true);
        done.swap(m_done);
    }
    m_wake.notify_all();
    for (auto it = m_loaded.begin(); it != m_loaded.end();) {
        const auto [cx, cz] = unpack(it->first);
        if (chunkDistance(cx, cz, at) > kDropRadius) {
            SceneryVisuals::destroyChunk(renderer, it->second);
            it = m_loaded.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = m_far.begin(); it != m_far.end();) {
        const auto [cx, cz] = unpack(it->first);
        if (chunkDistance(cx, cz, at) > kFarDropRadius || m_loaded.contains(it->first)) {
            SceneryVisuals::destroyChunk(renderer, it->second);
            it = m_far.erase(it);
        } else {
            ++it;
        }
    }
    std::sort(done.begin(), done.end(), [&](const Done& a, const Done& b) {
        const auto [ax, az] = unpack(a.key);
        const auto [bx, bz] = unpack(b.key);
        return priority({ax, az, a.far}, at) < priority({bx, bz, b.far}, at);
    });
    const double deadline = started + budgetSeconds;
    for (;;) {
        if (m_uploading) {
            Uploading& u = *m_uploading;
            auto& requested = u.far ? m_farRequested : m_requested;
            if (!wanted(u.key, u.far, at)) {
                SceneryVisuals::destroyChunk(renderer, u.gpu);
                requested.erase(u.key);
                m_uploading.reset();
                continue;
            }
            if (!uploadStep(renderer, u, deadline)) break;
            requested.erase(u.key);
            if (u.far) {
                m_far.emplace(u.key, std::move(u.gpu));
            } else {
                if (const auto f = m_far.find(u.key); f != m_far.end()) {
                    SceneryVisuals::destroyChunk(renderer, f->second);
                    m_far.erase(f);
                }
                m_loaded.emplace(u.key, std::move(u.gpu));
            }
            m_uploading.reset();
            continue;
        }
        if (done.empty() || te::nowSeconds() > deadline) break;
        Done d = std::move(done.front());
        done.pop_front();
        if (!wanted(d.key, d.far, at)) {
            (d.far ? m_farRequested : m_requested).erase(d.key);
            continue;
        }
        m_uploading = Uploading{d.key, d.far, std::move(d.build), std::move(d.track), {}, 0};
    }
    if (!done.empty()) {
        std::lock_guard lock(m_mutex);
        for (Done& d : done) m_done.push_front(std::move(d));
    }
}

bool SceneryStreamer::uploadStep(te::render::Renderer& renderer, Uploading& u, double deadline) {
    while (u.next < u.build.meshes.size()) {
        m_visuals->uploadMesh(renderer, u.build.meshes[u.next++], u.gpu);
        if (te::nowSeconds() > deadline) return false;
    }
    if (u.next == u.build.meshes.size()) {
        ++u.next;
        m_trackVisuals->uploadChunk(renderer, u.track, u.gpu.meshes, u.gpu.sets);
        if (te::nowSeconds() > deadline) return false;
    }
    m_visuals->uploadInstances(renderer, u.build, u.gpu);
    return true;
}

bool SceneryStreamer::ready(const glm::dvec3& at, double radius) const {
    if (!m_store) return true;
    const int x0 = ChunkStore::cell(at.x - radius), x1 = ChunkStore::cell(at.x + radius);
    const int z0 = ChunkStore::cell(at.z - radius), z1 = ChunkStore::cell(at.z + radius);
    for (int cx = x0; cx <= x1; ++cx) {
        for (int cz = z0; cz <= z1; ++cz) {
            if (chunkDistance(cx, cz, at) <= radius && !m_loaded.contains(ChunkStore::key(cx, cz))) return false;
        }
    }
    return true;
}

float SceneryStreamer::readyFraction(const glm::dvec3& at, double radius) const {
    if (!m_store) return 1.f;
    int total = 0, done = 0;
    const int x0 = ChunkStore::cell(at.x - radius), x1 = ChunkStore::cell(at.x + radius);
    const int z0 = ChunkStore::cell(at.z - radius), z1 = ChunkStore::cell(at.z + radius);
    for (int cx = x0; cx <= x1; ++cx) {
        for (int cz = z0; cz <= z1; ++cz) {
            if (chunkDistance(cx, cz, at) > radius) continue;
            ++total;
            if (m_loaded.contains(ChunkStore::key(cx, cz))) ++done;
        }
    }
    return total == 0 ? 1.f : static_cast<float>(done) / static_cast<float>(total);
}

} // namespace game
