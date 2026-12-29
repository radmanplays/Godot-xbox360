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

    Xbox360XenosVertexIndexer bounded;
    assert(bounded.initialize(2u, 4u));
    assert(bounded.find_or_insert(a, index, inserted) && inserted);
    assert(bounded.find_or_insert(b, index, inserted) && inserted);
    assert(!bounded.find_or_insert(c, index, inserted));
    bounded.finalize();

    /* Invalid non-power-of-two hash capacity is rejected. */
    assert(!bounded.initialize(4u, 7u));
    return 0;
}
