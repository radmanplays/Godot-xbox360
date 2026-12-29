#include "xenos_index_stream.h"

#include <assert.h>
#include <stdint.h>

static Xbox360XenosVertexKey make_key(uint32_t x, uint32_t y, uint32_t z,
        uint32_t w, uint32_t colour) {
    Xbox360XenosVertexKey key = {{ x, y, z, w, colour }};
    return key;
}

int main() {
    assert(xbox360_xenos_pack_indices_be(0x1234u, 0xABCDu) == 0x1234ABCDu);

    Xbox360XenosVertexIndexer indexer;
    assert(indexer.initialize(8u, 16u));

    const Xbox360XenosVertexKey a = make_key(1u, 2u, 3u, 4u, 0xFF112233u);
    const Xbox360XenosVertexKey b = make_key(5u, 6u, 7u, 8u, 0xFF445566u);
    const Xbox360XenosVertexKey c = make_key(9u, 10u, 11u, 12u, 0xFF778899u);
    const Xbox360XenosVertexKey d = make_key(13u, 14u, 15u, 16u, 0xFFAABBCCu);

    uint32_t index = 0;
    bool inserted = false;
    assert(indexer.find_or_insert(a, index, inserted) && inserted && index == 0u);
    /* A generation wrap clears old slot tags, so the first frame's key is
     * inserted afresh instead of being mistaken for a current-frame vertex. */
    for (uint32_t frame = 0; frame < 65535u; ++frame) indexer.reset();
    assert(indexer.find_or_insert(a, index, inserted) && inserted && index == 0u);

    assert(indexer.find_or_insert(b, index, inserted) && inserted && index == 1u);
    assert(indexer.find_or_insert(c, index, inserted) && inserted && index == 2u);
    assert(indexer.find_or_insert(c, index, inserted) && !inserted && index == 2u);
    assert(indexer.find_or_insert(b, index, inserted) && !inserted && index == 1u);
    assert(indexer.find_or_insert(d, index, inserted) && inserted && index == 3u);
    assert(indexer.get_vertex_count() == 4u);

    /* Colour and every clip-space component take part in exact identity. */
    Xbox360XenosVertexKey different_colour = a;
    different_colour.words[4] ^= 1u;
    assert(indexer.find_or_insert(different_colour, index, inserted) && inserted);
    assert(indexer.get_vertex_count() == 5u);

    indexer.reset();
    assert(indexer.get_vertex_count() == 0u);
    assert(indexer.find_or_insert(a, index, inserted) && inserted && index == 0u);
    indexer.finalize();

    /* Force two distinct keys into the same initial hash bucket. */
    Xbox360XenosVertexIndexer collisions;
    assert(collisions.initialize(8u, 16u));
    Xbox360XenosVertexKey bucket_keys[16];
    bool occupied[16] = { false };
    Xbox360XenosVertexKey first_collision = {};
    Xbox360XenosVertexKey second_collision = {};
    bool collision_found = false;
    for (uint32_t value = 0; value < 1000u && !collision_found; ++value) {
        const Xbox360XenosVertexKey candidate = make_key(value, 2u, 3u, 4u, 5u);
        const uint32_t bucket = xbox360_xenos_hash_vertex_key(candidate) & 15u;
        if (occupied[bucket]) {
            first_collision = bucket_keys[bucket];
            second_collision = candidate;
            collision_found = true;
        } else {
            occupied[bucket] = true;
            bucket_keys[bucket] = candidate;
        }
    }
    assert(collision_found);
    assert(collisions.find_or_insert(first_collision, index, inserted) && inserted);
    assert(collisions.find_or_insert(second_collision, index, inserted) && inserted);
    assert(collisions.find_or_insert(first_collision, index, inserted) && !inserted);
    assert(collisions.get_vertex_count() == 2u);
    collisions.finalize();

    /* A 32x32 quad grid has 6,144 triangle indices but only 1,089 vertices.
     * The index stream + unique vertices is materially smaller than expanding
     * all 6,144 vertices into the old non-indexed stream. */
    const uint32_t grid_side = 32u;
    const uint32_t grid_vertex_count = (grid_side + 1u) * (grid_side + 1u);
    Xbox360XenosVertexIndexer grid;
    assert(grid.initialize(grid_vertex_count, 4096u));
    uint32_t grid_indices = 0;
    for (uint32_t y = 0; y < grid_side; ++y) {
        for (uint32_t x = 0; x < grid_side; ++x) {
            const Xbox360XenosVertexKey a0 = make_key(x, y, 0u, 1u, 0xFFFFFFFFu);
            const Xbox360XenosVertexKey b0 = make_key(x + 1u, y, 0u, 1u, 0xFFFFFFFFu);
            const Xbox360XenosVertexKey c0 = make_key(x + 1u, y + 1u, 0u, 1u, 0xFFFFFFFFu);
            const Xbox360XenosVertexKey d0 = make_key(x, y + 1u, 0u, 1u, 0xFFFFFFFFu);
            const Xbox360XenosVertexKey triangle[6] = { a0, b0, c0, a0, c0, d0 };
            for (uint32_t v = 0; v < 6u; ++v) {
                assert(grid.find_or_insert(triangle[v], index, inserted));
                ++grid_indices;
            }
        }
    }
    assert(grid.get_vertex_count() == grid_vertex_count);
    assert(grid_indices == 6144u);
    const uint32_t expanded_bytes = grid_indices * 20u;
    const uint32_t indexed_bytes = grid_vertex_count * 20u + grid_indices * 2u;
    assert(indexed_bytes * 100u < expanded_bytes * 28u);
    grid.finalize();

    Xbox360XenosVertexIndexer bounded;
    assert(bounded.initialize(2u, 4u));
    assert(bounded.find_or_insert(a, index, inserted) && inserted);
    assert(bounded.find_or_insert(b, index, inserted) && inserted);
    assert(!bounded.find_or_insert(c, index, inserted));
    bounded.finalize();

    /* Invalid non-power-of-two hash capacity and values that cannot be
     * represented by the 16-bit index + generation-tagged slot are rejected. */
    assert(!bounded.initialize(4u, 7u));
    assert(!bounded.initialize(65536u, 131072u));
    assert(!bounded.initialize(0xFFFFFFFFu, 2u));
    return 0;
}
