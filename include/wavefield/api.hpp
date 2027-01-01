#pragma once

#include "wavefield/engine.hpp"
#include "wavefield/source.hpp"

namespace wf {

struct Response {
    int code;
    const char* type;
    const uint8_t* data;
    size_t length;
    bool compressed = false;
};

// dispatch() holds the caller's audio lock just long enough to take a snapshot.
// The HTTP adapter must finish sending its own scratch buffer before reusing it.
class Api {
public:
    explicit Api(Engine& engine) : engine_(engine) {}
    Response dispatch(const char* method, const char* uri, const char* body,
                      bool controlHeader, uint8_t* scratch);
    void inputError() {
        ++inputErrors_;
        engine_.discontinuity(engine_.source());
    }
private:
    Response status(uint8_t* scratch);
    Response control(const char* body, uint8_t* scratch);
    Engine& engine_;
    uint32_t inputErrors_ = 0;
};
} // namespace wf
