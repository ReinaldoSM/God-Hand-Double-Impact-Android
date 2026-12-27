// God Hand Double Impact | Morebs | GPL-3.0
// Native equivalent of tools/models/coop_preview.py. Only the user's local cache
// contains the resulting geometry, poses and texture atlas.
#pragma once
#include "kamite/mot_sample.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
namespace kamite::coop_preview
{
using Bytes = std::vector<uint8_t>;
inline void require(bool ok)
{
    if (!ok)
        throw std::runtime_error("Invalid preview data");
}
struct Block
{
    std::span<const uint8_t> data;
    template <class T> T get(size_t pos) const
    {
        require(pos <= data.size() && sizeof(T) <= data.size() - pos);
        T t;
        std::memcpy(&t, data.data() + pos, sizeof t);
        return t;
    }
    unsigned u(size_t p) const
    {
        return get<uint32_t>(p);
    }
    unsigned h(size_t p) const
    {
        return get<uint16_t>(p);
    }
    unsigned b(size_t p) const
    {
        return get<uint8_t>(p);
    }
    Block at(size_t pos) const
    {
        require(pos < data.size());
        return {data.subspan(pos)};
    }
    Block entry(unsigned i, bool texture = false) const
    {
        auto n = u(texture ? 4 : 0), table = texture ? 16u : 4u;
        require(i < n && n < 4096);
        auto start = u(table + 4 * i);
        size_t end = data.size();
        for (unsigned j = 0; j < n; ++j)
        {
            auto p = u(table + 4 * j);
            if (p > start && p < end)
                end = p;
        }
        require(start >= table + 4 * n && start < end);
        return {data.subspan(start, end - start)};
    }
};
struct V
{
    float x, y, z;
    V operator+(V p) const
    {
        return {x + p.x, y + p.y, z + p.z};
    }
    V operator-(V p) const
    {
        return {x - p.x, y - p.y, z - p.z};
    }
    V operator*(float s) const
    {
        return {x * s, y * s, z * s};
    }
    float dot(V p) const
    {
        return x * p.x + y * p.y + z * p.z;
    }
    V cross(V p) const
    {
        return {y * p.z - z * p.y, z * p.x - x * p.z, x * p.y - y * p.x};
    }
    float length() const
    {
        return std::sqrt(dot(*this));
    }
    V unit() const
    {
        return *this * (1.f / std::max(length(), 1e-10f));
    }
};
struct Mat
{
    float m[3][3]{};
    V operator*(V p) const
    {
        auto row = [&](int i) { return m[i][0] * p.x + m[i][1] * p.y + m[i][2] * p.z; };
        return {row(0), row(1), row(2)};
    }
    Mat operator*(const Mat &p) const
    {
        Mat out;
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 3; j++)
                for (int k = 0; k < 3; k++)
                    out.m[i][j] += m[i][k] * p.m[k][j];
        return out;
    }
    Mat aim(V local, V desired) const
    {
        V a = (*this) * local.unit(), b = desired.unit(), v = a.cross(b);
        float s = v.length(), c = a.dot(b);
        if (s < 1e-8f)
            return *this;
        V axis = v.unit();
        Mat out;
        for (int i = 0; i < 3; i++)
        {
            V col{m[0][i], m[1][i], m[2][i]};
            V rot = col * c + v.cross(col) + axis * ((1 - c) * axis.dot(col));
            out.m[0][i] = rot.x;
            out.m[1][i] = rot.y;
            out.m[2][i] = rot.z;
        }
        return out;
    }
};
struct Bone
{
    V offset, rest, position;
    int parent;
    Mat local, world;
};
struct Rig
{
    std::vector<Bone> bones;
    Block motion;
    void read(Block model, int id)
    {
        auto node = model.at(model.u(16));
        auto m = model.at(size_t(int64_t(model.u(16)) + node.get<int32_t>(0)));
        auto n = m.h(8);
        require(n >= 25 && n <= 256);
        auto table = m.at(m.u(4));
        bones.resize(n);
        for (unsigned i = 0; i < n; i++)
        {
            auto &bone = bones[i];
            unsigned j = (id == 4 && i == 28) ? 29 : i;
            bone.offset = table.get<V>(16 * j);
            bone.parent = table.get<int16_t>(16 * j + 14);
            require(bone.parent < int(i));
            bone.rest = bone.offset;
            if (bone.parent >= 0)
                bone.rest = bone.rest + bones[bone.parent].rest;
        }
    }
    bool sample(unsigned i, unsigned ch, float t, float &value) const
    {
        return mot_sample::sample(motion.data.data(), motion.data.size(), i, ch, t, value);
    }
    void animate(float t)
    {
        for (unsigned i = 0; i < bones.size(); i++)
        {
            auto &b = bones[i];
            float angles[3]{};
            for (int k = 0; k < 3; k++)
                sample(i, k + 3, t, angles[k]);
            mot_sample::eulerMatrix(angles, b.local.m);
            b.position = b.offset;
            b.world = b.local;
            if (!i)
            {
                sample(0, 0, t, b.position.x);
                sample(0, 1, t, b.position.y);
                sample(0, 2, t, b.position.z);
            }
            if (b.parent >= 0)
            {
                auto &p = bones[b.parent];
                b.world = p.world * b.local;
                b.position = p.position + p.world * b.offset;
            }
        }
        // Two-link leg IK. The idle motion keys the ankle in model coordinates.
        for (int i : {18, 22})
        {
            V goal{};
            if (!sample(i + 2, 0, t, goal.x))
                continue;
            sample(i + 2, 1, t, goal.y);
            sample(i + 2, 2, t, goal.z);
            auto &hip = bones[i], &knee = bones[i + 1], &foot = bones[i + 2];
            float a = knee.offset.length(), b = foot.offset.length();
            require(a > .001f && b > .001f);
            V diff = goal - hip.position, dir = diff.unit();
            float len = std::clamp(diff.length(), .0001f, a + b - .00001f);
            auto project = [&](V p) { return p - dir * p.dot(dir); };
            V pole = project(knee.position - hip.position);
            if (pole.length() < 1e-6f)
                pole = project(hip.world * V{0, 0, 1});
            float c = std::clamp((a * a + len * len - b * b) / (2 * a * len), -1.f, 1.f);
            knee.position = hip.position + dir * (a * c) + pole.unit() * (a * std::sqrt(1 - c * c));
            foot.position = hip.position + dir * len;
            hip.world = hip.world.aim(knee.offset, knee.position - hip.position);
            knee.world = hip.world.aim(foot.offset, foot.position - knee.position);
            foot.world = knee.world * foot.local;
            for (auto &child : bones)
                if (child.parent == i + 2)
                {
                    child.position = foot.position + foot.world * child.offset;
                    child.world = foot.world * child.local;
                }
        }
    }
};
// PS2 GS layout from tools/models/xavier/gametex.py (chihuahua MIT, Anas Rin).
inline constexpr unsigned block32[] = {0, 1, 4,  5,  16, 17, 20, 21, 2,  3,  6,  7,  18, 19, 22, 23,
                                       8, 9, 12, 13, 24, 25, 28, 29, 10, 11, 14, 15, 26, 27, 30, 31};
inline constexpr unsigned columnWord32[] = {0, 1, 4, 5, 8, 9, 12, 13, 2, 3, 6, 7, 10, 11, 14, 15};
inline constexpr unsigned Block4[] = {0,  2,  8,  10, 1,  3,  9,  11, 4,  6,  12, 14, 5,  7,  13, 15,
                                      16, 18, 24, 26, 17, 19, 25, 27, 20, 22, 28, 30, 21, 23, 29, 31};
inline constexpr unsigned ColumnWord4[] = {
    0, 1,  4,  5,  8,  9,  12, 13, 0,  1,  4,  5,  8,  9,  12, 13, 0,  1,  4,  5,  8,  9,  12, 13, 0,  1,  4,  5,  8,
    9, 12, 13, 2,  3,  6,  7,  10, 11, 14, 15, 2,  3,  6,  7,  10, 11, 14, 15, 2,  3,  6,  7,  10, 11, 14, 15, 2,  3,
    6, 7,  10, 11, 14, 15, 8,  9,  12, 13, 0,  1,  4,  5,  8,  9,  12, 13, 0,  1,  4,  5,  8,  9,  12, 13, 0,  1,  4,
    5, 8,  9,  12, 13, 0,  1,  4,  5,  10, 11, 14, 15, 2,  3,  6,  7,  10, 11, 14, 15, 2,  3,  6,  7,  10, 11, 14, 15,
    2, 3,  6,  7,  10, 11, 14, 15, 2,  3,  6,  7,  8,  9,  12, 13, 0,  1,  4,  5,  8,  9,  12, 13, 0,  1,  4,  5,  8,
    9, 12, 13, 0,  1,  4,  5,  8,  9,  12, 13, 0,  1,  4,  5,  10, 11, 14, 15, 2,  3,  6,  7,  10, 11, 14, 15, 2,  3,
    6, 7,  10, 11, 14, 15, 2,  3,  6,  7,  10, 11, 14, 15, 2,  3,  6,  7,  0,  1,  4,  5,  8,  9,  12, 13, 0,  1,  4,
    5, 8,  9,  12, 13, 0,  1,  4,  5,  8,  9,  12, 13, 0,  1,  4,  5,  8,  9,  12, 13, 2,  3,  6,  7,  10, 11, 14, 15,
    2, 3,  6,  7,  10, 11, 14, 15, 2,  3,  6,  7,  10, 11, 14, 15, 2,  3,  6,  7,  10, 11, 14, 15};
inline constexpr unsigned ColumnByte4[] = {0, 0, 0, 0, 0, 0, 0, 0, 2, 2, 2, 2, 2, 2, 2, 2, 4, 4, 4, 4, 4, 4, 4, 4, 6, 6,
                                           6, 6, 6, 6, 6, 6, 0, 0, 0, 0, 0, 0, 0, 0, 2, 2, 2, 2, 2, 2, 2, 2, 4, 4, 4, 4,
                                           4, 4, 4, 4, 6, 6, 6, 6, 6, 6, 6, 6, 1, 1, 1, 1, 1, 1, 1, 1, 3, 3, 3, 3, 3, 3,
                                           3, 3, 5, 5, 5, 5, 5, 5, 5, 5, 7, 7, 7, 7, 7, 7, 7, 7, 1, 1, 1, 1, 1, 1, 1, 1,
                                           3, 3, 3, 3, 3, 3, 3, 3, 5, 5, 5, 5, 5, 5, 5, 5, 7, 7, 7, 7, 7, 7, 7, 7};
inline constexpr unsigned columnWord8[] = {
    0, 1, 4,  5,  8, 9, 12, 13, 0, 1, 4,  5,  8, 9, 12, 13, 2,  3,  6,  7,  10, 11, 14, 15, 2,  3,  6,  7,  10, 11, 14, 15,
    8, 9, 12, 13, 0, 1, 4,  5,  8, 9, 12, 13, 0, 1, 4,  5,  10, 11, 14, 15, 2,  3,  6,  7,  10, 11, 14, 15, 2,  3,  6,  7,
    8, 9, 12, 13, 0, 1, 4,  5,  8, 9, 12, 13, 0, 1, 4,  5,  10, 11, 14, 15, 2,  3,  6,  7,  10, 11, 14, 15, 2,  3,  6,  7,
    0, 1, 4,  5,  8, 9, 12, 13, 0, 1, 4,  5,  8, 9, 12, 13, 2,  3,  6,  7,  10, 11, 14, 15, 2,  3,  6,  7,  10, 11, 14, 15};
inline constexpr unsigned columnByte8[] = {0, 0, 0, 0, 0, 0, 0, 0, 2, 2, 2, 2, 2, 2, 2, 2, 0, 0, 0, 0, 0, 0,
                                           0, 0, 2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 3, 3, 3, 3,
                                           3, 3, 3, 3, 1, 1, 1, 1, 1, 1, 1, 1, 3, 3, 3, 3, 3, 3, 3, 3};
inline void tile(Block t, unsigned slot, std::vector<uint32_t> &atlas)
{
    unsigned type = t.b(35), w = t.h(36), h = t.h(38);
    require((type == 4 || type == 5) && w && h && w <= 512 && h <= 512 && slot < 16);
    auto pixels = t.at(16 + t.h(28));
    auto pal = pixels.at(t.u(24));
    bool four = type == 4;
    unsigned size = w * h / (four ? 2 : 1);
    require(t.u(24) >= size && t.u(20) >= (four ? 64u : 1024u));
    std::vector<uint8_t> mem(size);
    bool sw = w >= 128 && h >= 128;
    if (sw)
    {
        require(w % 128 == 0 && h % 128 == 0);
        for (unsigned y = 0; y < h / (four ? 4 : 2); y++)
            for (unsigned x = 0; x < w / 2; x++)
            {
                unsigned page = x / 64 + y / 32 * (w / 128);
                unsigned block = block32[x % 64 / 8 + y % 32 / 8 * 8];
                unsigned word = page * 2048 + 64 * block + y % 8 / 2 * 16 + columnWord32[x % 8 + y % 2 * 8];
                require(word * 4 + 4 <= size);
                auto v = pixels.u((y * w / 2 + x) * 4);
                std::memcpy(mem.data() + word * 4, &v, 4);
            }
    }
    std::vector<uint32_t> rgba(w * h);
    for (unsigned y = 0; y < h; y++)
        for (unsigned x = 0; x < w; x++)
        {
            unsigned index = y * w + x;
            if (sw)
            {
                unsigned page = x / 128 + y / (four ? 128 : 64) * (w / 128);
                unsigned block = four ? Block4[x % 128 / 32 + y % 128 / 16 * 4] : block32[x % 128 / 16 + y % 64 / 16 * 8];
                unsigned col = y % 16 / 4;
                unsigned offset = page * 2048 + block * 64 + col * 16;
                if (four)
                {
                    unsigned j = x % 32 + y % 4 * 32;
                    index = (offset + ColumnWord4[col % 2 * 128 + j]) * 8 + ColumnByte4[j];
                }
                else
                {
                    unsigned j = x % 16 + y % 4 * 16;
                    index = (offset + columnWord8[col % 2 * 64 + j]) * 4 + columnByte8[j];
                }
            }
            unsigned off = four ? index / 2 : index;
            unsigned v = sw ? mem.at(off) : pixels.b(off);
            if (four)
                v = (v >> (index % 2 * 4)) & 15;
            else
                v = (v & ~24u) | ((v & 8) << 1) | ((v & 16) >> 1);
            auto color = pal.u(v * 4);
            rgba[y * w + x] = (color & 0xffffff) | (std::min(255u, (color >> 24) * 2) << 24);
        }
    // Filter in premultiplied alpha so transparent edges don't bleed.
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 256; x++)
        {
            float u = (x + .5f) * w / 256 - .5f, v = (y + .5f) * h / 256 - .5f;
            int left = int(std::floor(u)), top = int(std::floor(v));
            float alpha = 0, rgb[3]{};
            for (int j = 0; j < 2; j++)
                for (int k = 0; k < 2; k++)
                {
                    auto color = rgba[std::clamp(top + j, 0, int(h) - 1) * w + std::clamp(left + k, 0, int(w) - 1)];
                    float a = float(color >> 24) * (1 - std::abs(v - top - j)) * (1 - std::abs(u - left - k));
                    alpha += a;
                    for (int c = 0; c < 3; c++)
                        rgb[c] += a * ((color >> (8 * c)) & 255);
                }
            uint32_t out = unsigned(alpha + .5f) << 24;
            if (alpha > 0)
                for (int c = 0; c < 3; c++)
                    out |= unsigned(rgb[c] / alpha + .5f) << (8 * c);
            atlas[(slot / 4 * 256 + y) * 1024 + slot % 4 * 256 + x] = out;
        }
}
struct Vertex
{
    V pos;
    unsigned joints[3]{};
    float weights[3]{};
};
struct Mesh
{
    int id;
    Rig rig;
    std::vector<uint32_t> atlas = std::vector<uint32_t>(1024 * 1024);
    unsigned slots = 0;
    std::vector<Vertex> vertices;
    std::vector<float> uv;
    std::vector<uint16_t> indices;
    void add(Block file, bool coat)
    {
        auto model = file.entry(coat ? 0 : 1), textures = file.entry(coat ? 1 : 0);
        if (!coat)
        {
            rig.read(model, id);
            rig.motion = file.entry((id==5 || id==6) && file.u(0)>618 ? 618 : 9);
        }
        std::array<int, 256> materials;
        materials.fill(-1);
        require(model.u(8) <= 128);
        for (unsigned i = 0; i < model.u(8); i++)
        {
            auto no = model.u(16 + 4 * i);
            auto node = model.at(no);
            std::string name;
            for (int k = 8; k < 16 && node.b(k); k++)
                name += char(node.b(k));
            if (id == 6 && name == "s_wand") continue;
            if (!coat && ((id == 2 && name == "GH_00") || (id == 4 && name.starts_with("GH")) || name == "hat" ||
                          ((name.starts_with("LH_") || name.starts_with("RH_")) && !name.ends_with("00"))))
                continue;
            auto m = model.at(size_t(int64_t(no) + node.get<int32_t>(0)));
            require(m.h(10) < 1024);
            for (unsigned j = 0; j < m.h(10); j++)
            {
                auto vb = m.at(m.u(32 + 4 * j));
                if (!vb.h(20) || (!coat && !vb.u(16)))
                    continue;
                auto &mat = materials.at(vb.h(22));
                if (mat < 0)
                {
                    mat = int(slots++);
                    tile(textures.entry(vb.h(22), true), mat, atlas);
                }
                unsigned base = unsigned(vertices.size());
                require(base + vb.h(20) <= 10000);
                auto pos = vb.at(vb.u(0)), coords = vb.at(vb.u(8)), weights = vb.at(vb.u(16));
                for (unsigned k = 0; k < vb.h(20); k++)
                {
                    auto coord = [&](int d) { return std::clamp(float(d) / 4096.f, 0.f, 1.f); };
                    uv.push_back((mat % 4 * 256 + 1 + 254 * coord(coords.get<int16_t>(k * 4))) / 1024.f);
                    uv.push_back((mat / 4 * 256 + 1 + 254 * coord(4096 + coords.get<int16_t>(k * 4 + 2))) / 1024.f);
                    Vertex v{pos.get<V>(k * 16)};
                    if (coat)
                    {
                        float hem = std::clamp((1.10f - v.pos.y) / .72f, 0.f, 1.f);
                        v.joints[0] = 17;
                        v.joints[1] = v.pos.x < 0 ? 18 : 22;
                        v.weights[0] = 1 - .23f * hem;
                        v.weights[1] = .23f * hem;
                        if (id == 3 || id == 11)
                        {
                            v.pos.x *= 1 + .55f * hem;
                            v.pos.z = v.pos.z * (1 + .33f * hem) - .055f * hem;
                        }
                        else if(id!=0)
                        {
                            v.pos.x = v.pos.x * (1 + .68f * hem) - .115f * hem * hem;
                            v.pos.z -= .17f * hem;
                        }
                    }
                    else
                    {
                        float total = 0;
                        for (int l = 0; l < 3; l++)
                        {
                            unsigned w = weights.b(k * 8 + 4 + l);
                            v.joints[l] = w ? weights.b(k * 8 + 1 + l) / 4 : 0;
                            require(v.joints[l] < rig.bones.size());
                            total += w;
                            v.weights[l] = float(w);
                        }
                        for (auto &w : v.weights)
                            w /= std::max(1.f, total);
                    }
                    vertices.push_back(v);
                    auto flag = pos.u(k * 16 + 12);
                    if (k >= 2 && flag != 0x8000)
                    {
                        unsigned n = base + k;
                        indices.insert(indices.end(),
                                       {uint16_t(n - (flag ? 1 : 2)), uint16_t(n - (flag ? 2 : 1)), uint16_t(n)});
                    }
                }
            }
        }
    }
    void bake(std::ostream &out, const Bytes &body, const Bytes &coat)
    {
        add(Block{body}, false);
        unsigned cloth = unsigned(vertices.size()), seam = unsigned(indices.size());
        if ((id != 2 && id < 4) || id==11)
            add(Block{coat}, true);
        auto mot = rig.motion.data;
        require(mot_sample::valid(mot.data(), mot.size()));
        unsigned frames = 2 * (mot_sample::frames(mot.data()) - 1);
        require(cloth && seam && frames && frames <= 240 && indices.size() <= 18000);
        auto write = [&](auto &data) { out.write(reinterpret_cast<const char *>(data.data()), data.size() * sizeof(data[0])); };
        std::array<unsigned, 3> header{unsigned(vertices.size()), unsigned(indices.size()), frames};
        float duration = frames / 60.f;
        write(header);
        out.write(reinterpret_cast<char *>(&duration), 4);
        write(atlas);
        write(uv);
        write(indices);
        std::vector<V> pose(vertices.size());
        for (unsigned frame = 0; frame < frames; frame++)
        {
            rig.animate(frame * .5f);
            float floor = 100;
            for (unsigned n = 0; n < vertices.size(); n++)
            {
                const auto &v = vertices[n];
                V p{};
                for (int k = 0; k < 3; k++)
                    if (v.weights[k])
                    {
                        auto &bone = rig.bones[v.joints[k]];
                        p = p + (bone.world * (v.pos - bone.rest) + bone.position) * v.weights[k];
                    }
                if (n < cloth)
                    floor = std::min(floor, p.y);
                pose[n] = p;
            }
            float wave = .021f * std::sin(frame * 6.283185307f / frames);
            for (unsigned n = 0; n < pose.size(); n++)
            {
                auto &p = pose[n];
                p.y -= floor;
                if (n >= cloth)
                    p.z += wave * std::max(0.f, 1.1f - p.y);
                require(std::abs(p.x) < 8 && std::abs(p.y) < 8 && std::abs(p.z) < 8);
            }
            if(id==0){
                // Smooth clearance around the animated thighs. Preserve the front
                // opening and taper to the existing belt without splitting panels.
                for(unsigned i=cloth;i<pose.size();++i){
                    auto& v=pose[i];
                    const float w=std::clamp((1.14f-v.y)/.14f,0.f,1.f);
                    const float x=(v.x+.018f)/.205f,z=(v.z-.045f)/.300f;
                    const float radius=std::sqrt(std::sqrt(x*x*x*x+z*z*z*z));
                    if(radius>.001f && radius<1.f){
                        const float scale=1+w*(1/radius-1);
                        v.x=(v.x+.018f)*scale-.018f;
                        v.z=(v.z-.045f)*scale+.045f;
                    }
                }
            }
            write(pose);
        }
        if (id == 0 || id == 3 || id == 11)
        {
            out.write("FACE", 4);
            out.write(reinterpret_cast<char *>(&seam), 4);
        }
    }
};
// Validate both the source fingerprint and the complete payload before reuse.
inline uint64_t digest(const uint8_t *p, size_t n, uint64_t h = 14695981039346656037ULL)
{
    for (size_t i = 0; i < n; i++)
        h = (h ^ p[i]) * 1099511628211ULL;
    return h;
}
inline bool ensure(int id, const Bytes &body, const Bytes &coat)
{
    namespace fs = std::filesystem;
    const fs::path dir = "cache";
    fs::create_directories(dir);
    auto dest = dir / ("coop" + std::to_string(id) + ".mesh");
    auto tmp = dest;
    tmp += ".tmp";
    const uint64_t key = digest(coat.data(), coat.size(), digest(body.data(), body.size())) ^ (id==0?0x43500007ULL:id>=5?0x43500003ULL:0x43500001ULL);
    {
        std::ifstream in(dest, std::ios::binary | std::ios::ate);
        auto size = in.tellg();
        if (size > 4194320 && size < 40000000)
        {
            in.seekg(-16, std::ios::end);
            uint64_t tag = 0, expected = 0;
            in.read(reinterpret_cast<char *>(&tag), 8).read(reinterpret_cast<char *>(&expected), 8);
            if (in && tag == key)
            {
                in.seekg(0);
                Bytes bytes(size_t(size) - 16);
                if (in.read(reinterpret_cast<char *>(bytes.data()), bytes.size()) &&
                    digest(bytes.data(), bytes.size()) == expected)
                    return false;
            }
        }
    }
    std::ostringstream stream(std::ios::binary | std::ios::out);
    Mesh mesh{};
    mesh.id = id;
    mesh.bake(stream, body, coat);
    auto blob = stream.str();
    auto checksum = digest(reinterpret_cast<const uint8_t *>(blob.data()), blob.size());
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    out.write(blob.data(), blob.size())
        .write(reinterpret_cast<const char *>(&key), 8)
        .write(reinterpret_cast<const char *>(&checksum), 8);
    out.close();
    require(bool(out));
    fs::rename(tmp, dest);
    return true;
}
} // namespace kamite::coop_preview
