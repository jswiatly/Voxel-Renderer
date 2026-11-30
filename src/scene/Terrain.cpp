#include "World.hpp"
#include "Terrain.hpp"
#include "Block.hpp"
#include "worldgen/TerrainGenerator.hpp"
#include "worldgen/FeatureGenerator.hpp"
#include "worldgen/SurfaceGenerator.hpp"
#include "worldgen/CaveGenerator.hpp"

#include <cmath>
#include <vector>
#include <algorithm>
#include <glm/glm.hpp>

namespace {

constexpr glm::vec3 FACE_VERTS[6][4] = {
    // FRONT (+Z)
    {{-0.5f, -0.5f, 0.5f}, {0.5f, -0.5f, 0.5f}, {0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f}},
    // BACK (-Z)
    {{0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, -0.5f}, {-0.5f, 0.5f, -0.5f}, {0.5f, 0.5f, -0.5f}},
    // LEFT (-X)
    {{-0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, -0.5f}},
    // RIGHT (+X)
    {{0.5f, -0.5f, 0.5f}, {0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}},
    // BOTTOM (-Y)
    {{-0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, 0.5f}, {-0.5f, -0.5f, 0.5f}},
    // TOP (+Y)
    {{-0.5f, 0.5f, 0.5f}, {0.5f, 0.5f, 0.5f}, {0.5f, 0.5f, -0.5f}, {-0.5f, 0.5f, -0.5f}},
};

constexpr glm::ivec3 FACE_DIR[6] = {{0, 0, 1}, {0, 0, -1}, {-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}};

constexpr float AO_CURVE[4] = {0.45f, 0.65f, 0.82f, 1.0f};

int aoLevel(bool s1, bool s2, bool corner) {
    if (s1 && s2)
        return 0;
    return 3 - (int(s1) + int(s2) + int(corner));
}

void aoSamples(int face, int i, glm::ivec3& s1, glm::ivec3& s2, glm::ivec3& corner) {
    glm::ivec3 n = FACE_DIR[face];
    corner = glm::ivec3(glm::round(FACE_VERTS[face][i] * 2.0f));
    s1 = n;
    s2 = n;
    bool firstTangent = true;
    for (int a = 0; a < 3; ++a) {
        if (n[a] != 0)
            continue;
        if (firstTangent) {
            s1[a] = corner[a];
            firstTangent = false;
        } else {
            s2[a] = corner[a];
        }
    }
}

void addFace(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, glm::vec3 offset, int face, glm::vec3 color,
             glm::vec4 ao, float layer) {
    static constexpr glm::vec2 FACE_UV[4] = {
        {0.f, 1.f},
        {1.f, 1.f},
        {1.f, 0.f},
        {0.f, 0.f},
    };

    glm::vec3 normal = glm::vec3(FACE_DIR[face]);

    uint32_t start = static_cast<uint32_t>(vertices.size());
    for (int i = 0; i < 4; ++i) {
        vertices.push_back({FACE_VERTS[face][i] + offset, color * ao[i], glm::vec3(FACE_UV[i], layer), normal});
    }
    indices.push_back(start + 0);
    indices.push_back(start + 1);
    indices.push_back(start + 2);
    indices.push_back(start + 2);
    indices.push_back(start + 3);
    indices.push_back(start + 0);
}

void addWaterQuad(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, int x, int z, int w, int d) {
    const float y = float(WATER_LEVEL) + 0.5f;
    const float x0 = float(x) - 0.5f, x1 = x0 + float(w);
    const float z0 = float(z) - 0.5f, z1 = z0 + float(d);
    const glm::vec3 corners[4] = {{x0, y, z1}, {x1, y, z1}, {x1, y, z0}, {x0, y, z0}};

    uint32_t start = static_cast<uint32_t>(vertices.size());
    for (const glm::vec3& c : corners) {
        vertices.push_back({c, glm::vec3(1.0f), glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f)});
    }
    indices.push_back(start + 0);
    indices.push_back(start + 1);
    indices.push_back(start + 2);
    indices.push_back(start + 2);
    indices.push_back(start + 3);
    indices.push_back(start + 0);
}

constexpr int MIN_Y = -32;
constexpr int MAX_Y = 128;

constexpr float LAYER_GRASS = 0.0f;
constexpr float LAYER_ROCK = 1.0f;

struct SurfaceMaterial {
    glm::vec3 tint;
    float layer;
};

const glm::vec3 TINT_GRASS{0.85f, 1.05f, 0.80f};
const glm::vec3 TINT_GRASS_DRY{1.55f, 1.30f, 0.60f};
const glm::vec3 TINT_ROCK{1.00f, 0.98f, 0.95f};
const glm::vec3 TINT_SAND{1.80f, 1.52f, 0.95f};
const glm::vec3 TINT_DIRT{1.15f, 0.80f, 0.52f};
const glm::vec3 TINT_STONE{0.85f, 0.84f, 0.86f};
const glm::vec3 TINT_SEABED{1.25f, 1.15f, 0.85f};
const glm::vec3 TINT_WOOD{0.72f, 0.48f, 0.30f};
const glm::vec3 TINT_LEAVES{0.384f, 0.22f, 0.212f};
const glm::vec3 TINT_LEAVES_DRY{0.95f, 0.85f, 0.40f};

SurfaceMaterial materialForBlock(Block block) {
    switch (block) {
    case Block::Grass:
        return {TINT_GRASS, LAYER_GRASS};

    case Block::Dirt:
        return {TINT_DIRT, LAYER_ROCK};

    case Block::Stone:
        return {TINT_STONE, LAYER_ROCK};

    case Block::Wood:
        return {TINT_WOOD, LAYER_ROCK};

    case Block::Leaves:
        return {TINT_LEAVES, LAYER_GRASS};

    default:
        return {TINT_STONE, LAYER_ROCK};
    }
}
} // namespace

void generateWorld(World& world, const TerrainParams& params) {

};

std::vector<Chunk> buildChunkMeshes(const World& world, int worldSize) {   

};

std::vector<Chunk> generateChunkedTerrain(World& world, const TerrainParams& params) {
    const int SIZE = params.worldSize;
    const int HALF = SIZE / 2;
    const int chunksPerAxis = (SIZE + CHUNK_SIZE_X - 1) / CHUNK_SIZE_X;

    std::vector<Chunk> chunks(chunksPerAxis * chunksPerAxis);

    for (int cx = 0; cx < chunksPerAxis; ++cx) {
        for (int cz = 0; cz < chunksPerAxis; ++cz) {
            float wx = (cx * CHUNK_SIZE_X) - HALF + CHUNK_SIZE_X * 0.5f;
            float wz = (cz * CHUNK_SIZE_Z) - HALF + CHUNK_SIZE_Z * 0.5f;
            chunks[cx * chunksPerAxis + cz].center = glm::vec3(wx, 0.0f, wz);
        }
    }

    TerrainGenerator generator(params);

    TerrainMetaData metadata = generator.generateBase(world);

    CaveGenerator caves(params);
    caves.generate(world, metadata);

    SurfaceGenerator surface;
    surface.generate(world, metadata);

    auto& columnHeight = metadata.columnTopY;
    auto& columnShore = metadata.shore;

    {
        std::vector<uint8_t> rowDilate(SIZE * SIZE, 0);
        for (int gx = 0; gx < SIZE; ++gx) {
            for (int gz = 0; gz < SIZE; ++gz) {
                int lo = std::max(0, gz - params.beachRadius);
                int hi = std::min(SIZE - 1, gz + params.beachRadius);
                bool near = false;
                for (int k = lo; k <= hi && !near; ++k)
                    near = columnHeight[gx * SIZE + k] < WATER_LEVEL;
                rowDilate[gx * SIZE + gz] = near ? 1 : 0;
            }
        }
        for (int gx = 0; gx < SIZE; ++gx) {
            for (int gz = 0; gz < SIZE; ++gz) {
                int lo = std::max(0, gx - params.beachRadius);
                int hi = std::min(SIZE - 1, gx + params.beachRadius);
                bool near = false;
                for (int k = lo; k <= hi && !near; ++k)
                    near = rowDilate[k * SIZE + gz] != 0;
                columnShore[gx * SIZE + gz] = near ? 1 : 0;
            }
        }
    }

    FeatureGenerator features(params);
    features.generateTrees(world, metadata);
    features.generateMonument(world, metadata);

    auto getVoxel = [&](int x, int y, int z) -> uint8_t { return world.getBlock(x, y, z); };

    auto isSolidAO = [&](int x, int y, int z) { return isOpaque(static_cast<Block>(getVoxel(x, y, z))); };

    auto faceAO = [&](int x, int y, int z, int face) {
        glm::vec4 ao;
        for (int i = 0; i < 4; ++i) {
            glm::ivec3 s1, s2, c;
            aoSamples(face, i, s1, s2, c);
            bool b1 = isSolidAO(x + s1.x, y + s1.y, z + s1.z);
            bool b2 = isSolidAO(x + s2.x, y + s2.y, z + s2.z);
            bool bc = isSolidAO(x + c.x, y + c.y, z + c.z);
            ao[i] = AO_CURVE[aoLevel(b1, b2, bc)];
        }
        return ao;
    };

    for (int gx = 0; gx < SIZE; ++gx) {
        for (int gz = 0; gz < SIZE; ++gz) {
            int x = gx - HALF;
            int z = gz - HALF;

            int cx = gx / CHUNK_SIZE_X;
            int cz = gz / CHUNK_SIZE_Z;
            Chunk& chunk = chunks[cx * chunksPerAxis + cz];

            for (int y = MIN_Y; y <= MAX_Y; ++y) {
                const Block block = static_cast<Block>(getVoxel(x, y, z));

                if (block == Block::Air)
                    continue;

                for (int f = 0; f < 6; ++f) {
                    const glm::ivec3 d = FACE_DIR[f];

                    const Block neighbor = static_cast<Block>(getVoxel(x + d.x, y + d.y, z + d.z));

                    if (neighbor != Block::Air)
                        continue;

                    const SurfaceMaterial mat = materialForBlock(block);

                    const glm::vec4 ao = faceAO(x, y, z, f);

                    addFace(chunk.vertices, chunk.indices, glm::vec3(x, y, z), f, mat.tint, ao, mat.layer);
                }
            }
        }
    }

    for (int cx = 0; cx < chunksPerAxis; ++cx) {
        for (int cz = 0; cz < chunksPerAxis; ++cz) {
            Chunk& chunk = chunks[cx * chunksPerAxis + cz];
            const int baseX = cx * CHUNK_SIZE_X;
            const int baseZ = cz * CHUNK_SIZE_Z;

            bool used[CHUNK_SIZE_X][CHUNK_SIZE_Z] = {};
            auto flooded = [&](int lx, int lz) {
                int gx = baseX + lx, gz = baseZ + lz;
                if (gx >= SIZE || gz >= SIZE)
                    return false;
                return columnHeight[gx * SIZE + gz] < WATER_LEVEL;
            };

            for (int lx = 0; lx < CHUNK_SIZE_X; ++lx) {
                for (int lz = 0; lz < CHUNK_SIZE_Z; ++lz) {
                    if (used[lx][lz] || !flooded(lx, lz))
                        continue;

                    int w = 1;
                    while (lx + w < CHUNK_SIZE_X && !used[lx + w][lz] && flooded(lx + w, lz))
                        ++w;

                    int d = 1;
                    for (bool grow = true; grow && lz + d < CHUNK_SIZE_Z; ++d) {
                        for (int i = 0; i < w; ++i) {
                            if (used[lx + i][lz + d] || !flooded(lx + i, lz + d)) {
                                grow = false;
                                break;
                            }
                        }
                        if (!grow)
                            break;
                    }

                    for (int i = 0; i < w; ++i)
                        for (int j = 0; j < d; ++j)
                            used[lx + i][lz + j] = true;

                    addWaterQuad(chunk.waterVertices, chunk.waterIndices, baseX + lx - HALF, baseZ + lz - HALF, w, d);
                }
            }
        }
    }
    return chunks;
}