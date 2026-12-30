#ifndef XENOS_INDEX_STREAM_H
#define XENOS_INDEX_STREAM_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Five 32-bit words matching the current Xenos position + packed-colour
 * vertex. Equality is bit-exact so distinct depth/colour values never merge. */
struct Xbox360XenosVertexKey {
    uint32_t words[5];
};

static inline uint32_t xbox360_xenos_hash_vertex_key(const Xbox360XenosVertexKey &key) {
    uint32_t hash = 2166136261u;
    for (uint32_t i = 0; i < 5u; ++i) {
        hash ^= key.words[i];
        hash *= 16777619u;
    }
    hash ^= hash >> 16;
    hash *= 0x7FEB352Du;
    hash ^= hash >> 15;
    hash *= 0x846CA68Bu;
    hash ^= hash >> 16;
    return hash;
}

/* On the big-endian PowerPC CPU, this word is stored as two big-endian
 * 16-bit indices, matching xsdk_gpu_draw_indexed(..., false). */
static inline uint32_t xbox360_xenos_pack_indices_be(uint16_t first, uint16_t second) {
    return ((uint32_t)first << 16) | (uint32_t)second;
}

/* Bounded, exact vertex deduplication for a frame-local indexed draw stream.
 * The caller owns no memory: arrays are allocated once at initialization and
 * the hash slots are reset once per frame. Collisions are resolved by exact
 * five-word comparison, never by trusting the hash alone. */
class Xbox360XenosVertexIndexer {
    Xbox360XenosVertexKey *keys;
    uint32_t *hash_slots;
    uint32_t vertex_capacity;
    uint32_t hash_capacity;
    uint32_t vertex_count;
    uint32_t generation;

public:
    Xbox360XenosVertexIndexer() :
            keys(NULL), hash_slots(NULL), vertex_capacity(0),
            hash_capacity(0), vertex_count(0), generation(0) {}

    bool initialize(uint32_t p_vertex_capacity, uint32_t p_hash_capacity) {
        finalize();
        /* Indices are stored as 16-bit values and the hash entry reserves
         * zero as empty, so index + 1 must fit in the low 16 bits. */
        if (p_vertex_capacity == 0 || p_vertex_capacity > 0xFFFFu ||
                p_hash_capacity < p_vertex_capacity * 2u ||
                (p_hash_capacity & (p_hash_capacity - 1u)) != 0u) {
            return false;
        }
        keys = (Xbox360XenosVertexKey *)malloc(
                (size_t)p_vertex_capacity * sizeof(Xbox360XenosVertexKey));
        hash_slots = (uint32_t *)malloc((size_t)p_hash_capacity * sizeof(uint32_t));
        if (!keys || !hash_slots) {
            finalize();
            return false;
        }
        vertex_capacity = p_vertex_capacity;
        hash_capacity = p_hash_capacity;
        /* malloc does not zero memory: initialize generation tags before the
         * first lookup, then later frame resets can use the O(1) epoch bump. */
        memset(hash_slots, 0, (size_t)hash_capacity * sizeof(uint32_t));
        generation = 0;
        reset();
        return true;
    }

    void reset() {
        vertex_count = 0;
        /* Tag slots by frame so the usual reset is O(1), not a 512 KiB clear.
         * Clear the table only when the 16-bit generation wraps. */
        ++generation;
        if (generation == 0u || generation > 0xFFFFu) {
            if (hash_slots && hash_capacity > 0) {
                memset(hash_slots, 0, (size_t)hash_capacity * sizeof(uint32_t));
            }
            generation = 1u;
        }
    }

    void finalize() {
        free(keys);
        free(hash_slots);
        keys = NULL;
        hash_slots = NULL;
        vertex_capacity = 0;
        hash_capacity = 0;
        vertex_count = 0;
        generation = 0;
    }

    bool find_or_insert(const Xbox360XenosVertexKey &key,
            uint32_t &r_index, bool &r_inserted) {
        if (!keys || !hash_slots || hash_capacity == 0) return false;
        const uint32_t mask = hash_capacity - 1u;
        uint32_t slot = xbox360_xenos_hash_vertex_key(key) & mask;
        for (uint32_t probe = 0; probe < hash_capacity; ++probe) {
            const uint32_t entry = hash_slots[slot];
            const uint32_t entry_generation = entry >> 16;
            if (entry_generation != generation) {
                if (vertex_count >= vertex_capacity) return false;
                const uint32_t index = vertex_count++;
                keys[index] = key;
                hash_slots[slot] = (generation << 16) | (index + 1u);
                r_index = index;
                r_inserted = true;
                return true;
            }
            const uint32_t index = (entry & 0xFFFFu) - 1u;
            if (memcmp(keys[index].words, key.words, sizeof(key.words)) == 0) {
                r_index = index;
                r_inserted = false;
                return true;
            }
            slot = (slot + 1u) & mask;
        }
        return false;
    }

    uint32_t get_vertex_count() const { return vertex_count; }
    uint32_t get_vertex_capacity() const { return vertex_capacity; }
};

#endif
