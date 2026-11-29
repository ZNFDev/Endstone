#include "core/Nbt.hpp"

#include <cstring>
#include <fstream>
#include <iterator>

namespace mc {

// ============================================================================ DEFLATE (RFC 1951)
namespace {

struct BitReader {
    const uint8_t* p;
    const uint8_t* end;
    uint32_t bits = 0;
    int count = 0;
    bool overrun = false;
    int need(int n) {
        while (count < n) {
            if (p >= end) { overrun = true; return 0; }
            bits |= static_cast<uint32_t>(*p++) << count;
            count += 8;
        }
        const int v = static_cast<int>(bits & ((1u << n) - 1));
        bits >>= n;
        count -= n;
        return v;
    }
    void alignByte() { bits = 0; count = 0; }
};

struct Huffman {
    uint16_t counts[16] = {};
    uint16_t symbols[320] = {};
    void build(const uint8_t* lengths, int n) {
        std::memset(counts, 0, sizeof(counts));
        for (int i = 0; i < n; ++i) counts[lengths[i]]++;
        counts[0] = 0;
        uint16_t offs[16] = {};
        for (int i = 1; i < 16; ++i) offs[i] = offs[i - 1] + counts[i - 1];
        for (int i = 0; i < n; ++i)
            if (lengths[i]) symbols[offs[lengths[i]]++] = static_cast<uint16_t>(i);
    }
    int decode(BitReader& br) const {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len < 16; ++len) {
            code |= br.need(1);
            if (br.overrun) return -1;
            const int count = counts[len];
            if (code - count < first) return symbols[index + (code - first)];
            index += count;
            first += count;
            first <<= 1;
            code <<= 1;
        }
        return -1;
    }
};

const uint16_t kLenBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
const uint8_t kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
const uint16_t kDistBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
const uint8_t kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

bool inflateRaw(const uint8_t* data, size_t size, std::vector<uint8_t>& out) {
    BitReader br{data, data + size};
    for (;;) {
        const int final = br.need(1);
        const int type = br.need(2);
        if (br.overrun) return false;
        if (type == 0) {  // stored
            br.alignByte();
            if (br.end - br.p < 4) return false;
            const int len = br.p[0] | (br.p[1] << 8);
            br.p += 4;
            if (br.end - br.p < len) return false;
            out.insert(out.end(), br.p, br.p + len);
            br.p += len;
        } else if (type == 1 || type == 2) {
            Huffman lit, dist;
            uint8_t lengths[320] = {};
            if (type == 1) {
                for (int i = 0; i < 144; ++i) lengths[i] = 8;
                for (int i = 144; i < 256; ++i) lengths[i] = 9;
                for (int i = 256; i < 280; ++i) lengths[i] = 7;
                for (int i = 280; i < 288; ++i) lengths[i] = 8;
                lit.build(lengths, 288);
                for (int i = 0; i < 30; ++i) lengths[i] = 5;
                dist.build(lengths, 30);
            } else {
                const int hlit = br.need(5) + 257, hdist = br.need(5) + 1, hclen = br.need(4) + 4;
                static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
                uint8_t cl[19] = {};
                for (int i = 0; i < hclen; ++i) cl[order[i]] = static_cast<uint8_t>(br.need(3));
                Huffman clh;
                clh.build(cl, 19);
                int n = 0;
                while (n < hlit + hdist) {
                    const int sym = clh.decode(br);
                    if (sym < 0) return false;
                    if (sym < 16) { lengths[n++] = static_cast<uint8_t>(sym); continue; }
                    int rep = 0;
                    uint8_t val = 0;
                    if (sym == 16) { if (n == 0) return false; val = lengths[n - 1]; rep = 3 + br.need(2); }
                    else if (sym == 17) rep = 3 + br.need(3);
                    else rep = 11 + br.need(7);
                    if (n + rep > hlit + hdist) return false;
                    while (rep--) lengths[n++] = val;
                }
                lit.build(lengths, hlit);
                dist.build(lengths + hlit, hdist);
            }
            for (;;) {
                const int sym = lit.decode(br);
                if (sym < 0) return false;
                if (sym < 256) { out.push_back(static_cast<uint8_t>(sym)); continue; }
                if (sym == 256) break;
                const int li = sym - 257;
                if (li >= 29) return false;
                const int len = kLenBase[li] + br.need(kLenExtra[li]);
                const int ds = dist.decode(br);
                if (ds < 0 || ds >= 30) return false;
                const size_t d = kDistBase[ds] + br.need(kDistExtra[ds]);
                if (br.overrun || d > out.size()) return false;
                const size_t from = out.size() - d;
                for (int k = 0; k < len; ++k) out.push_back(out[from + k]);
            }
        } else {
            return false;
        }
        if (final) return true;
    }
}

}  // namespace

bool inflateData(const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
    out.clear();
    if (in.size() >= 18 && in[0] == 0x1f && in[1] == 0x8b) {  // gzip
        const uint8_t flags = in[3];
        size_t pos = 10;
        if (flags & 4) { if (pos + 2 > in.size()) return false; pos += 2 + (in[pos] | (in[pos + 1] << 8)); }
        if (flags & 8) { while (pos < in.size() && in[pos]) ++pos; ++pos; }
        if (flags & 16) { while (pos < in.size() && in[pos]) ++pos; ++pos; }
        if (flags & 2) pos += 2;
        if (pos >= in.size()) return false;
        return inflateRaw(in.data() + pos, in.size() - pos, out);
    }
    if (in.size() >= 2 && (in[0] & 0x0f) == 8 && ((in[0] << 8) | in[1]) % 31 == 0)  // zlib
        return inflateRaw(in.data() + 2, in.size() - 2, out);
    return inflateRaw(in.data(), in.size(), out);
}

// ============================================================================ NBT
namespace {

struct Reader {
    const uint8_t* p;
    const uint8_t* end;
    bool bad = false;
    bool has(size_t n) { if (static_cast<size_t>(end - p) < n) { bad = true; return false; } return true; }
    int64_t be(int bytes) {
        if (!has(static_cast<size_t>(bytes))) return 0;
        uint64_t v = 0;
        for (int k = 0; k < bytes; ++k) v = (v << 8) | *p++;
        // sign-extend
        if (bytes < 8 && (v >> (bytes * 8 - 1)) & 1) v |= ~0ull << (bytes * 8);
        return static_cast<int64_t>(v);
    }
    std::string str() {
        const int len = static_cast<int>(be(2) & 0xFFFF);
        if (!has(static_cast<size_t>(len))) return {};
        std::string s(reinterpret_cast<const char*>(p), static_cast<size_t>(len));
        p += len;
        return s;
    }
    void payload(Nbt& n, Nbt::Type t, int depth) {
        n.type = t;
        if (bad || depth > 512) { bad = true; return; }
        switch (t) {
            case Nbt::Byte: n.i = be(1); break;
            case Nbt::Short: n.i = be(2); break;
            case Nbt::Int: n.i = be(4); break;
            case Nbt::Long: n.i = be(8); break;
            case Nbt::Float: { const uint32_t u = static_cast<uint32_t>(be(4)); float f; std::memcpy(&f, &u, 4); n.d = f; break; }
            case Nbt::Double: { const uint64_t u = static_cast<uint64_t>(be(8)); double v; std::memcpy(&v, &u, 8); n.d = v; break; }
            case Nbt::String: n.s = str(); break;
            case Nbt::ByteArray: case Nbt::IntArray: case Nbt::LongArray: {
                const int64_t len = be(4);
                const int w = t == Nbt::ByteArray ? 1 : t == Nbt::IntArray ? 4 : 8;
                if (len < 0 || !has(static_cast<size_t>(len) * w)) { bad = true; return; }
                n.arr.reserve(static_cast<size_t>(len));
                for (int64_t k = 0; k < len; ++k) n.arr.push_back(be(w));
                break;
            }
            case Nbt::List: {
                n.listType = static_cast<Nbt::Type>(be(1));
                const int64_t len = be(4);
                if (len < 0 || len > (end - p)) { if (len > 0) bad = true; return; }
                n.list.resize(static_cast<size_t>(len));
                for (auto& item : n.list) payload(item, n.listType, depth + 1);
                break;
            }
            case Nbt::Compound:
                for (;;) {
                    if (!has(1)) return;
                    const Nbt::Type ct = static_cast<Nbt::Type>(*p++);
                    if (ct == Nbt::End) break;
                    if (ct > Nbt::LongArray) { bad = true; return; }
                    std::string key = str();
                    n.compound.emplace_back(std::move(key), Nbt{});
                    payload(n.compound.back().second, ct, depth + 1);
                    if (bad) return;
                }
                break;
            default: bad = true;
        }
    }
};

}  // namespace

Nbt Nbt::parse(const std::vector<uint8_t>& data) {
    Reader r{data.data(), data.data() + data.size()};
    if (!r.has(1) || data[0] != Compound) return {};
    ++r.p;
    r.str();  // root name
    Nbt root;
    r.payload(root, Compound, 0);
    if (r.bad) return {};
    return root;
}

Nbt Nbt::load(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    std::vector<uint8_t> raw((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (raw.size() >= 2 && raw[0] == 0x1f && raw[1] == 0x8b) {
        std::vector<uint8_t> out;
        if (!inflateData(raw, out)) return {};
        return parse(out);
    }
    return parse(raw);
}

}  // namespace mc
