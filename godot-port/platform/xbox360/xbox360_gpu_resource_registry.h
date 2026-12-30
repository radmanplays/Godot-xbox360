#ifndef XBOX360_GPU_RESOURCE_REGISTRY_H
#define XBOX360_GPU_RESOURCE_REGISTRY_H

#include <stdint.h>

/*
 * API-neutral bookkeeping for GPU resource revisions and fence-aware lifetime.
 *
 * This registry owns metadata and byte-budget accounting only. A backend owns
 * the native allocation represented by each revision and must destroy that
 * allocation when collect() retires its metadata. Call pin() when a recorded
 * frame captures a Reference, then call mark_submitted() with the fence value
 * after successful submission or cancel_recording() when that frame is
 * discarded. Updates and destroys never invalidate a pinned/in-flight version.
 */
class Xbox360GpuResourceRegistry {
public:
    enum {
        MAX_RESOURCES = 128,
        MAX_VERSIONS = 256,
        INVALID_SLOT = 0xffffffffu
    };

    enum ResourceKind {
        RESOURCE_VERTEX_BUFFER,
        RESOURCE_INDEX_BUFFER,
        RESOURCE_TEXTURE,
        RESOURCE_SAMPLER,
        RESOURCE_PIPELINE,
        RESOURCE_RENDER_TARGET
    };

    enum Result {
        RESULT_OK,
        RESULT_INVALID_ARGUMENT,
        RESULT_INVALID_HANDLE,
        RESULT_STALE_REFERENCE,
        RESULT_OUT_OF_MEMORY,
        RESULT_REGISTRY_FULL,
        RESULT_INVALID_STATE
    };

    struct Handle {
        uint32_t slot;
        uint32_t generation;

        Handle() : slot(INVALID_SLOT), generation(0) {}
        bool is_valid() const { return slot != INVALID_SLOT && generation != 0; }
    };

    struct Reference {
        Handle handle;
        uint32_t revision;

        Reference() : revision(0) {}
        bool is_valid() const { return handle.is_valid() && revision != 0; }
    };

    struct Info {
        ResourceKind kind;
        uint32_t revision;
        uint64_t bytes;
        uint64_t last_use_fence;
        uint32_t recording_references;
        bool retired;

        Info() : kind(RESOURCE_VERTEX_BUFFER), revision(0), bytes(0),
                last_use_fence(0), recording_references(0), retired(false) {}
    };

    /* Identifies the native allocation whose metadata collect() retires. */
    struct RetiredVersion {
        Handle handle;
        ResourceKind kind;
        uint32_t revision;
        uint64_t bytes;
        uint64_t last_use_fence;

        RetiredVersion() : kind(RESOURCE_VERTEX_BUFFER), revision(0), bytes(0),
                last_use_fence(0) {}
    };

private:
    struct ResourceSlot {
        bool occupied;
        uint32_t generation;
        uint32_t revision;
        uint32_t current_version;
        ResourceKind kind;

        ResourceSlot() : occupied(false), generation(0), revision(0),
                current_version(INVALID_SLOT), kind(RESOURCE_VERTEX_BUFFER) {}
    };

    struct VersionSlot {
        bool occupied;
        bool retired;
        uint32_t resource_slot;
        uint32_t generation;
        uint32_t revision;
        ResourceKind kind;
        uint64_t bytes;
        uint64_t last_use_fence;
        uint32_t recording_references;

        VersionSlot() : occupied(false), retired(false), resource_slot(INVALID_SLOT),
                generation(0), revision(0), kind(RESOURCE_VERTEX_BUFFER), bytes(0),
                last_use_fence(0), recording_references(0) {}
    };

    ResourceSlot resources[MAX_RESOURCES];
    VersionSlot versions[MAX_VERSIONS];
    uint64_t budget_bytes;
    uint64_t used_bytes;
    uint32_t live_resources;

    static bool valid_kind(ResourceKind kind) {
        return kind >= RESOURCE_VERTEX_BUFFER && kind <= RESOURCE_RENDER_TARGET;
    }

    bool fits_budget(uint64_t bytes) const {
        return used_bytes <= budget_bytes && bytes <= budget_bytes - used_bytes;
    }

    uint32_t find_free_resource() const {
        for (uint32_t i = 0; i < MAX_RESOURCES; ++i) {
            if (!resources[i].occupied && resources[i].generation != UINT32_MAX) return i;
        }
        return INVALID_SLOT;
    }

    uint32_t find_free_version() const {
        for (uint32_t i = 0; i < MAX_VERSIONS; ++i) {
            if (!versions[i].occupied) return i;
        }
        return INVALID_SLOT;
    }

    ResourceSlot *find_resource(const Handle &handle) {
        if (!handle.is_valid() || handle.slot >= MAX_RESOURCES) return 0;
        ResourceSlot *slot = &resources[handle.slot];
        if (!slot->occupied || slot->generation != handle.generation) return 0;
        return slot;
    }

    const ResourceSlot *find_resource(const Handle &handle) const {
        if (!handle.is_valid() || handle.slot >= MAX_RESOURCES) return 0;
        const ResourceSlot *slot = &resources[handle.slot];
        if (!slot->occupied || slot->generation != handle.generation) return 0;
        return slot;
    }

    VersionSlot *find_version(const Reference &reference) {
        if (!reference.is_valid()) return 0;
        for (uint32_t i = 0; i < MAX_VERSIONS; ++i) {
            VersionSlot *version = &versions[i];
            if (version->occupied &&
                    version->resource_slot == reference.handle.slot &&
                    version->generation == reference.handle.generation &&
                    version->revision == reference.revision) {
                return version;
            }
        }
        return 0;
    }

    const VersionSlot *find_version(const Reference &reference) const {
        if (!reference.is_valid()) return 0;
        for (uint32_t i = 0; i < MAX_VERSIONS; ++i) {
            const VersionSlot *version = &versions[i];
            if (version->occupied &&
                    version->resource_slot == reference.handle.slot &&
                    version->generation == reference.handle.generation &&
                    version->revision == reference.revision) {
                return version;
            }
        }
        return 0;
    }

    static void initialize_version(VersionSlot &version, uint32_t resource_slot,
            uint32_t generation, uint32_t revision, ResourceKind kind, uint64_t bytes) {
        version.occupied = true;
        version.retired = false;
        version.resource_slot = resource_slot;
        version.generation = generation;
        version.revision = revision;
        version.kind = kind;
        version.bytes = bytes;
        version.last_use_fence = 0;
        version.recording_references = 0;
    }

    static void reset_version(VersionSlot &version) {
        version = VersionSlot();
    }

public:
    explicit Xbox360GpuResourceRegistry(uint64_t p_budget_bytes) :
            budget_bytes(p_budget_bytes), used_bytes(0), live_resources(0) {}

    Result set_budget(uint64_t p_budget_bytes) {
        if (used_bytes != 0 || live_resources != 0) return RESULT_INVALID_STATE;
        budget_bytes = p_budget_bytes;
        return RESULT_OK;
    }

    Result create(ResourceKind kind, uint64_t bytes, Handle *out_handle) {
        if (!out_handle || !valid_kind(kind) || bytes == 0) return RESULT_INVALID_ARGUMENT;
        *out_handle = Handle();
        const uint32_t resource_index = find_free_resource();
        const uint32_t version_index = find_free_version();
        if (resource_index == INVALID_SLOT || version_index == INVALID_SLOT)
            return RESULT_REGISTRY_FULL;
        if (!fits_budget(bytes)) return RESULT_OUT_OF_MEMORY;

        ResourceSlot &resource = resources[resource_index];
        /* Never wrap a generation: stale handles must not alias a reused slot. */
        const uint32_t generation = resource.generation + 1u;
        resource.occupied = true;
        resource.generation = generation;
        resource.revision = 1u;
        resource.current_version = version_index;
        resource.kind = kind;
        initialize_version(versions[version_index], resource_index, generation,
                resource.revision, kind, bytes);
        used_bytes += bytes;
        ++live_resources;

        out_handle->slot = resource_index;
        out_handle->generation = generation;
        return RESULT_OK;
    }

    Result resolve(const Handle &handle, Reference *out_reference) const {
        if (!out_reference) return RESULT_INVALID_ARGUMENT;
        *out_reference = Reference();
        const ResourceSlot *resource = find_resource(handle);
        if (!resource) return RESULT_INVALID_HANDLE;
        if (resource->current_version >= MAX_VERSIONS ||
                !versions[resource->current_version].occupied) return RESULT_INVALID_STATE;
        out_reference->handle = handle;
        out_reference->revision = resource->revision;
        return RESULT_OK;
    }

    /*
     * Pin a revision while a frame records commands that reference it. Pinning
     * must happen before update()/destroy(); a retired revision may only be
     * submitted or unpinned if it was pinned while current.
     */
    Result pin(const Reference &reference) {
        VersionSlot *version = find_version(reference);
        if (!version || version->retired) return RESULT_STALE_REFERENCE;
        if (version->recording_references == UINT32_MAX) return RESULT_INVALID_STATE;
        ++version->recording_references;
        return RESULT_OK;
    }

    Result cancel_recording(const Reference &reference) {
        VersionSlot *version = find_version(reference);
        if (!version || version->recording_references == 0) return RESULT_STALE_REFERENCE;
        --version->recording_references;
        return RESULT_OK;
    }

    Result mark_submitted(const Reference &reference, uint64_t fence_value) {
        if (fence_value == 0) return RESULT_INVALID_ARGUMENT;
        VersionSlot *version = find_version(reference);
        if (!version || version->recording_references == 0) return RESULT_STALE_REFERENCE;
        --version->recording_references;
        if (fence_value > version->last_use_fence) version->last_use_fence = fence_value;
        return RESULT_OK;
    }

    Result update(const Handle &handle, uint64_t new_bytes, Reference *out_reference) {
        if (!out_reference || new_bytes == 0) return RESULT_INVALID_ARGUMENT;
        *out_reference = Reference();
        ResourceSlot *resource = find_resource(handle);
        if (!resource) return RESULT_INVALID_HANDLE;
        if (resource->revision == UINT32_MAX) return RESULT_INVALID_STATE;
        if (resource->current_version >= MAX_VERSIONS ||
                !versions[resource->current_version].occupied) return RESULT_INVALID_STATE;
        VersionSlot *old_version = &versions[resource->current_version];

        /* Every content update creates a new immutable revision, even when
         * its byte size is unchanged. The old allocation remains accounted
         * until its recording pins and last-use fence have retired. */
        const uint32_t new_version_index = find_free_version();
        if (new_version_index == INVALID_SLOT) return RESULT_REGISTRY_FULL;
        if (!fits_budget(new_bytes)) return RESULT_OUT_OF_MEMORY;

        old_version->retired = true;
        ++resource->revision;
        initialize_version(versions[new_version_index], handle.slot, handle.generation,
                resource->revision, resource->kind, new_bytes);
        resource->current_version = new_version_index;
        used_bytes += new_bytes;

        out_reference->handle = handle;
        out_reference->revision = resource->revision;
        return RESULT_OK;
    }

    Result destroy(const Handle &handle) {
        ResourceSlot *resource = find_resource(handle);
        if (!resource) return RESULT_INVALID_HANDLE;
        if (resource->current_version >= MAX_VERSIONS ||
                !versions[resource->current_version].occupied) return RESULT_INVALID_STATE;
        versions[resource->current_version].retired = true;
        resource->occupied = false;
        resource->current_version = INVALID_SLOT;
        if (live_resources > 0) --live_resources;
        return RESULT_OK;
    }

    /*
     * Return identities for native allocations that can now be destroyed.
     * If capacity is exhausted, unreported versions remain queued for the next
     * collect() call. A zero capacity or null output performs no retirement.
     */
    uint32_t collect(uint64_t completed_fence, RetiredVersion *retired,
            uint32_t capacity) {
        if (!retired || capacity == 0) return 0;
        uint32_t collected = 0;
        for (uint32_t i = 0; i < MAX_VERSIONS && collected < capacity; ++i) {
            VersionSlot &version = versions[i];
            if (!version.occupied || !version.retired ||
                    version.recording_references != 0 ||
                    version.last_use_fence > completed_fence) continue;

            RetiredVersion &entry = retired[collected];
            entry.handle.slot = version.resource_slot;
            entry.handle.generation = version.generation;
            entry.kind = version.kind;
            entry.revision = version.revision;
            entry.bytes = version.bytes;
            entry.last_use_fence = version.last_use_fence;

            if (version.bytes <= used_bytes) used_bytes -= version.bytes;
            else used_bytes = 0;
            reset_version(version);
            ++collected;
        }
        return collected;
    }

    Result inspect(const Reference &reference, Info *out_info) const {
        if (!out_info) return RESULT_INVALID_ARGUMENT;
        *out_info = Info();
        const VersionSlot *version = find_version(reference);
        if (!version) return RESULT_STALE_REFERENCE;
        out_info->kind = version->kind;
        out_info->revision = version->revision;
        out_info->bytes = version->bytes;
        out_info->last_use_fence = version->last_use_fence;
        out_info->recording_references = version->recording_references;
        out_info->retired = version->retired;
        return RESULT_OK;
    }

    uint64_t budget() const { return budget_bytes; }
    uint64_t used() const { return used_bytes; }
    uint64_t available() const { return used_bytes <= budget_bytes ? budget_bytes - used_bytes : 0; }
    uint32_t resource_count() const { return live_resources; }
};

#endif
