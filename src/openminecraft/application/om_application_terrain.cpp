#include "openminecraft-shell/om_application_terrain.hpp"

#include "openminecraft-shell/data/block/om_block_registry.hpp"
#include "openminecraft-shell/data/block/om_blockstate_registry.hpp"
#include "openminecraft/compiler/json/om_compiler_ast_builder_json.hpp"
#include "openminecraft/compiler/json/om_compiler_tokeniter_json.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <random>
#include <thread>
#include <string>
#include <unordered_map>
#include <vector>
#include <cstring>

namespace openminecraft::shell::application
{
struct OMPerlinNoise
{
    std::array<int, 512> perm = {};

    explicit OMPerlinNoise(uint32_t seed)
    {
        std::array<int, 256> p = {};
        for (int i = 0; i < 256; ++i)
        {
            p[i] = i;
        }

        std::mt19937 rng(seed);
        std::shuffle(p.begin(), p.end(), rng);

        for (int i = 0; i < 512; ++i)
        {
            perm[i] = p[i & 255];
        }
    }

    static auto fade(double t) -> double
    {
        return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
    }

    static auto lerp(double a, double b, double t) -> double
    {
        return a + t * (b - a);
    }

    static auto grad(int hash, double x, double y) -> double
    {
        switch (hash & 7)
        {
        case 0:
            return x + y;
        case 1:
            return x - y;
        case 2:
            return -x + y;
        case 3:
            return -x - y;
        case 4:
            return x;
        case 5:
            return -x;
        case 6:
            return y;
        default:
            return -y;
        }
    }

    [[nodiscard]] auto noise(double x, double y) const -> double
    {
        const int xi = static_cast<int>(std::floor(x)) & 255;
        const int yi = static_cast<int>(std::floor(y)) & 255;
        const double xf = x - std::floor(x);
        const double yf = y - std::floor(y);
        const double u = fade(xf);
        const double v = fade(yf);

        const int aa = perm[perm[xi] + yi];
        const int ab = perm[perm[xi] + yi + 1];
        const int ba = perm[perm[xi + 1] + yi];
        const int bb = perm[perm[xi + 1] + yi + 1];

        const double x1 = lerp(grad(aa, xf, yf), grad(ba, xf - 1.0, yf), u);
        const double x2 = lerp(grad(ab, xf, yf - 1.0), grad(bb, xf - 1.0, yf - 1.0), u);
        return lerp(x1, x2, v);
    }

    [[nodiscard]] auto fbm(double x, double y, int octaves) const -> double
    {
        double sum = 0.0;
        double amp = 1.0;
        double freq = 1.0;
        double norm = 0.0;

        for (int i = 0; i < octaves; ++i)
        {
            sum += amp * noise(x * freq, y * freq);
            norm += amp;
            amp *= 0.5;
            freq *= 2.0;
        }

        return sum / norm;
    }
};

struct OMPreloadInfo
{
    int64_t minChunkX = 0;
    int64_t maxChunkX = 0;
    int64_t minChunkZ = 0;
    int64_t maxChunkZ = 0;
    int64_t minSectionY = 0;
    int64_t maxSectionY = 0;
    int64_t maxBlockY = -64;
    int loaded = 0;
};

static auto preloadChunkBounds() -> OMPreloadInfo
{
    OMPreloadInfo info{};
    bool first = true;

    std::error_code ec;

    for (auto &entry : std::filesystem::directory_iterator("chunks_mapped", ec))
    {
        if (ec || !entry.is_regular_file() || entry.path().extension() != ".omc")
        {
            continue;
        }

        std::ifstream in(entry.path(), std::ios::binary);
        char header[20] = {};

        if (!in.read(header, sizeof(header)) || std::memcmp(header, "OMCH", 4) != 0)
        {
            continue;
        }

        int32_t cx = 0, cz = 0;
        uint32_t sections = 0;
        std::memcpy(&cx, header + 8, 4);
        std::memcpy(&cz, header + 12, 4);
        std::memcpy(&sections, header + 16, 4);

        const int64_t minY = -4;
        const int64_t maxY = minY + static_cast<int64_t>(sections) - 1;

        {
            std::vector<uint32_t> ids(4096);

            for (uint32_t si = 0; si < sections; ++si)
            {
                in.seekg(static_cast<std::streamoff>(20 + static_cast<size_t>(si) * (4 + 4096 * 4 + 64 * 4) + 4));
                in.read(reinterpret_cast<char *>(ids.data()), 4096 * 4);

                if (!in)
                {
                    break;
                }

                for (int i = 0; i < 4096; ++i)
                {
                    if (ids[i] != 0)
                    {
                        const int64_t y = (minY + static_cast<int64_t>(si)) * 16 + (i / 256);

                        if (y > info.maxBlockY)
                        {
                            info.maxBlockY = y;
                        }
                    }
                }
            }
        }

        if (first)
        {
            info.minChunkX = info.maxChunkX = cx;
            info.minChunkZ = info.maxChunkZ = cz;
            info.minSectionY = minY;
            info.maxSectionY = maxY;
            first = false;
        }
        else
        {
            info.minChunkX = std::min<int64_t>(info.minChunkX, cx);
            info.maxChunkX = std::max<int64_t>(info.maxChunkX, cx);
            info.minChunkZ = std::min<int64_t>(info.minChunkZ, cz);
            info.maxChunkZ = std::max<int64_t>(info.maxChunkZ, cz);
            info.maxSectionY = std::max<int64_t>(info.maxSectionY, maxY);
        }
    }

    return info;
}

static void preloadChunks(world::OMChunkManager<16> &manager, std::function<void(double)> statusReport)
{
    namespace fs = std::filesystem;

    std::unordered_map<int, std::string> tempToName;

    {
        auto in = std::make_shared<std::ifstream>("chunks_mapped/id_mapping.json");

        if (!*in)
        {
            return;
        }

        compiler::json::OMJsonAstBuilder bld(std::make_shared<compiler::json::OMJsonTokenIter>(in));
        auto doc = bld.build();

        if (doc->getMap().count("tempIdToBlock"))
        {
            for (auto &p : doc->getMap()["tempIdToBlock"]->getMap())
            {
                tempToName[std::stoi(p.first)] = p.second->getString();
            }
        }
    }

    if (tempToName.empty())
    {
        return;
    }

    auto airId0 = data::block::blockStateRegistry.id(data::block::makeBlockState("minecraft:air[]"));
    uint32_t airId;

    switch (airId0.type)
    {
    case util::Ok:
        airId = airId0.unwrap();
        break;
    case util::Err:
        return;
    }

    std::vector<uint32_t> lut;

    for (auto &p : tempToName)
    {
        if (static_cast<int>(lut.size()) <= p.first)
        {
            lut.resize(p.first + 1, airId);
        }

        auto block = data::block::blockStateRegistry.id(data::block::makeBlockState(p.second));
        switch (block.type)
        {
        case util::Ok:
            lut[p.first] = block.unwrap();
            break;
        case util::Err:
            std::fprintf(stderr, "[preload] unregistered block state '%s' (tempId=%d) -> air\n", p.second.c_str(),
                         p.first);
            lut[p.first] = airId;
            break;
        }
    }

    std::error_code ec;
    int loadedChunks = 0;
    int totChunks = 0;

    for (auto &entry : fs::directory_iterator("chunks_mapped", ec))
    {
        ++totChunks;
    }

    for (auto &entry : fs::directory_iterator("chunks_mapped", ec))
    {
        if (ec || !entry.is_regular_file() || entry.path().extension() != ".omc")
        {
            continue;
        }

        std::ifstream in(entry.path(), std::ios::binary);

        if (!in)
        {
            continue;
        }

        std::vector<char> buf((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

        if (buf.size() < 20 || std::memcmp(buf.data(), "OMCH", 4) != 0)
        {
            continue;
        }

        int32_t cx = 0, cz = 0;
        uint32_t sections = 0;
        std::memcpy(&cx, buf.data() + 8, 4);
        std::memcpy(&cz, buf.data() + 12, 4);
        std::memcpy(&sections, buf.data() + 16, 4);

        size_t off = 20;

        for (uint32_t si = 0; si < sections; ++si)
        {
            if (off + 4 + 4096 * 4 + 64 * 4 > buf.size())
            {
                break;
            }

            off += 4;

            const auto *ids = reinterpret_cast<const uint32_t *>(buf.data() + off);
            off += 4096 * 4 + 64 * 4;

            const int64_t chunkY = -4 + static_cast<int64_t>(si);
            world::OMChunk<16> cnk(cx, chunkY, cz);
            cnk.setAirId(airId);
            cnk.fill(airId);

            for (int y = 0; y < 16; ++y)
            {
                for (int z = 0; z < 16; ++z)
                {
                    for (int x = 0; x < 16; ++x)
                    {
                        const uint32_t temp = ids[y * 256 + z * 16 + x];
                        const uint32_t state = temp < lut.size() ? lut[temp] : airId;

                        if (state != airId)
                        {
                            cnk.setBlock(x, y, z, state);
                        }
                    }
                }
            }

            manager.loadChunk(cnk);
        }

        ++loadedChunks;
        statusReport(static_cast<double>(loadedChunks) / totChunks);
    }

    std::fprintf(stderr, "[preload] loaded %d chunks from chunks_mapped, tempIds=%zu\n", loadedChunks,
                 tempToName.size());
}

static auto envEnabled(const char *name) -> bool
{
    const char *value = std::getenv(name);
    return value != nullptr && value[0] != '\0' && std::strcmp(value, "0") != 0;
}

auto startupCamera() -> OMStartupCamera
{
    static const bool preloadFromDisk = envEnabled("OM_CHUNK_PRELOAD");
    constexpr int64_t worldOffsetChunks = 0;

    OMStartupCamera cam;

    if (envEnabled("OM_CHUNK_TEST"))
    {
        // Two isolated test chunks along +X, viewed from the south.
        cam.chunkX = 0;
        cam.chunkY = 1;
        cam.chunkZ = 2;
        cam.localX = 8.0f;
        cam.localY = 8.0f;
        cam.localZ = 8.0f;
        cam.yaw = 90.0f;
        cam.pitch = -25.0f;
        return cam;
    }

    if (preloadFromDisk)
    {
        // Temporary high camera; schedulePreloadCamera scans the actual bounds
        // on a worker and teleports once the result is ready.
        cam.chunkX = 0;
        cam.chunkY = 12;
        cam.chunkZ = 0;
        cam.localX = 8.0f;
        cam.localY = 0.0f;
        cam.localZ = 8.0f;
        cam.yaw = 45.0f;
        cam.pitch = -50.0f;

        if (envEnabled("OM_CAMERA_BELOW_BEDROCK"))
        {
            cam.chunkY = -5;
            cam.localY = 14.0f;
            cam.pitch = 85.0f;
        }
    }
    else
    {
        cam.chunkX = worldOffsetChunks;
        cam.chunkY = 1;
        cam.chunkZ = worldOffsetChunks;
        cam.localX = cam.localY = cam.localZ = 8.0f;
        cam.yaw = 45.0f;
        cam.pitch = -35.0f;
    }

    return cam;
}

void schedulePreloadCamera(const std::shared_ptr<::openminecraft::renderer::common::basics::OMCamera> &camera)
{
    if (!envEnabled("OM_CHUNK_PRELOAD"))
    {
        return;
    }

    std::thread([camera]() {
        const auto bounds = preloadChunkBounds();
        const int64_t centerChunkX = (bounds.minChunkX + bounds.maxChunkX + 1) / 2;
        const int64_t centerChunkZ = (bounds.minChunkZ + bounds.maxChunkZ + 1) / 2;
        const int64_t cameraY = bounds.maxBlockY + 12;
        const int64_t cameraChunkY = cameraY / 16;

        camera->setChunkPosition(centerChunkX, cameraChunkY, centerChunkZ, 8.0f,
                                 static_cast<float>(cameraY - cameraChunkY * 16), 8.0f);
        camera->setAngles(45.0f, -50.0f);

        if (envEnabled("OM_CAMERA_BELOW_BEDROCK"))
        {
            camera->setChunkPosition(camera->getPosRaw().getChunkX(), -5, camera->getPosRaw().getChunkZ(), 8.0f, 14.0f,
                                     8.0f);
            camera->setAngles(45.0f, 85.0f);
        }
    }).detach();
}

static void runChunkTestGeneration(world::OMChunkManager<16> &manager, std::function<void(double)> statusReport)
{
    using data::block::blockStateRegistry;
    using data::block::makeBlockState;

    auto stateId = [&](const std::string &raw) -> uint32_t {
        auto block = blockStateRegistry.id(makeBlockState(raw));
        switch (block.type)
        {
        case util::Ok:
            return block.unwrap();
        default:
        case util::Err:
            std::fprintf(stderr, "OM_CHUNK_TEST missing state: %s\n", raw.c_str());
            return 0;
        }
    };

    const uint32_t airId = stateId("minecraft:air[]");
    const uint32_t stoneId = stateId("minecraft:stone[]");

    auto makeChunk = [&](int64_t cx, int64_t cy, int64_t cz) {
        world::OMChunk<16> chunk(cx, cy, cz);
        chunk.setAirId(airId);
        chunk.fill(airId);
        return chunk;
    };

    auto fillFloor = [&](world::OMChunk<16> &chunk) {
        for (int x = 0; x < 16; ++x)
        {
            for (int z = 0; z < 16; ++z)
            {
                chunk.setBlock(x, 0, z, stoneId);
            }
        }
    };

    // Chunk 0: one amethyst cluster for each of the six facing values.
    {
        auto chunk = makeChunk(0, 0, 0);
        fillFloor(chunk);

        auto cluster = [&](const char *facing, int x, int y, int z) {
            chunk.setBlock(x, y, z,
                           stateId(std::string("minecraft:amethyst_cluster[facing=") + facing + ",waterlogged=false]"));
        };

        cluster("up", 4, 1, 4);

        chunk.setBlock(4, 6, 4, stoneId);
        cluster("down", 4, 5, 4);

        // facing points away from the attachment block
        chunk.setBlock(4, 4, 2, stoneId);
        cluster("north", 4, 4, 1);

        chunk.setBlock(4, 4, 6, stoneId);
        cluster("south", 4, 4, 7);

        chunk.setBlock(6, 4, 4, stoneId);
        cluster("east", 7, 4, 4);

        chunk.setBlock(2, 4, 4, stoneId);
        cluster("west", 1, 4, 4);

        manager.loadChunk(chunk);
    }

    // Chunk 1: 4 facings * 2 hinges * 2 open states.
    {
        auto chunk = makeChunk(1, 0, 0);
        fillFloor(chunk);

        const char *facings[] = {"north", "south", "east", "west"};
        const char *hinges[] = {"left", "right"};
        const char *opens[] = {"false", "true"};

        for (int fi = 0; fi < 4; ++fi)
        {
            for (int hi = 0; hi < 2; ++hi)
            {
                for (int oi = 0; oi < 2; ++oi)
                {
                    const int x = 2 + fi * 4;
                    const int z = 2 + (hi * 2 + oi) * 4;

                    for (const char *half : {"lower", "upper"})
                    {
                        std::string state = "minecraft:cherry_door[facing=";
                        state += facings[fi];
                        state += ",half=";
                        state += half;
                        state += ",hinge=";
                        state += hinges[hi];
                        state += ",open=";
                        state += opens[oi];
                        state += ",powered=false]";

                        chunk.setBlock(x, std::string(half) == "lower" ? 1 : 2, z, stateId(state));
                    }
                }
            }
        }

        manager.loadChunk(chunk);
    }

    // Chunks 2/3: every stairs state, spaced by one empty block. Each chunk
    // holds 8x8 = 64 cells, so the 80 states span two chunks.
    {
        auto chunkA = makeChunk(2, 0, 0);
        auto chunkB = makeChunk(3, 0, 0);
        fillFloor(chunkA);
        fillFloor(chunkB);

        const char *facings[] = {"north", "south", "east", "west"};
        const char *halves[] = {"top", "bottom"};
        const char *shapes[] = {"straight", "inner_left", "inner_right", "outer_left", "outer_right"};
        const char *waterlogged[] = {"true", "false"};

        int index = 0;
        for (const char *facing : facings)
        {
            for (const char *half : halves)
            {
                for (const char *shape : shapes)
                {
                    for (const char *wet : waterlogged)
                    {
                        std::string state = "minecraft:cherry_stairs[facing=";
                        state += facing;
                        state += ",half=";
                        state += half;
                        state += ",shape=";
                        state += shape;
                        state += ",waterlogged=";
                        state += wet;
                        state += "]";

                        auto &chunk = index < 64 ? chunkA : chunkB;
                        const int local = index % 64;
                        const int x = 1 + (local % 8) * 2;
                        const int z = 1 + (local / 8) * 2;
                        chunk.setBlock(x, 1, z, stateId(state));
                        ++index;
                    }
                }
            }
        }

        manager.loadChunk(chunkA);
        manager.loadChunk(chunkB);
    }

    // Chunk 4: normal standing signs, all 16 rotations and waterlogged states.
    {
        auto chunk = makeChunk(0, 0, 1);
        fillFloor(chunk);

        int index = 0;
        for (int rotation = 0; rotation < 16; ++rotation)
        {
            for (const char *wet : {"false", "true"})
            {
                std::string state = "minecraft:cherry_sign[rotation=";
                state += std::to_string(rotation);
                state += ",waterlogged=";
                state += wet;
                state += "]";

                const int x = 1 + (index % 8) * 2;
                const int z = 1 + (index / 8) * 2;
                chunk.setBlock(x, 1, z, stateId(state));
                ++index;
            }
        }

        manager.loadChunk(chunk);
    }

    // Chunk 5: hanging signs, all rotations, attached and waterlogged states.
    {
        auto chunk = makeChunk(1, 0, 1);
        fillFloor(chunk);

        int index = 0;
        for (int rotation = 0; rotation < 16; ++rotation)
        {
            for (const char *attached : {"false", "true"})
            {
                for (const char *wet : {"false", "true"})
                {
                    std::string state = "minecraft:cherry_hanging_sign[attached=";
                    state += attached;
                    state += ",rotation=";
                    state += std::to_string(rotation);
                    state += ",waterlogged=";
                    state += wet;
                    state += "]";

                    const int x = 1 + (index % 8) * 2;
                    const int z = 1 + (index / 8) * 2;
                    chunk.setBlock(x, 2, z, stateId(state));
                    ++index;
                }
            }
        }

        manager.loadChunk(chunk);
    }

    // Chunk 6: fences, all connection and waterlogged states.
    {
        auto chunk = makeChunk(2, 0, 1);
        fillFloor(chunk);

        int index = 0;
        for (const char *east : {"false", "true"})
        {
            for (const char *north : {"false", "true"})
            {
                for (const char *south : {"false", "true"})
                {
                    for (const char *west : {"false", "true"})
                    {
                        for (const char *wet : {"false", "true"})
                        {
                            std::string state = "minecraft:cherry_fence[east=";
                            state += east;
                            state += ",north=";
                            state += north;
                            state += ",south=";
                            state += south;
                            state += ",waterlogged=";
                            state += wet;
                            state += ",west=";
                            state += west;
                            state += "]";

                            const int x = 1 + (index % 8) * 2;
                            const int z = 1 + (index / 8) * 2;
                            chunk.setBlock(x, 1, z, stateId(state));
                            ++index;
                        }
                    }
                }
            }
        }

        manager.loadChunk(chunk);
    }

    // Chunk 7: fence gates, all facing/open/in_wall/powered states.
    {
        auto chunk = makeChunk(3, 0, 1);
        fillFloor(chunk);

        int index = 0;
        for (const char *facing : {"north", "south", "east", "west"})
        {
            for (const char *inWall : {"false", "true"})
            {
                for (const char *open : {"false", "true"})
                {
                    for (const char *powered : {"false", "true"})
                    {
                        std::string state = "minecraft:cherry_fence_gate[facing=";
                        state += facing;
                        state += ",in_wall=";
                        state += inWall;
                        state += ",open=";
                        state += open;
                        state += ",powered=";
                        state += powered;
                        state += "]";

                        const int x = 1 + (index % 8) * 2;
                        const int z = 1 + (index / 8) * 2;
                        chunk.setBlock(x, 1, z, stateId(state));
                        ++index;
                    }
                }
            }
        }

        manager.loadChunk(chunk);
    }

    // Chunk 8: buttons, pressure plates and rails.
    {
        auto chunk = makeChunk(0, 0, 2);
        fillFloor(chunk);
        int index = 0;

        for (const char *face : {"floor", "wall", "ceiling"})
        {
            for (const char *facing : {"north", "south", "east", "west"})
            {
                for (const char *powered : {"false", "true"})
                {
                    std::string state = "minecraft:cherry_button[face=";
                    state += face;
                    state += ",facing=";
                    state += facing;
                    state += ",powered=";
                    state += powered;
                    state += "]";
                    const int x = 1 + (index % 8) * 2;
                    const int z = 1 + (index / 8) * 2;
                    chunk.setBlock(x, 1, z, stateId(state));
                    ++index;
                }
            }
        }

        for (const char *powered : {"false", "true"})
        {
            std::string state = "minecraft:stone_pressure_plate[powered=";
            state += powered;
            state += "]";
            chunk.setBlock(1 + (index % 8) * 2, 1, 1 + (index / 8) * 2, stateId(state));
            ++index;
        }

        for (const char *shape : {"north_south", "east_west", "ascending_east", "ascending_west", "ascending_north",
                                  "ascending_south", "south_east", "south_west", "north_west", "north_east"})
        {
            for (const char *wet : {"false", "true"})
            {
                std::string state = "minecraft:rail[shape=";
                state += shape;
                state += ",waterlogged=";
                state += wet;
                state += "]";
                const int x = 1 + (index % 8) * 2;
                const int z = 1 + (index / 8) * 2;
                chunk.setBlock(x, 1, z, stateId(state));
                ++index;
            }
        }

        manager.loadChunk(chunk);
    }

    // Chunk 9: shelves.
    {
        auto chunk = makeChunk(1, 0, 2);
        fillFloor(chunk);
        int index = 0;

        for (const char *facing : {"north", "south", "east", "west"})
        {
            for (const char *side : {"unconnected", "right", "center", "left"})
            {
                for (const char *powered : {"false", "true"})
                {
                    for (const char *wet : {"false", "true"})
                    {
                        std::string state = "minecraft:cherry_shelf[facing=";
                        state += facing;
                        state += ",powered=";
                        state += powered;
                        state += ",side_chain=";
                        state += side;
                        state += ",waterlogged=";
                        state += wet;
                        state += "]";
                        const int x = 1 + (index % 8) * 2;
                        const int z = 1 + (index / 8) * 2;
                        chunk.setBlock(x, 1, z, stateId(state));
                        ++index;
                    }
                }
            }
        }

        manager.loadChunk(chunk);
    }

    // Chunk 10: big dripleaf and stems.
    {
        auto chunk = makeChunk(2, 0, 2);
        fillFloor(chunk);
        int index = 0;

        for (const char *facing : {"north", "south", "east", "west"})
        {
            for (const char *tilt : {"none", "unstable", "partial", "full"})
            {
                for (const char *wet : {"false", "true"})
                {
                    std::string state = "minecraft:big_dripleaf[facing=";
                    state += facing;
                    state += ",tilt=";
                    state += tilt;
                    state += ",waterlogged=";
                    state += wet;
                    state += "]";
                    const int x = 1 + (index % 8) * 2;
                    const int z = 1 + (index / 8) * 2;
                    chunk.setBlock(x, 1, z, stateId(state));
                    ++index;
                }
            }
        }

        for (const char *facing : {"north", "south", "east", "west"})
        {
            for (const char *wet : {"false", "true"})
            {
                std::string state = "minecraft:big_dripleaf_stem[facing=";
                state += facing;
                state += ",waterlogged=";
                state += wet;
                state += "]";
                const int x = 1 + (index % 8) * 2;
                const int z = 1 + (index / 8) * 2;
                chunk.setBlock(x, 1, z, stateId(state));
                ++index;
            }
        }

        manager.loadChunk(chunk);
    }

    // Chunk 11: plants and other non-cube blocks.
    {
        auto chunk = makeChunk(3, 0, 2);
        fillFloor(chunk);
        int index = 0;

        auto place = [&](const std::string &state) {
            const int x = 1 + (index % 8) * 2;
            const int z = 1 + (index / 8) * 2;
            chunk.setBlock(x, 1, z, stateId(state));
            ++index;
        };

        // Double-height plant: lower and upper occupy the same X/Z column.
        chunk.setBlock(1, 1, 1, stateId("minecraft:tall_grass[half=lower]"));
        chunk.setBlock(1, 2, 1, stateId("minecraft:tall_grass[half=upper]"));
        ++index;

        place("minecraft:azalea[]");
        place("minecraft:brown_mushroom[]");
        place("minecraft:amethyst_cluster[facing=up,waterlogged=false]");

        manager.loadChunk(chunk);
    }

    statusReport(1.0);
}

void runTerrainGeneration(world::OMChunkManager<16> &manager, std::atomic<bool> &stopProducing,
                          std::function<void(double)> statusReport)
{
    static const bool preloadFromDisk = envEnabled("OM_CHUNK_PRELOAD");
    constexpr int64_t worldOffsetChunks = 0;

    if (envEnabled("OM_CHUNK_TEST"))
    {
        runChunkTestGeneration(manager, statusReport);
        return;
    }

    if (preloadFromDisk)
    {
        preloadChunks(manager, statusReport);
        return;
    }

    const OMPerlinNoise noise(0x9E3779B9u);

    int width = 16;
    int height = 16;
    int depth = 8;

    int gMinHeight = 255;
    int gMaxHeight = -255;
    long long gHeightSum = 0;
    long long gHeightCount = 0;
    std::array<char, 256> gHeightSeen = {};
    int gChunkUniqueMin = 999;
    int gChunkUniqueMax = 0;
    long long gChunkUniqueSum = 0;
    long long gChunkUniqueCount = 0;
    unsigned long long gHeightHash = 1469598103934665603ull;

    auto totChunks = 2 * width * (depth + 1) * 2 * height;
    int loadedChunks = 0;

    for (int cx = -width; cx < width; ++cx)
    {
        for (int cy = -depth; cy <= 0; ++cy)
        {
            for (int cz = -height; cz < height; ++cz)
            {
                if (stopProducing.load())
                {
                    return;
                }

                using data::block::blockStateRegistry;

                static constexpr int seaLevel = 7;

                auto fetch = [](std::string n) {
                    auto block = blockStateRegistry.id(data::block::makeBlockState(n));
                    switch (block.type)
                    {
                    case util::Ok:
                        return block.unwrap();
                    default:
                    case util::Err:
                        return 0u;
                    }
                };

                const uint32_t airId = fetch("minecraft:air[]");
                const uint32_t stoneId = fetch("minecraft:stone[]");
                const uint32_t dirtId = fetch("minecraft:dirt[]");
                const uint32_t grassId = fetch("minecraft:grass_block[snowy=false]");
                const uint32_t waterId = fetch("minecraft:water[level=0]");

                const int64_t bx = static_cast<int64_t>(cx) + worldOffsetChunks;
                const int64_t bz = static_cast<int64_t>(cz) + worldOffsetChunks;

                world::OMChunk<16> cnk(bx, cy, bz);
                cnk.setAirId(airId);

                std::array<int, 16 * 16> heights = {};
                int minHeight = 255;
                int maxHeight = -255;

                for (int x = 0; x < 16; ++x)
                {
                    for (int z = 0; z < 16; ++z)
                    {
                        const double wx = static_cast<double>(bx) * 16.0 + static_cast<double>(x);
                        const double wz = static_cast<double>(bz) * 16.0 + static_cast<double>(z);

                        const double h =
                            9.0 + 5.0 * noise.fbm(wx * 0.02, wz * 0.02, 4) + 1.2 * noise.fbm(wx * 0.09, wz * 0.09, 2);
                        const int height = static_cast<int>(std::floor(h));

                        heights[x * 16 + z] = height;
                        minHeight = std::min(minHeight, height);
                        maxHeight = std::max(maxHeight, height);
                    }
                }

                if (cy == 0)
                {
                    gMinHeight = std::min(gMinHeight, minHeight);
                    gMaxHeight = std::max(gMaxHeight, maxHeight);

                    for (auto h : heights)
                    {
                        if (h >= -128 && h < 128)
                        {
                            gHeightSeen[h + 128] = 1;
                        }
                        gHeightSum += h;
                        ++gHeightCount;
                    }

                    std::array<int, 16 * 16> local = heights;
                    std::sort(local.begin(), local.end());
                    int localUnique = 1;
                    for (size_t i = 1; i < local.size(); ++i)
                    {
                        if (local[i] != local[i - 1])
                        {
                            ++localUnique;
                        }
                    }
                    gChunkUniqueMin = std::min(gChunkUniqueMin, localUnique);
                    gChunkUniqueMax = std::max(gChunkUniqueMax, localUnique);
                    gChunkUniqueSum += localUnique;
                    ++gChunkUniqueCount;

                    for (auto h : heights)
                    {
                        gHeightHash = gHeightHash * 1000003ull + static_cast<unsigned long long>(h + 1000);
                    }
                }

                const int chunkMinY = cy * 16;
                const int chunkMaxY = chunkMinY + 15;

                if (chunkMaxY < minHeight)
                {
                    cnk.fill(stoneId);
                }
                else if (chunkMinY > maxHeight)
                {
                    if (chunkMinY > seaLevel)
                    {
                        cnk.fill(airId);
                    }
                    else
                    {
                        cnk.fill(airId);

                        for (int x = 0; x < 16; ++x)
                        {
                            for (int z = 0; z < 16; ++z)
                            {
                                const int from = std::max(chunkMinY, heights[x * 16 + z] + 1);

                                for (int wy = from; wy <= seaLevel && wy <= chunkMaxY; ++wy)
                                {
                                    cnk.setBlock(x, wy - chunkMinY, z, waterId);
                                }
                            }
                        }
                    }
                }
                else
                {
                    cnk.fill(airId);

                    for (int x = 0; x < 16; ++x)
                    {
                        for (int z = 0; z < 16; ++z)
                        {
                            const int height = heights[x * 16 + z];

                            for (int y = 0; y < 16; ++y)
                            {
                                const int wy = chunkMinY + y;

                                if (wy > height)
                                {
                                    if (wy <= seaLevel)
                                    {
                                        cnk.setBlock(x, y, z, waterId);
                                    }
                                    continue;
                                }

                                if (wy == height)
                                {
                                    cnk.setBlock(x, y, z, grassId);
                                }
                                else if (wy > height - 4)
                                {
                                    cnk.setBlock(x, y, z, dirtId);
                                }
                                else
                                {
                                    cnk.setBlock(x, y, z, stoneId);
                                }
                            }
                        }
                    }
                }

                manager.loadChunk(cnk);
                ++loadedChunks;

                statusReport(static_cast<double>(loadedChunks) / totChunks);
            }
        }
    }

    int gUnique = 0;
    for (auto v : gHeightSeen)
    {
        gUnique += v != 0;
    }

    std::fprintf(stderr,
                 "[terrain] offsetChunks=%lld chunks=%lld heights min=%d max=%d unique=%d mean=%.2f "
                 "chunkUnique min=%d max=%d avg=%.2f hash=%016llx\n",
                 static_cast<long long>(worldOffsetChunks), gHeightCount / 256, gMinHeight, gMaxHeight, gUnique,
                 static_cast<double>(gHeightSum) / std::max<long long>(gHeightCount, 1), gChunkUniqueMin,
                 gChunkUniqueMax, static_cast<double>(gChunkUniqueSum) / std::max<long long>(gChunkUniqueCount, 1),
                 gHeightHash);
}
} // namespace openminecraft::shell::application
