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
// check_msg(ok,what)  the same three for a test that names each check by a message instead of its expression:
// require_msg         counts / throws / exits (require_exit_msg), printing "<label> oracle: <what>".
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

// The message forms: a counted failure, a thrown one and an exit, each naming the check by a message.
inline void check_msg(bool ok, const std::string& what, const char* label = TEST_LABEL) {
    if (!ok) { std::fprintf(stderr, "%s oracle: %s\n", label, what.c_str()); ++failures; }
}
inline void require_msg(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
inline void require_exit_msg(bool ok, const std::string& what, const char* label = TEST_LABEL) {
    if (!ok) { std::fprintf(stderr, "%s oracle: %s\n", label, what.c_str()); std::exit(1); }
}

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
    mutable unsigned reads = 0;

    template <class T> void put(uint64_t a, const T& v) {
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
    bool read(uint64_t a, void* out, size_t n) const {
        ++reads;
        return read_at(a, out, n);
    }
    std::function<bool(uint64_t, void*, size_t)> reader() const {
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

// A fake process memory made of blocks: block(a,n) maps n zero bytes at a, and a read or a put succeeds only when it
// lies inside one block (so a read across two neighbouring blocks fails, as it does on an unmapped gap). Used by the
// tests whose fake game lives in a few separate structures.
//   place(a,p,n)  replaces the block at a by those n bytes; put<T> writes inside a block (it throws outside any).
struct RegionMemory {
    std::map<uint64_t, std::vector<uint8_t>> blocks;
    std::vector<std::pair<uint64_t, size_t>> denied;
    mutable unsigned reads = 0;

    void block(uint64_t a, size_t n) { blocks[a].assign(n, 0); }
    void place(uint64_t a, const void* p, size_t n) {
        auto& v = blocks[a];
        v.assign(static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n);
    }
    // The bytes at [a,a+n) when one block holds them all, else nullptr.
    uint8_t* at(uint64_t a, size_t n) {
        for (auto& b : blocks)
            if (a >= b.first && a - b.first <= b.second.size() && n <= b.second.size() - (a - b.first)) return b.second.data() + (a - b.first);
        return nullptr;
    }
    const uint8_t* at(uint64_t a, size_t n) const { return const_cast<RegionMemory*>(this)->at(a, n); }
    template <class T> void put(uint64_t a, const T& v) {
        auto* p = at(a, sizeof v);
        if (!p) throw std::out_of_range("RegionMemory::put outside every block");
        std::memcpy(p, &v, sizeof v);
    }
    template <class T> T get(uint64_t a) const {
        T v{};
        if (auto* p = at(a, sizeof v)) std::memcpy(&v, p, sizeof v);
        return v;
    }
    void deny(uint64_t a, size_t n) { denied.emplace_back(a, n); }
    bool read(uint64_t a, void* out, size_t n) const {
        ++reads;
        for (const auto& d : denied) if (a < d.first + d.second && d.first < a + n) return false;
        auto* p = at(a, n);
        if (!p) return false;
        std::memcpy(out, p, n);
        return true;
    }
    // A write that lies inside one block; false (nothing written) otherwise.
    bool write(uint64_t a, const void* in, size_t n) {
        auto* p = at(a, n);
        if (!p) return false;
        std::memcpy(p, in, n);
        return true;
    }
    std::function<bool(uint64_t, void*, size_t)> reader() const {
        return [this](uint64_t a, void* p, size_t n) { return read(a, p, n); };
    }
};

// A fake process memory over one flat array: `size` zero bytes from `base`, readable and writable everywhere inside
// (unwritten bytes read as zero, a read outside fails). window(from,to,at) maps the offsets [from,to) from base to
// `at` in the array, for the game's globals that sit far above the image's low part.
struct FlatMemory {
    uint64_t base;
    std::vector<uint8_t> bytes;
    std::vector<std::pair<uint64_t, size_t>> denied;
    mutable unsigned reads = 0;
    uint64_t win_from = 0, win_to = 0, win_at = 0;

    FlatMemory(uint64_t base_, size_t size) : base(base_), bytes(size) {}
    void window(uint64_t from, uint64_t to, uint64_t at) { win_from = from; win_to = to; win_at = at; }
    uint64_t off(uint64_t a) const {
        const uint64_t o = a - base;
        return o >= win_from && o < win_to ? o - win_from + win_at : o;
    }
    template <class T> void put(uint64_t a, const T& v) { std::memcpy(bytes.data() + off(a), &v, sizeof v); }
    void put_bytes(uint64_t a, const void* p, size_t n) { std::memcpy(bytes.data() + off(a), p, n); }
    template <class T> T get(uint64_t a) const {
        T v;
        std::memcpy(&v, bytes.data() + off(a), sizeof v);
        return v;
    }
    void deny(uint64_t a, size_t n) { denied.emplace_back(a, n); }
    bool read(uint64_t a, void* out, size_t n) const {
        ++reads;
        if (a < base) return false;
        const uint64_t o = off(a);
        if (o > bytes.size() || n > bytes.size() - o) return false;
        for (const auto& d : denied) if (a < d.first + d.second && d.first < a + n) return false;
        std::memcpy(out, bytes.data() + o, n);
        return true;
    }
    std::function<bool(uint64_t, void*, size_t)> reader() const {
        return [this](uint64_t a, void* p, size_t n) { return read(a, p, n); };
    }
};

}  // namespace testsup
