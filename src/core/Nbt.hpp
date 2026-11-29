#pragma once
// Named Binary Tag reader (the data pack's structure templates), with a small built-in gzip/DEFLATE decoder so the
// project keeps zero dependencies besides raylib.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace mc {

// Inflates a gzip (.nbt) or zlib stream, or raw DEFLATE data. Returns false on corrupt input.
bool inflateData(const std::vector<uint8_t>& in, std::vector<uint8_t>& out);

struct Nbt {
    enum Type : uint8_t { End = 0, Byte, Short, Int, Long, Float, Double, ByteArray, String, List, Compound, IntArray, LongArray };
    Type type = End;
    int64_t i = 0;            // Byte / Short / Int / Long
    double d = 0.0;           // Float / Double
    std::string s;            // String
    std::vector<Nbt> list;    // List items
    Type listType = End;
    std::vector<std::pair<std::string, Nbt>> compound;
    std::vector<int64_t> arr;  // ByteArray / IntArray / LongArray

    const Nbt* find(const std::string& key) const {
        for (const auto& [k, v] : compound)
            if (k == key) return &v;
        return nullptr;
    }
    const Nbt& operator[](const std::string& key) const {
        static const Nbt kEnd;
        const Nbt* n = find(key);
        return n ? *n : kEnd;
    }
    int asInt(int def = 0) const { return (type >= Byte && type <= Long) ? static_cast<int>(i) : (type == Float || type == Double) ? static_cast<int>(d) : def; }
    double asDouble(double def = 0.0) const { return (type == Float || type == Double) ? d : (type >= Byte && type <= Long) ? static_cast<double>(i) : def; }

    // Parses an uncompressed NBT root (a named compound). Returns an End tag on error.
    static Nbt parse(const std::vector<uint8_t>& data);
    // Reads a file, gunzips it if needed and parses it.
    static Nbt load(const std::string& path);
};

}  // namespace mc
