#include "te/osm/osm_data.hpp"

#include <charconv>
#include <cstdio>
#include <format>
#include <unordered_map>

namespace te::osm {
namespace {

// Minimal JSON reader: enough for Overpass answers and GeoJSON polygons.
class Json {
public:
    explicit Json(std::string_view text) : m_p(text.data()), m_end(text.data() + text.size()) {}

    [[nodiscard]] bool failed() const noexcept { return m_failed; }
    void fail() noexcept { m_failed = true; }

    void ws() noexcept {
        while (m_p < m_end && (*m_p == ' ' || *m_p == '\n' || *m_p == '\r' || *m_p == '\t')) ++m_p;
    }
    [[nodiscard]] char peek() noexcept {
        ws();
        return m_p < m_end ? *m_p : '\0';
    }
    bool eat(char c) noexcept {
        if (peek() != c) return false;
        ++m_p;
        return true;
    }
    void expect(char c) noexcept {
        if (!eat(c)) fail();
    }

    // Iterates object members: calls f(key) positioned at the value; f must consume the value.
    template <typename F>
    void object(F&& f) {
        expect('{');
        if (eat('}')) return;
        std::string key;
        while (!m_failed) {
            string(key);
            expect(':');
            if (m_failed) return;
            f(key);
            if (eat(',')) continue;
            expect('}');
            return;
        }
    }
    template <typename F>
    void array(F&& f) {
        expect('[');
        if (eat(']')) return;
        while (!m_failed) {
            f();
            if (eat(',')) continue;
            expect(']');
            return;
        }
    }

    void string(std::string& out) {
        out.clear();
        if (!eat('"')) {
            fail();
            return;
        }
        while (m_p < m_end && *m_p != '"') {
            const char c = *m_p++;
            if (c != '\\') {
                out += c;
                continue;
            }
            if (m_p >= m_end) break;
            const char e = *m_p++;
            switch (e) {
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'u': {
                unsigned cp = hex4();
                if (cp >= 0xD800 && cp < 0xDC00 && m_p + 1 < m_end && m_p[0] == '\\' && m_p[1] == 'u') {
                    m_p += 2;
                    const unsigned lo = hex4();
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                }
                utf8(cp, out);
                break;
            }
            default: out += e; break;
            }
        }
        if (m_p >= m_end) {
            fail();
            return;
        }
        ++m_p;
    }
    double number() {
        ws();
        double v = 0.0;
        const auto r = std::from_chars(m_p, m_end, v);
        if (r.ec != std::errc{}) {
            fail();
            return 0.0;
        }
        m_p = r.ptr;
        return v;
    }
    i64 integer() {
        ws();
        i64 v = 0;
        const auto r = std::from_chars(m_p, m_end, v);
        if (r.ec != std::errc{}) {
            fail();
            return 0;
        }
        m_p = r.ptr;
        if (m_p < m_end && (*m_p == '.' || *m_p == 'e' || *m_p == 'E')) {
            double d = 0.0;
            const auto r2 = std::from_chars(r.ptr, m_end, d);
            if (r2.ec == std::errc{}) m_p = r2.ptr;
        }
        return v;
    }
    // A scalar as text (string as is, number/bool/null as written); containers are skipped.
    void scalarText(std::string& out) {
        const char c = peek();
        if (c == '"') {
            string(out);
            return;
        }
        out.clear();
        if (c == '{' || c == '[') {
            skip();
            return;
        }
        while (m_p < m_end && *m_p != ',' && *m_p != '}' && *m_p != ']' && *m_p != ' ' && *m_p != '\n' && *m_p != '\r' &&
               *m_p != '\t') {
            out += *m_p++;
        }
    }
    void skip() {
        const char c = peek();
        if (c == '{') {
            object([this](const std::string&) { skip(); });
        } else if (c == '[') {
            array([this] { skip(); });
        } else if (c == '"') {
            std::string s;
            string(s);
        } else {
            while (m_p < m_end && *m_p != ',' && *m_p != '}' && *m_p != ']') ++m_p;
        }
    }

private:
    unsigned hex4() noexcept {
        unsigned v = 0;
        for (int i = 0; i < 4 && m_p < m_end; ++i, ++m_p) {
            const char h = *m_p;
            v <<= 4;
            if (h >= '0' && h <= '9') v |= static_cast<unsigned>(h - '0');
            else if (h >= 'a' && h <= 'f') v |= static_cast<unsigned>(h - 'a' + 10);
            else if (h >= 'A' && h <= 'F') v |= static_cast<unsigned>(h - 'A' + 10);
        }
        return v;
    }
    static void utf8(unsigned cp, std::string& out) {
        if (cp < 0x80) {
            out += static_cast<char>(cp);
        } else if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }

    const char* m_p;
    const char* m_end;
    bool m_failed = false;
};

ElementType typeOf(std::string_view s) noexcept {
    if (s == "way") return ElementType::Way;
    if (s == "relation") return ElementType::Relation;
    return ElementType::Node;
}

} // namespace

Result<bool> parseOverpassJson(std::string_view text, OsmData& out) {
    Json j(text);
    bool found = false;
    std::string scratch;
    j.object([&](const std::string& key) {
        if (key != "elements") {
            j.skip();
            return;
        }
        found = true;
        j.array([&] {
            Element el;
            j.object([&](const std::string& k) {
                if (k == "type") {
                    j.string(scratch);
                    el.type = typeOf(scratch);
                } else if (k == "id") {
                    el.id = j.integer();
                } else if (k == "lat") {
                    el.lat = j.number();
                    el.hasPos = true;
                } else if (k == "lon") {
                    el.lon = j.number();
                } else if (k == "tags") {
                    j.object([&](const std::string& tk) {
                        std::string v;
                        j.scalarText(v);
                        el.tags.emplace_back(tk, std::move(v));
                    });
                } else if (k == "nodes") {
                    j.array([&] { el.nodes.push_back(j.integer()); });
                } else if (k == "members") {
                    el.hasMembers = true;
                    j.array([&] {
                        Member m;
                        j.object([&](const std::string& mk) {
                            if (mk == "type") {
                                j.string(scratch);
                                m.type = typeOf(scratch);
                            } else if (mk == "ref") {
                                m.ref = j.integer();
                            } else if (mk == "role") {
                                j.string(m.role);
                            } else {
                                j.skip();
                            }
                        });
                        el.members.push_back(std::move(m));
                    });
                } else {
                    j.skip();
                }
            });
            out.elements.push_back(std::move(el));
        });
    });
    if (j.failed()) return Error{"bad JSON"};
    if (!found) return Error{"no \"elements\" (not an Overpass answer)"};
    return true;
}

Result<OsmData> loadOsmFiles(std::span<const std::filesystem::path> paths) {
    OsmData data;
    for (const auto& path : paths) {
        auto text = readMaybeGzip(path);
        if (!text) return text.error();
        auto r = parseOverpassJson(text.value(), data);
        if (!r) return Error{path.filename().string() + ": " + r.error().message};
    }
    mergeElements(data);
    return data;
}

void mergeElements(OsmData& data) {
    struct Key {
        ElementType type;
        i64 id;
        bool operator==(const Key&) const = default;
    };
    struct KeyHash {
        usize operator()(const Key& k) const noexcept {
            return std::hash<i64>{}(k.id) ^ (static_cast<usize>(k.type) << 61);
        }
    };
    std::unordered_map<Key, usize, KeyHash> index;
    index.reserve(data.elements.size());
    std::vector<Element> out;
    out.reserve(data.elements.size());
    for (Element& el : data.elements) {
        const auto [it, fresh] = index.try_emplace(Key{el.type, el.id}, out.size());
        if (fresh) {
            out.push_back(std::move(el));
            continue;
        }
        Element& old = out[it->second];
        for (auto& kv : el.tags) {
            if (!old.hasTag(kv.first)) old.tags.push_back(std::move(kv));
        }
        if (!old.hasPos && el.hasPos) {
            old.hasPos = true;
            old.lat = el.lat;
            old.lon = el.lon;
        }
        if (old.nodes.empty()) old.nodes = std::move(el.nodes);
        if (!old.hasMembers && el.hasMembers) {
            old.members = std::move(el.members);
            old.hasMembers = true;
        }
    }
    data.elements = std::move(out);
}

// ---------------------------------------------------------------- GeoJSON

namespace {

struct JVal {
    enum Kind : u8 { Null, Num, Str, Arr, Obj } kind = Null;
    double num = 0.0;
    std::string str;
    std::vector<JVal> arr;
    std::vector<std::string> keys;
    std::vector<JVal> vals;
    [[nodiscard]] const JVal* get(std::string_view k) const {
        for (usize i = 0; i < keys.size(); ++i) {
            if (keys[i] == k) return &vals[i];
        }
        return nullptr;
    }
    [[nodiscard]] std::string_view text(std::string_view k) const {
        const JVal* v = get(k);
        return v && v->kind == Str ? std::string_view(v->str) : std::string_view();
    }
};

void readValue(Json& j, JVal& v, int depth) {
    if (depth > 64) {
        j.fail();
        return;
    }
    const char c = j.peek();
    if (c == '{') {
        v.kind = JVal::Obj;
        j.object([&](const std::string& k) {
            v.keys.push_back(k);
            v.vals.emplace_back();
            readValue(j, v.vals.back(), depth + 1);
        });
    } else if (c == '[') {
        v.kind = JVal::Arr;
        j.array([&] {
            v.arr.emplace_back();
            readValue(j, v.arr.back(), depth + 1);
        });
    } else if (c == '"') {
        v.kind = JVal::Str;
        j.string(v.str);
    } else if (c == '-' || (c >= '0' && c <= '9')) {
        v.kind = JVal::Num;
        v.num = j.number();
    } else {
        std::string word;
        j.scalarText(word);
        v.kind = JVal::Null;
    }
}

const JVal* findPolygon(const JVal& g, const JVal** props) {
    const std::string_view type = g.text("type");
    if (type == "FeatureCollection") {
        const JVal* fs = g.get("features");
        if (!fs) return nullptr;
        for (const JVal& f : fs->arr) {
            const JVal* geom = f.get("geometry");
            if (!geom) continue;
            const std::string_view t = geom->text("type");
            if (t == "Polygon" || t == "MultiPolygon") return findPolygon(f, props);
        }
        return nullptr;
    }
    if (type == "Feature") {
        *props = g.get("properties");
        const JVal* geom = g.get("geometry");
        return geom ? findPolygon(*geom, props) : nullptr;
    }
    if (type == "Polygon" || type == "MultiPolygon") return &g;
    return nullptr;
}

} // namespace

Result<PolygonFile> parsePolygonGeoJson(std::string_view text) {
    Json j(text);
    JVal root;
    readValue(j, root, 0);
    if (j.failed()) return Error{"bad GeoJSON"};
    const JVal* props = nullptr;
    const JVal* g = findPolygon(root, &props);
    if (!g) return Error{"no Polygon in GeoJSON"};
    const JVal* coords = g->get("coordinates");
    if (!coords || coords->arr.empty()) return Error{"polygon without coordinates"};
    if (g->text("type") == "MultiPolygon") coords = &coords->arr[0];
    if (coords->arr.empty()) return Error{"polygon without coordinates"};
    PolygonFile out;
    for (const JVal& p : coords->arr[0].arr) {
        if (p.arr.size() < 2) return Error{"bad polygon point"};
        out.lonLat.emplace_back(p.arr[0].num, p.arr[1].num);
    }
    if (props && props->kind == JVal::Obj) {
        out.name = std::string(props->text("name"));
        if (const JVal* ex = props->get("exits"); ex && ex->kind == JVal::Obj) {
            for (usize i = 0; i < ex->keys.size(); ++i) out.exits.emplace_back(ex->keys[i], ex->vals[i].str);
        }
    }
    if (out.lonLat.size() > 1 && out.lonLat.front() == out.lonLat.back()) out.lonLat.pop_back();
    if (out.lonLat.size() < 3) return Error{"polygon needs at least 3 points"};
    return out;
}

Result<PolygonFile> loadPolygonGeoJson(const std::filesystem::path& path) {
    auto text = readMaybeGzip(path);
    if (!text) return text.error();
    auto r = parsePolygonGeoJson(text.value());
    if (!r) return Error{path.filename().string() + ": " + r.error().message};
    return r;
}

namespace {
std::string jsonString(std::string_view s) {
    std::string o = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (static_cast<unsigned char>(c) < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof buf, "\\u%04x", static_cast<unsigned>(c));
            o += buf;
            continue;
        }
        o += c;
    }
    return o + "\"";
}
} // namespace

std::string formatPolygonGeoJson(const PolygonFile& polygon) {
    std::string props = "\"name\": " + jsonString(polygon.name);
    if (!polygon.exits.empty()) {
        props += ", \"exits\": {";
        for (usize i = 0; i < polygon.exits.size(); ++i) {
            if (i) props += ", ";
            props += jsonString(polygon.exits[i].first) + ": " + jsonString(polygon.exits[i].second);
        }
        props += "}";
    }
    std::string coords;
    for (usize i = 0; i <= polygon.lonLat.size(); ++i) {
        const auto& p = polygon.lonLat[i % polygon.lonLat.size()];
        if (i) coords += ", ";
        coords += std::format("[{:.7f}, {:.7f}]", p.first, p.second);
    }
    return std::format("{{\"type\": \"FeatureCollection\", \"features\": [{{\"type\": \"Feature\", \"properties\": {{{}}}, "
                       "\"geometry\": {{\"type\": \"Polygon\", \"coordinates\": [[{}]]}}}}]}}\n",
                       props, coords);
}

} // namespace te::osm
