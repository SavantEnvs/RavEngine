// Fuzzes simdjson (vendored in deps/, used for engine metadata): DOM parse and walk, and the
// On Demand API over the same padded buffer.
#include <simdjson.h>
#include <cstdint>

using namespace simdjson;

static uint64_t walk(dom::element e) {
    uint64_t acc = 0;
    switch (e.type()) {
        case dom::element_type::ARRAY:
            for (auto v : dom::array(e)) acc += walk(v);
            break;
        case dom::element_type::OBJECT:
            for (auto kv : dom::object(e)) acc += kv.key.size() + walk(kv.value);
            break;
        case dom::element_type::STRING: acc += std::string_view(e).size(); break;
        case dom::element_type::INT64: acc += (uint64_t)int64_t(e); break;
        case dom::element_type::UINT64: acc += uint64_t(e); break;
        case dom::element_type::DOUBLE: acc += (double(e) != 0.0); break;
        default: break;
    }
    return acc;
}

static uint64_t walk_od(ondemand::value v) {
    uint64_t acc = 0;
    ondemand::json_type t;
    if (v.type().get(t)) return 0;
    switch (t) {
        case ondemand::json_type::array:
            for (auto x : v.get_array()) { ondemand::value c; if (x.get(c)) break; acc += walk_od(c); }
            break;
        case ondemand::json_type::object:
            for (auto f : v.get_object()) {
                std::string_view k; if (f.unescaped_key().get(k)) break;
                ondemand::value c; if (f.value().get(c)) break;
                acc += k.size() + walk_od(c);
            }
            break;
        case ondemand::json_type::string: { std::string_view s; if (!v.get_string().get(s)) acc += s.size(); break; }
        case ondemand::json_type::number: { double d; if (!v.get_double().get(d)) acc += 1; break; }
        case ondemand::json_type::boolean: { bool b; if (!v.get_bool().get(b)) acc += b; break; }
        default: break;
    }
    return acc;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    padded_string json(reinterpret_cast<const char*>(data), size);
    volatile uint64_t sink = 0;
    {
        dom::parser parser;
        dom::element doc;
        if (!parser.parse(json).get(doc)) sink = sink + walk(doc);
    }
    {
        ondemand::parser parser;
        ondemand::document doc;
        if (!parser.iterate(json).get(doc)) {
            ondemand::value v;
            if (!doc.get_value().get(v)) sink = sink + walk_od(v);
        }
    }
    return 0;
}
