#pragma once
// Tiny bounded binary stream used by the world save files. Little-endian, host float/double layout, no external
// dependencies. Reads fail closed: once out of bounds every subsequent read returns zero and good() stays false.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace mc::saveio {

class Writer {
public:
    std::vector<uint8_t> bytes;

    void raw(const void* p, size_t n) {
        const auto* b = static_cast<const uint8_t*>(p);
        bytes.insert(bytes.end(), b, b + n);
    }
    void u8(uint8_t v) { bytes.push_back(v); }
    void u16(uint16_t v) { raw(&v, 2); }
    void u32(uint32_t v) { raw(&v, 4); }
    void i32(int32_t v) { u32(static_cast<uint32_t>(v)); }
    void i64(int64_t v) { u64(static_cast<uint64_t>(v)); }
    void u64(uint64_t v) { raw(&v, 8); }
    void f32(float v) { raw(&v, 4); }
    void f64(double v) { raw(&v, 8); }
    void boolean(bool v) { u8(v ? 1 : 0); }
    void str(const std::string& s) {
        u32(static_cast<uint32_t>(s.size()));
        raw(s.data(), s.size());
    }
    bool writeFile(const std::string& path) const {
        const std::string tmp = path + ".tmp";
        FILE* f = std::fopen(tmp.c_str(), "wb");
        if (!f) return false;
        const bool ok = bytes.empty() || std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
        std::fclose(f);
        if (!ok) { std::remove(tmp.c_str()); return false; }
        std::remove(path.c_str());
        return std::rename(tmp.c_str(), path.c_str()) == 0;
    }
};

class Reader {
public:
    const uint8_t* data = nullptr;
    size_t size = 0, pos = 0;
    bool ok = true;

    Reader() = default;
    Reader(const std::vector<uint8_t>& b) : data(b.data()), size(b.size()) {}
    Reader(const uint8_t* p, size_t n) : data(p), size(n) {}

    bool good() const { return ok; }
    void raw(void* p, size_t n) {
        if (!ok || pos + n > size) { ok = false; if (p) std::memset(p, 0, n); return; }
        std::memcpy(p, data + pos, n);
        pos += n;
    }
    uint8_t u8() { uint8_t v = 0; raw(&v, 1); return v; }
    uint16_t u16() { uint16_t v = 0; raw(&v, 2); return v; }
    uint32_t u32() { uint32_t v = 0; raw(&v, 4); return v; }
    int32_t i32() { return static_cast<int32_t>(u32()); }
    uint64_t u64() { uint64_t v = 0; raw(&v, 8); return v; }
    int64_t i64() { return static_cast<int64_t>(u64()); }
    float f32() { float v = 0; raw(&v, 4); return v; }
    double f64() { double v = 0; raw(&v, 8); return v; }
    bool boolean() { return u8() != 0; }
    std::string str() {
        const uint32_t n = u32();
        if (!ok || n > size - pos) { ok = false; return {}; }
        std::string s(reinterpret_cast<const char*>(data + pos), n);
        pos += n;
        return s;
    }
    bool readFile(const std::string& path, std::vector<uint8_t>& out) {
        FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) return false;
        uint8_t buf[8192];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) out.insert(out.end(), buf, buf + n);
        const bool okRead = std::ferror(f) == 0;
        std::fclose(f);
        if (!okRead) return false;
        data = out.data(); size = out.size(); pos = 0; ok = true;
        return true;
    }
};

}  // namespace mc::saveio
