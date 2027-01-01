// Linux / Raspberry Pi adapter. The DSP, clip buffers and HTTP API are the
// same translation units as the firmware. Uses only POSIX sockets and C++17.
#include "wavefield/api.hpp"
#include "scenes.hpp"

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

namespace {
wf::Storage storage;
wf::Engine engine(storage);
wf::Api api(engine);
std::mutex audio;
std::atomic_bool running{true};

bool sendAll(int fd, const void* data, size_t count) {
    auto src = static_cast<const uint8_t*>(data);
    while (count) {
        const auto n = send(fd, src, count, MSG_NOSIGNAL);
        if (n <= 0) return false;
        src += n;
        count -= n;
    }
    return true;
}

bool parseUnsigned(const std::string& s, unsigned& n) {
    const auto end = s.data() + s.size();
    const auto parsed = std::from_chars(s.data(), end, n);
    return parsed.ec == std::errc{} && parsed.ptr == end;
}

// Deliberately small HTTP/1 adapter for local operation. Accept one bounded
// request per socket, no pipelining, chunked requests or filesystem access.
void serve(int fd, uint8_t* scratch) {
    timeval timeout{3, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    std::string req;
    auto receive = [&]() {
        char buf[2048];
        auto n = recv(fd, buf, sizeof(buf), 0);
        if (n <= 0 || req.size() + n > 16384 || std::memchr(buf, 0, n)) return false;
        req.append(buf, n);
        return true;
    };
    size_t end;
    while ((end = req.find("\r\n\r\n")) == std::string::npos)
        if (!receive()) return;
    const size_t first = req.find(' '), second = req.find(' ', first + 1);
    size_t next = req.find("\r\n");
    if (first >= second || second >= next) return;
    const auto method = req.substr(0, first), uri = req.substr(first + 1, second - first - 1);
    unsigned length = 0;
    bool control = false;
    while (next < end) {
        const size_t start = next + 2;
        next = req.find("\r\n", start);
        const size_t colon = req.find(':', start);
        if (colon >= next) return;
        auto name = req.substr(start, colon - start);
        for (char& c : name) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        size_t value = colon + 1;
        while (value < next && (req[value] == ' ' || req[value] == '\t')) ++value;
        const auto text = req.substr(value, next - value);
        if (name == "content-length" && (!parseUnsigned(text, length) || length >= 64)) return;
        if (name == "transfer-encoding") return;
        if (name == "x-wavefield" && text == "1") control = true;
    }
    while (req.size() < end + 4 + length) if (!receive()) return;
    const auto body = req.substr(end + 4, length);
    wf::Response response;
    {
        std::lock_guard<std::mutex> lock(audio);
        response = api.dispatch(method.c_str(), uri.c_str(), body.c_str(), control, scratch);
    }
    char header[512];
    const int bytes = std::snprintf(header, sizeof(header),
        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n%s"
        "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
        response.code, response.code == 200 ? "OK" : "Error", response.type, response.length,
        response.compressed ? "Content-Encoding: gzip\r\n" : "");
    if (sendAll(fd, header, bytes)) sendAll(fd, response.data, response.length);
}

void worker(int listener) {
    std::array<uint8_t, wf::wavCapacity> scratch;
    while (running) {
        const int fd = accept(listener, nullptr, nullptr);
        if (fd < 0) continue;
        serve(fd, scratch.data());
        close(fd);
    }
}

void generate(wf::Scene& scene) {
    int16_t input[wf::hop];
    std::lock_guard<std::mutex> lock(audio);
    scene.render(engine.source(), input);
    engine.process(input);
}
} // namespace

int main(int argc, char** argv) {
    const char* address = "127.0.0.1";
    unsigned port = 3000;
    bool pcm = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg(argv[i]);
        if (arg == "--stdin") pcm = true;
        else if (arg == "--bind" && i+1 < argc) address = argv[++i];
        else if (arg == "--port" && i+1 < argc && parseUnsigned(argv[++i], port) &&
                 port > 0 && port <= 65535) continue;
        else {
            std::fprintf(stderr, "Usage: %s [--stdin] [--bind IPv4] [--port 1..65535]\n", argv[0]);
            return 2;
        }
    }
    sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(port);
    if (inet_pton(AF_INET, address, &sa.sin_addr) != 1) return 2;
    const int listener = socket(AF_INET, SOCK_STREAM, 0);
    const int yes = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    if (bind(listener, reinterpret_cast<sockaddr*>(&sa), sizeof(sa)) || listen(listener, 12)) {
        perror("Cannot open HTTP listener");
        return 1;
    }
    wf::Scene scene;
    engine.discontinuity(pcm ? wf::Pcm : wf::Forest);
    if (!pcm) for (unsigned i = 0; i < wf::historyFrames; ++i) generate(scene);
    std::array<std::thread, 4> workers;
    for (auto& w : workers) w = std::thread(worker, listener);
    std::fprintf(stderr, "Wavefield on http://%s:%u/ (%s)\n", address, port,
                 pcm ? "16 kHz mono PCM stdin" : "synthesized demo");
    if (pcm) {
        int16_t input[wf::hop];
        while (std::fread(input, 2, wf::hop, stdin) == wf::hop) {
            std::lock_guard<std::mutex> lock(audio);
            engine.process(input);
        }
    } else {
        using namespace std::chrono;
        auto due = steady_clock::now();
        while (running) {
            due += microseconds(1000000 * wf::hop / wf::sampleRate);
            std::this_thread::sleep_until(due);
            generate(scene);
            if (steady_clock::now() > due + seconds(1)) due = steady_clock::now();
        }
    }
    running = false;
    shutdown(listener, SHUT_RDWR);
    for (auto& w : workers) w.join();
    close(listener);
    return std::ferror(stdin) ? 1 : 0;
}
