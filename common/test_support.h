// Shared support for the game-free C++ tests of every tree (mod, world server, launcher, redirect, core, common): the
// CHECK macros and the failure counter, a temp folder, write_file, little-endian puts and one fake process memory.
// A test includes this header instead of defining its own copy; tools/check_shared.py fails when a test defines CHECK,
// a failure counter, a temp folder or a fake memory of its own again.
//
//     #include "../common/test_support.h"
//     int main(){ ...CHECK(x);... return failures?1:0; }
//
// CHECK(...)          counts a failure, prints it to stderr as "<label> oracle: <expression> (line N)" and goes on.
//                     The label is TEST_LABEL (define it before the include; the mutant runners that look for a
//                     particular "<label> oracle:" in stderr need it) or the test's file name.
// REQUIRE(...)        throws std::runtime_error at the first failure (a test whose main catches it and reports).
// REQUIRE_EXIT(...)   prints the failure and exits with status 1 at once.
// failures            the count CHECK keeps; the test returns it (or 1 when it is not zero).
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

#ifndef TEST_LABEL
#define TEST_LABEL __FILE__
#endif

inline unsigned failures = 0;

#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,TEST_LABEL " oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
#define REQUIRE(...) do{if(!(__VA_ARGS__))throw std::runtime_error(std::string(TEST_LABEL " oracle: ")+#__VA_ARGS__+" (line "+std::to_string(__LINE__)+")");}while(0)
#define REQUIRE_EXIT(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,TEST_LABEL " oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);std::exit(1);}}while(0)

namespace testsup {

// Writes `text` to `path` (binary), making the folders above it.
inline void write_file(const std::filesystem::path& path, const std::string& text) {
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write(text.data(), std::streamsize(text.size()));
}

// Reads a whole file; empty when it cannot be read.
inline std::string read_file(const std::filesystem::path& path) {
    std::ifstream f(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

// A fresh folder under the system's temp folder, removed (with everything in it) when the object goes away.
struct TempDir {
    std::filesystem::path path;
    explicit TempDir(const std::string& name = "test") {
        static unsigned counter = 0;
#ifdef _WIN32
        const long pid = long(_getpid());
#else
        const long pid = long(::getpid());
#endif
        path = std::filesystem::temp_directory_path() / ("openstrand-" + name + "-" + std::to_string(pid) + "-" + std::to_string(counter++));
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
        std::filesystem::create_directories(path, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    ~TempDir() { std::error_code ec; std::filesystem::remove_all(path, ec); }
    operator const std::filesystem::path&() const { return path; }
    std::filesystem::path operator/(const std::string& part) const { return path / part; }
};

// Appends the low `n` bytes of `v`, least significant first.
inline void put_le(std::vector<uint8_t>& out, uint64_t v, int n) { for (int i = 0; i < n; ++i) out.push_back(uint8_t(v >> (8 * i))); }
inline void put_le(std::string& out, uint64_t v, int n) { for (int i = 0; i < n; ++i) out += char(uint8_t(v >> (8 * i))); }

// A fake process memory: bytes at addresses, read the way the mod reads the game (a missing byte fails the read).
//   put(a,v)          writes a value; zero(a,n) writes zero bytes; get<T>(a) reads one back (0 when missing).
//   deny(a,n)         makes every read touching [a,a+n) fail; reads counts the reads.
//   read(a,p,n)       the reader a Sampler, a DebugRead or a std::function wraps (reader()).
// Tests that need more derive from it and add their layout.
struct Memory {
    std::map<uint64_t, uint8_t> bytes;
    std::vector<std::pair<uint64_t, size_t>> denied;
    unsigned reads = 0;

    template <class T> void put(uint64_t a, T v) {
        const auto* p = reinterpret_cast<const uint8_t*>(&v);
        for (size_t i = 0; i < sizeof v; ++i) bytes[a + i] = p[i];
    }
    void put_bytes(uint64_t a, const void* p, size_t n) {
        for (size_t i = 0; i < n; ++i) bytes[a + i] = static_cast<const uint8_t*>(p)[i];
    }
    void zero(uint64_t a, size_t n) { for (size_t i = 0; i < n; ++i) bytes[a + i] = 0; }
    template <class T> T get(uint64_t a) const {
        T v{};
        read_at(a, &v, sizeof v);
        return v;
    }
    void deny(uint64_t a, size_t n) { denied.emplace_back(a, n); }
    bool read(uint64_t a, void* out, size_t n) {
        ++reads;
        return read_at(a, out, n);
    }
    std::function<bool(uint64_t, void*, size_t)> reader() {
        return [this](uint64_t a, void* p, size_t n) { return read(a, p, n); };
    }

private:
    bool read_at(uint64_t a, void* out, size_t n) const {
        for (const auto& d : denied) if (a < d.first + d.second && d.first < a + n) return false;
        for (size_t i = 0; i < n; ++i) {
            auto f = bytes.find(a + i);
            if (f == bytes.end()) return false;
            static_cast<uint8_t*>(out)[i] = f->second;
        }
        return true;
    }
};

}  // namespace testsup
