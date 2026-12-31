#include <assert.h>

#include "xbox360_gpu_frame_preflight.h"

typedef Xbox360GpuFramePreflight Preflight;

static Preflight::Operation clear_op() {
    Preflight::Operation op;
    op.type = Preflight::OP_CLEAR;
    return op;
}

static Preflight::Operation triangle_op(uint32_t vertices, uint64_t bytes) {
    Preflight::Operation op;
    op.type = Preflight::OP_OPAQUE_TRIANGLES;
    op.vertex_count = vertices;
    op.upload_bytes = bytes;
    return op;
}

static Preflight::Operation unsupported_op(Preflight::OperationType type) {
    Preflight::Operation op;
    op.type = type;
    return op;
}

static void test_complete_frame_acceptance() {
    Preflight::Config config;
    config.max_operations = 8;
    config.max_vertices = 18;
    config.max_upload_bytes = 384;
    Preflight preflight(config);

    assert(preflight.get_state() == Preflight::STATE_IDLE);
    assert(preflight.requires_cpu_fallback());
    assert(preflight.begin_frame() == Preflight::RESULT_OK);
    assert(preflight.record(clear_op()) == Preflight::RESULT_OK);
    assert(preflight.record(triangle_op(6, 192)) == Preflight::RESULT_OK);
    assert(preflight.record(unsupported_op(Preflight::OP_PERSISTENT_VERTEX_BUFFER)) ==
            Preflight::RESULT_INVALID_ARGUMENT);
    assert(preflight.get_reject_reason() == Preflight::REJECT_MALFORMED_OPERATION);
    assert(preflight.abort_frame() == Preflight::RESULT_OK);

    assert(preflight.begin_frame() == Preflight::RESULT_OK);
    assert(preflight.record(clear_op()) == Preflight::RESULT_OK);
    assert(preflight.record(triangle_op(6, 192)) == Preflight::RESULT_OK);
    Preflight::Operation persistent;
    persistent.type = Preflight::OP_PERSISTENT_VERTEX_BUFFER;
    persistent.vertex_count = 3;
    assert(preflight.record(persistent) == Preflight::RESULT_OK);
    Preflight::Operation indexed;
    indexed.type = Preflight::OP_PERSISTENT_INDEXED_TRIANGLES;
    indexed.vertex_count = 3;
    assert(preflight.record(indexed) == Preflight::RESULT_OK);
    Preflight::Operation textured;
    textured.type = Preflight::OP_TEXTURED_TRIANGLES;
    textured.vertex_count = 3;
    textured.upload_bytes = 72;
    assert(preflight.record(textured) == Preflight::RESULT_OK);
    assert(preflight.record(triangle_op(3, 96)) == Preflight::RESULT_OK);
    assert(preflight.finish_preflight() == Preflight::RESULT_OK);
    assert(preflight.get_state() == Preflight::STATE_ACCEPTED);
    assert(preflight.requires_cpu_fallback());

    const Preflight::Stats &stats = preflight.get_stats();
    assert(stats.operation_count == 6);
    assert(stats.vertex_count == 18);
    assert(stats.upload_bytes == 360);
    assert(preflight.mark_submitted() == Preflight::RESULT_OK);
    assert(preflight.get_state() == Preflight::STATE_SUBMITTED);
    assert(preflight.gpu_frame_submitted());
    assert(!preflight.requires_cpu_fallback());
}

static void test_late_unsupported_operation_rejects_whole_frame() {
    Preflight preflight;
    assert(preflight.begin_frame() == Preflight::RESULT_OK);
    assert(preflight.record(clear_op()) == Preflight::RESULT_OK);
    assert(preflight.record(triangle_op(3, 96)) == Preflight::RESULT_OK);

    // A CanvasItem discovered after accepted mesh draws still rejects the
    // complete frame; previously recorded GPU work may not be submitted.
    assert(preflight.record(unsupported_op(Preflight::OP_CANVAS_ITEMS)) ==
            Preflight::RESULT_UNSUPPORTED);
    assert(preflight.get_state() == Preflight::STATE_REJECTED);
    assert(preflight.get_reject_reason() == Preflight::REJECT_UNSUPPORTED_OPERATION);
    assert(preflight.get_rejected_operation() == Preflight::OP_CANVAS_ITEMS);
    assert(preflight.finish_preflight() == Preflight::RESULT_FRAME_REJECTED);
    assert(preflight.mark_submitted() == Preflight::RESULT_FRAME_REJECTED);
    assert(preflight.requires_cpu_fallback());
}

static void test_command_vertex_and_upload_limits() {
    Preflight::Config config;
    config.max_operations = 2;
    config.max_vertices = 6;
    config.max_upload_bytes = 192;
    Preflight preflight(config);

    assert(preflight.begin_frame() == Preflight::RESULT_OK);
    assert(preflight.record(clear_op()) == Preflight::RESULT_OK);
    assert(preflight.record(triangle_op(6, 192)) == Preflight::RESULT_OK);
    assert(preflight.record(triangle_op(3, 96)) == Preflight::RESULT_OUT_OF_MEMORY);
    assert(preflight.get_reject_reason() == Preflight::REJECT_COMMAND_LIMIT);
    assert(preflight.requires_cpu_fallback());

    config.max_operations = 3;
    Preflight vertex_limited(config);
    assert(vertex_limited.begin_frame() == Preflight::RESULT_OK);
    assert(vertex_limited.record(clear_op()) == Preflight::RESULT_OK);
    assert(vertex_limited.record(triangle_op(6, 192)) == Preflight::RESULT_OK);
    assert(vertex_limited.record(triangle_op(3, 96)) == Preflight::RESULT_OUT_OF_MEMORY);
    assert(vertex_limited.get_reject_reason() == Preflight::REJECT_VERTEX_LIMIT);
    assert(vertex_limited.finish_preflight() == Preflight::RESULT_FRAME_REJECTED);

    config.max_operations = 4;
    config.max_vertices = 12;
    Preflight upload_limited(config);
    assert(upload_limited.begin_frame() == Preflight::RESULT_OK);
    assert(upload_limited.record(clear_op()) == Preflight::RESULT_OK);
    assert(upload_limited.record(triangle_op(6, 192)) == Preflight::RESULT_OK);
    assert(upload_limited.record(triangle_op(3, 96)) == Preflight::RESULT_OUT_OF_MEMORY);
    assert(upload_limited.get_reject_reason() == Preflight::REJECT_UPLOAD_BUDGET);
}

static void test_affine_triangle_operation_is_budgeted() {
    Preflight::Config config;
    config.max_vertices = 6;
    config.max_upload_bytes = 192;
    Preflight preflight(config);
    assert(preflight.begin_frame() == Preflight::RESULT_OK);
    assert(preflight.record(clear_op()) == Preflight::RESULT_OK);
    Preflight::Operation affine;
    affine.type = Preflight::OP_AFFINE_TRIANGLES;
    affine.vertex_count = 3;
    affine.upload_bytes = 3u * 20u;
    assert(preflight.record(affine) == Preflight::RESULT_OK);
    assert(preflight.finish_preflight() == Preflight::RESULT_OK);
    assert(preflight.get_stats().vertex_count == 3);
    assert(preflight.get_stats().upload_bytes == 60);
    assert(preflight.requires_cpu_fallback());
    assert(preflight.mark_submitted() == Preflight::RESULT_OK);
    assert(!preflight.requires_cpu_fallback());

    assert(preflight.begin_frame() == Preflight::RESULT_OK);
    assert(preflight.record(clear_op()) == Preflight::RESULT_OK);
    affine.vertex_count = 9;
    affine.upload_bytes = 180;
    assert(preflight.record(affine) == Preflight::RESULT_OUT_OF_MEMORY);
    assert(preflight.get_reject_reason() == Preflight::REJECT_VERTEX_LIMIT);
    assert(preflight.requires_cpu_fallback());
}

static void test_clear_is_single_and_must_precede_draws() {
    Preflight preflight;
    assert(preflight.begin_frame() == Preflight::RESULT_OK);
    assert(preflight.record(triangle_op(3, 96)) == Preflight::RESULT_INVALID_STATE);
    assert(preflight.get_reject_reason() == Preflight::REJECT_MALFORMED_OPERATION);
    assert(preflight.abort_frame() == Preflight::RESULT_OK);

    assert(preflight.begin_frame() == Preflight::RESULT_OK);
    assert(preflight.record(clear_op()) == Preflight::RESULT_OK);
    assert(preflight.record(clear_op()) == Preflight::RESULT_INVALID_ARGUMENT);
    assert(preflight.get_reject_reason() == Preflight::REJECT_MALFORMED_OPERATION);
    assert(preflight.abort_frame() == Preflight::RESULT_OK);

    assert(preflight.begin_frame() == Preflight::RESULT_OK);
    assert(preflight.finish_preflight() == Preflight::RESULT_INVALID_STATE);
    assert(preflight.get_reject_reason() == Preflight::REJECT_MALFORMED_OPERATION);
}

static void test_malformed_operations_and_recovery() {
    Preflight preflight;
    assert(preflight.begin_frame() == Preflight::RESULT_OK);
    assert(preflight.record(clear_op()) == Preflight::RESULT_OK);
    assert(preflight.record(triangle_op(4, 128)) == Preflight::RESULT_INVALID_ARGUMENT);
    assert(preflight.get_reject_reason() == Preflight::REJECT_MALFORMED_OPERATION);
    assert(preflight.record(clear_op()) == Preflight::RESULT_FRAME_REJECTED);
    assert(preflight.abort_frame() == Preflight::RESULT_OK);
    assert(preflight.requires_cpu_fallback());

    assert(preflight.begin_frame() == Preflight::RESULT_OK);
    assert(preflight.record(clear_op()) == Preflight::RESULT_OK);
    Preflight::Operation malformed_clear = clear_op();
    malformed_clear.upload_bytes = 4;
    assert(preflight.record(malformed_clear) == Preflight::RESULT_INVALID_ARGUMENT);
    assert(preflight.get_rejected_operation() == Preflight::OP_CLEAR);

    assert(preflight.begin_frame() == Preflight::RESULT_OK);
    assert(preflight.record(clear_op()) == Preflight::RESULT_OK);
    assert(preflight.finish_preflight() == Preflight::RESULT_OK);
    assert(preflight.submission_failed() == Preflight::RESULT_FRAME_REJECTED);
    assert(preflight.get_reject_reason() == Preflight::REJECT_SUBMISSION_FAILURE);
    assert(preflight.requires_cpu_fallback());
}

static void test_invalid_configuration_and_states() {
    Preflight::Config invalid;
    invalid.max_operations = 0;
    Preflight preflight(invalid);
    assert(preflight.begin_frame() == Preflight::RESULT_INVALID_ARGUMENT);
    assert(preflight.get_state() == Preflight::STATE_REJECTED);

    Preflight valid;
    assert(valid.record(clear_op()) == Preflight::RESULT_INVALID_STATE);
    assert(valid.mark_submitted() == Preflight::RESULT_INVALID_STATE);
    assert(valid.begin_frame() == Preflight::RESULT_OK);
    assert(valid.finish_preflight() == Preflight::RESULT_INVALID_STATE);
    assert(valid.get_reject_reason() == Preflight::REJECT_MALFORMED_OPERATION);
    assert(valid.abort_frame() == Preflight::RESULT_OK);
    assert(valid.begin_frame() == Preflight::RESULT_OK);
    assert(valid.record(clear_op()) == Preflight::RESULT_OK);
    assert(valid.finish_preflight() == Preflight::RESULT_OK);
    assert(valid.begin_frame() == Preflight::RESULT_INVALID_STATE);
    assert(valid.abort_frame() == Preflight::RESULT_OK);
    assert(valid.begin_frame() == Preflight::RESULT_OK);
    assert(valid.abort_frame() == Preflight::RESULT_OK);
}

int main() {
    test_complete_frame_acceptance();
    test_late_unsupported_operation_rejects_whole_frame();
    test_command_vertex_and_upload_limits();
    test_affine_triangle_operation_is_budgeted();
    test_clear_is_single_and_must_precede_draws();
    test_malformed_operations_and_recovery();
    test_invalid_configuration_and_states();
    return 0;
}
