#include "wavefield/api.hpp"
#include "web_asset.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace wf {
namespace {
Response message(int code, const char* text) {
    return {code, "text/plain", reinterpret_cast<const uint8_t*>(text), std::strlen(text)};
}

bool number(const char* text, uint32_t& out) {
    out = 0;
    if (!*text) return false;
    for (; *text; ++text) {
        if (*text < '0' || *text > '9') return false;
        const unsigned digit = *text - '0';
        if (out > (UINT32_MAX - digit) / 10) return false;
        out = 10 * out + digit;
    }
    return true;
}

bool starts(const char* text, const char* prefix) {
    return std::strncmp(text, prefix, std::strlen(prefix)) == 0;
}
}

Response Api::status(uint8_t* scratch) {
    char* const json = reinterpret_cast<char*>(scratch);
    const Engine& e = engine_;
    // Fixed keys and numeric values only. 8 clip records occupy under 1 KiB.
    int n = std::snprintf(json, 2048,
        "{\"source\":%u,\"seconds\":%llu,\"armed\":%s,\"threshold\":%d,"
        "\"pending\":%u,\"waiting\":%s,\"buffered\":%u,\"errors\":%u,\"clips\":[",
        static_cast<unsigned>(e.source()), static_cast<unsigned long long>(e.elapsed()/sampleRate),
        e.armed() ? "true" : "false", e.threshold(), static_cast<unsigned>(e.pending()),
        e.waiting() ? "true" : "false", e.buffered(), static_cast<unsigned>(inputErrors_));
    for (unsigned i = 0; i < e.count(); ++i) {
        const Clip& c = e.at(i);
        n += std::snprintf(json + n, 2048 - n,
            "%s{\"id\":%u,\"source\":%u,\"auto\":%s,\"end\":%llu}",
            i ? "," : "", static_cast<unsigned>(c.id), static_cast<unsigned>(c.source),
            c.automatic ? "true" : "false",
            static_cast<unsigned long long>(c.endSample / sampleRate));
    }
    json[n++] = ']';
    json[n++] = '}';
    return {200, "application/json", scratch, static_cast<size_t>(n)};
}

Response Api::control(const char* body, uint8_t* scratch) {
    uint32_t value;
    if (std::strcmp(body, "save") == 0) {
        if (!engine_.save()) return message(409, "Still filling the six-second buffer");
    } else if (std::strcmp(body, "auto-set") == 0) {
        if (!engine_.autoSet()) return message(409, "Wait for three seconds of audio and no active trigger");
    } else if (starts(body, "trigger=") && (body[8] == '0' || body[8] == '1') &&
               starts(body + 9, ",-") && number(body + 11, value) && value <= 60) {
        if (!engine_.trigger(body[8] == '1', -static_cast<int>(value)))
            return message(400, "Invalid threshold");
    } else if (starts(body, "delete=") && number(body + 7, value)) {
        if (!engine_.erase(value)) return message(404, "Clip no longer available");
    } else if (engine_.source() >= Forest && starts(body, "source=") &&
               number(body + 7, value) && value >= Forest && value <= Machine) {
        if (value != engine_.source()) engine_.discontinuity(value);
    } else {
        return message(400, "Invalid control");
    }
    return status(scratch);
}

Response Api::dispatch(const char* method, const char* uri, const char* body,
                       bool controlHeader, uint8_t* scratch) {
    if (std::strcmp(method, "POST") == 0 && std::strcmp(uri, "/api/control") == 0) {
        if (!controlHeader) return message(403, "Missing X-Wavefield");
        return control(body, scratch);
    }
    if (std::strcmp(method, "GET") != 0) return message(405, "Unsupported method");
    if (std::strcmp(uri, "/") == 0)
        return {200, "text/html; charset=utf-8", webAsset, sizeof(webAsset), true};
    if (std::strcmp(uri, "/api/status") == 0) return status(scratch);
    uint32_t value;
    if (starts(uri, "/api/frames?after=") && number(uri + 18, value)) {
        constexpr size_t batch = 12 + 128 * sizeof(Frame);
        static_assert(batch <= wavCapacity, "Scratch space");
        return {200, "application/octet-stream", scratch, engine_.frames(value, scratch, batch)};
    }
    if (starts(uri, "/api/clip?id=") && number(uri + 13, value)) {
        const Clip* c = engine_.clip(value);
        if (c) return {200, "audio/wav", scratch, makeWav(*c, scratch, wavCapacity)};
        return message(404, "Clip no longer available");
    }
    return message(404, "Not found");
}
} // namespace wf
