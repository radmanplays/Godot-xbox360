#include <assert.h>
#include <stdint.h>

#include "xbox360_gpu_resource_registry.h"

typedef Xbox360GpuResourceRegistry Registry;

static uint32_t collect_all(Registry &registry, uint64_t completed_fence) {
    Registry::RetiredVersion retired[Registry::MAX_VERSIONS];
    return registry.collect(completed_fence, retired, Registry::MAX_VERSIONS);
}

static void test_revision_and_fence_retirement() {
    Registry registry(1024);
    Registry::Handle handle;
    assert(registry.create(Registry::RESOURCE_VERTEX_BUFFER, 128, &handle) == Registry::RESULT_OK);
    assert(registry.resource_count() == 1);
    assert(registry.used() == 128);

    Registry::Reference revision_one;
    assert(registry.resolve(handle, &revision_one) == Registry::RESULT_OK);
    assert(revision_one.is_valid() && revision_one.revision == 1);
    assert(registry.pin(revision_one) == Registry::RESULT_OK);

    Registry::Reference revision_two;
    assert(registry.update(handle, 256, &revision_two) == Registry::RESULT_OK);
    assert(revision_two.revision == 2);
    assert(registry.used() == 384);

    Registry::Info old_info;
    Registry::RetiredVersion retired[Registry::MAX_VERSIONS];
    assert(registry.inspect(revision_one, &old_info) == Registry::RESULT_OK);
    assert(old_info.retired);
    assert(old_info.recording_references == 1);
    assert(registry.pin(revision_one) == Registry::RESULT_STALE_REFERENCE);
    assert(collect_all(registry, UINT64_MAX) == 0);

    // Completing a later fence cannot retire the old revision before its pin
    // is converted into a submitted use and that fence completes.
    assert(registry.mark_submitted(revision_one, 12) == Registry::RESULT_OK);
    assert(registry.inspect(revision_one, &old_info) == Registry::RESULT_OK);
    assert(old_info.last_use_fence == 12);
    assert(old_info.recording_references == 0);
    assert(collect_all(registry, 11) == 0);
    assert(registry.used() == 384);
    assert(registry.collect(12, retired, Registry::MAX_VERSIONS) == 1);
    assert(retired[0].handle.slot == handle.slot);
    assert(retired[0].handle.generation == handle.generation);
    assert(retired[0].kind == Registry::RESOURCE_VERTEX_BUFFER);
    assert(retired[0].revision == 1);
    assert(retired[0].bytes == 128);
    assert(retired[0].last_use_fence == 12);
    assert(registry.used() == 256);
    assert(registry.inspect(revision_one, &old_info) == Registry::RESULT_STALE_REFERENCE);

    Registry::Reference revision_three;
    /* Same-sized content changes still create a new immutable allocation;
     * the prior revision is not overwritten in place. */
    assert(registry.update(handle, 256, &revision_three) == Registry::RESULT_OK);
    assert(revision_three.revision == revision_two.revision + 1u);
    assert(registry.used() == 512);
    assert(collect_all(registry, 12) == 1);
    assert(registry.used() == 256);
    assert(registry.inspect(revision_two, &old_info) == Registry::RESULT_STALE_REFERENCE);

    assert(registry.pin(revision_three) == Registry::RESULT_OK);
    assert(registry.mark_submitted(revision_three, 20) == Registry::RESULT_OK);
    assert(registry.destroy(handle) == Registry::RESULT_OK);
    assert(registry.resource_count() == 0);
    Registry::Reference invalid;
    assert(registry.resolve(handle, &invalid) == Registry::RESULT_INVALID_HANDLE);
    assert(collect_all(registry, 19) == 0);
    assert(registry.used() == 256);
    assert(collect_all(registry, 20) == 1);
    assert(registry.used() == 0);
}

static void test_recording_cancel_and_generation_safety() {
    Registry registry(512);
    Registry::Handle first;
    assert(registry.create(Registry::RESOURCE_TEXTURE, 64, &first) == Registry::RESULT_OK);
    Registry::Reference reference;
    assert(registry.resolve(first, &reference) == Registry::RESULT_OK);

    assert(registry.mark_submitted(reference, 1) == Registry::RESULT_STALE_REFERENCE);
    assert(registry.cancel_recording(reference) == Registry::RESULT_STALE_REFERENCE);
    assert(registry.pin(reference) == Registry::RESULT_OK);
    assert(registry.pin(reference) == Registry::RESULT_OK);
    assert(registry.destroy(first) == Registry::RESULT_OK);
    assert(collect_all(registry, UINT64_MAX) == 0);

    assert(registry.mark_submitted(reference, 8) == Registry::RESULT_OK);
    assert(registry.cancel_recording(reference) == Registry::RESULT_OK);
    assert(collect_all(registry, 7) == 0);
    assert(collect_all(registry, 8) == 1);
    assert(registry.used() == 0);

    Registry::Handle second;
    assert(registry.create(Registry::RESOURCE_INDEX_BUFFER, 32, &second) == Registry::RESULT_OK);
    assert(second.slot == first.slot);
    assert(second.generation != first.generation);
    assert(registry.resolve(first, &reference) == Registry::RESULT_INVALID_HANDLE);
    assert(registry.resolve(second, &reference) == Registry::RESULT_OK);
    assert(reference.revision == 1);
}

static void test_budget_and_invalid_inputs() {
    Registry registry(100);
    Registry::Handle handle;
    assert(registry.create(Registry::RESOURCE_VERTEX_BUFFER, 80, &handle) == Registry::RESULT_OK);
    Registry::Reference original;
    assert(registry.resolve(handle, &original) == Registry::RESULT_OK);

    Registry::Reference replacement;
    assert(registry.update(handle, 21, &replacement) == Registry::RESULT_OUT_OF_MEMORY);
    assert(registry.used() == 80);
    assert(registry.resolve(handle, &replacement) == Registry::RESULT_OK);
    assert(replacement.revision == original.revision);

    assert(registry.update(handle, 0, &replacement) == Registry::RESULT_INVALID_ARGUMENT);
    assert(registry.create(Registry::RESOURCE_TEXTURE, 1, 0) == Registry::RESULT_INVALID_ARGUMENT);
    assert(registry.create((Registry::ResourceKind)99, 1, &replacement.handle) ==
            Registry::RESULT_INVALID_ARGUMENT);
    assert(registry.set_budget(200) == Registry::RESULT_INVALID_STATE);
    assert(registry.mark_submitted(original, 0) == Registry::RESULT_INVALID_ARGUMENT);

    assert(registry.pin(original) == Registry::RESULT_OK);
    assert(registry.cancel_recording(original) == Registry::RESULT_OK);
    assert(registry.destroy(handle) == Registry::RESULT_OK);
    assert(collect_all(registry, 0) == 1);
    assert(registry.used() == 0);
    assert(registry.set_budget(200) == Registry::RESULT_OK);
    assert(registry.budget() == 200);
}

static void test_registry_capacity() {
    Registry registry(Registry::MAX_RESOURCES);
    Registry::Handle handles[Registry::MAX_RESOURCES];
    for (uint32_t i = 0; i < Registry::MAX_RESOURCES; ++i) {
        assert(registry.create(Registry::RESOURCE_SAMPLER, 1, &handles[i]) == Registry::RESULT_OK);
    }
    Registry::Handle extra;
    assert(registry.create(Registry::RESOURCE_SAMPLER, 1, &extra) == Registry::RESULT_REGISTRY_FULL);
    assert(registry.resource_count() == Registry::MAX_RESOURCES);
}

int main() {
    test_revision_and_fence_retirement();
    test_recording_cancel_and_generation_safety();
    test_budget_and_invalid_inputs();
    test_registry_capacity();
    return 0;
}
