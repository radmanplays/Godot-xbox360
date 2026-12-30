#ifndef XBOX360_GPU_FRAME_PREFLIGHT_H
#define XBOX360_GPU_FRAME_PREFLIGHT_H

#include <stdint.h>

/*
 * Host-testable whole-frame acceptance state machine.
 *
 * The first renderer slice accepts only a screen clear and opaque triangle
 * lists. Every other present-affecting operation rejects the whole frame.
 * This class captures validation/accounting metadata, not draw payloads or
 * CPU replay commands; RasterizerXbox360 must still feed every engine
 * operation through it before selecting a backend.
 */
class Xbox360GpuFramePreflight {
public:
    enum State {
        STATE_IDLE,
        STATE_RECORDING,
        STATE_ACCEPTED,
        STATE_REJECTED,
        STATE_SUBMITTED,
        STATE_ABORTED
    };

    enum OperationType {
        OP_CLEAR,
        OP_OPAQUE_TRIANGLES,
        OP_PERSISTENT_VERTEX_BUFFER,
        OP_PERSISTENT_INDEXED_TRIANGLES,
        OP_TEXTURED_TRIANGLES,
        OP_AFFINE_TRIANGLES,
        OP_TARGET_CHANGE,
        OP_CANVAS_ITEMS,
        OP_BLIT,
        OP_VIEWPORT_COMPOSITE,
        OP_TRANSPARENT_DRAW,
        OP_POST_PROCESS,
        OP_UNKNOWN
    };

    enum RejectReason {
        REJECT_NONE,
        REJECT_UNSUPPORTED_OPERATION,
        REJECT_MALFORMED_OPERATION,
        REJECT_COMMAND_LIMIT,
        REJECT_VERTEX_LIMIT,
        REJECT_UPLOAD_BUDGET,
        REJECT_SUBMISSION_FAILURE,
        REJECT_ABORTED
    };

    enum Result {
        RESULT_OK,
        RESULT_INVALID_ARGUMENT,
        RESULT_INVALID_STATE,
        RESULT_UNSUPPORTED,
        RESULT_OUT_OF_MEMORY,
        RESULT_FRAME_REJECTED
    };

    struct Config {
        uint32_t max_operations;
        uint32_t max_vertices;
        uint64_t max_upload_bytes;

        Config() : max_operations(4096), max_vertices(32768),
                max_upload_bytes(4u * 1024u * 1024u) {}
    };

    struct Operation {
        OperationType type;
        uint32_t vertex_count;
        uint64_t upload_bytes;

        Operation() : type(OP_UNKNOWN), vertex_count(0), upload_bytes(0) {}
    };

    struct Stats {
        uint32_t operation_count;
        uint32_t vertex_count;
        uint64_t upload_bytes;

        Stats() : operation_count(0), vertex_count(0), upload_bytes(0) {}
    };

private:
    Config config;
    State state;
    RejectReason reject_reason;
    OperationType rejected_operation;
    Stats stats;
    bool clear_seen;
    bool draw_seen;

    static bool valid_config(const Config &p_config) {
        return p_config.max_operations > 0 &&
                p_config.max_vertices >= 3 &&
                p_config.max_upload_bytes > 0;
    }

    Result reject(RejectReason reason, OperationType operation, Result result) {
        if (state != STATE_REJECTED) {
            state = STATE_REJECTED;
            reject_reason = reason;
            rejected_operation = operation;
        }
        return result;
    }

public:
    explicit Xbox360GpuFramePreflight(const Config &p_config = Config()) :
            config(p_config), state(STATE_IDLE), reject_reason(REJECT_NONE),
            rejected_operation(OP_UNKNOWN), clear_seen(false), draw_seen(false) {
        if (!valid_config(config)) state = STATE_REJECTED;
    }

    Result begin_frame() {
        if (!valid_config(config)) return RESULT_INVALID_ARGUMENT;
        if (state == STATE_RECORDING || state == STATE_ACCEPTED) return RESULT_INVALID_STATE;
        state = STATE_RECORDING;
        reject_reason = REJECT_NONE;
        rejected_operation = OP_UNKNOWN;
        stats = Stats();
        clear_seen = false;
        draw_seen = false;
        return RESULT_OK;
    }

    Result record(const Operation &operation) {
        if (state == STATE_REJECTED) return RESULT_FRAME_REJECTED;
        if (state != STATE_RECORDING) return RESULT_INVALID_STATE;
        if (stats.operation_count >= config.max_operations)
            return reject(REJECT_COMMAND_LIMIT, operation.type, RESULT_OUT_OF_MEMORY);
        ++stats.operation_count;

        if (operation.type == OP_CLEAR) {
            if (clear_seen || draw_seen || operation.vertex_count != 0 ||
                    operation.upload_bytes != 0)
                return reject(REJECT_MALFORMED_OPERATION, operation.type, RESULT_INVALID_ARGUMENT);
            clear_seen = true;
            return RESULT_OK;
        }

        const bool persistent_vertex_buffer =
                operation.type == OP_PERSISTENT_VERTEX_BUFFER;
        const bool persistent_indexed_triangles =
                operation.type == OP_PERSISTENT_INDEXED_TRIANGLES;
        if (!clear_seen)
            return reject(REJECT_MALFORMED_OPERATION, operation.type, RESULT_INVALID_STATE);
        const bool textured_triangles = operation.type == OP_TEXTURED_TRIANGLES;
        const bool affine_triangles = operation.type == OP_AFFINE_TRIANGLES;
        if (operation.type != OP_OPAQUE_TRIANGLES && !textured_triangles &&
                !affine_triangles && !persistent_vertex_buffer && !persistent_indexed_triangles)
            return reject(REJECT_UNSUPPORTED_OPERATION, operation.type, RESULT_UNSUPPORTED);

        if (operation.vertex_count == 0 || operation.vertex_count % 3u != 0 ||
                ((persistent_vertex_buffer || persistent_indexed_triangles) ?
                        operation.upload_bytes != 0 : operation.upload_bytes == 0))
            return reject(REJECT_MALFORMED_OPERATION, operation.type, RESULT_INVALID_ARGUMENT);

        if (operation.vertex_count > config.max_vertices - stats.vertex_count)
            return reject(REJECT_VERTEX_LIMIT, operation.type, RESULT_OUT_OF_MEMORY);
        if (!persistent_vertex_buffer && !persistent_indexed_triangles &&
                (stats.upload_bytes > config.max_upload_bytes ||
                 operation.upload_bytes > config.max_upload_bytes - stats.upload_bytes))
            return reject(REJECT_UPLOAD_BUDGET, operation.type, RESULT_OUT_OF_MEMORY);

        stats.vertex_count += operation.vertex_count;
        if (!persistent_vertex_buffer && !persistent_indexed_triangles)
            stats.upload_bytes += operation.upload_bytes;
        draw_seen = true;
        return RESULT_OK;
    }

    Result finish_preflight() {
        if (state == STATE_REJECTED) return RESULT_FRAME_REJECTED;
        if (state != STATE_RECORDING) return RESULT_INVALID_STATE;
        if (!clear_seen)
            return reject(REJECT_MALFORMED_OPERATION, OP_CLEAR, RESULT_INVALID_STATE);
        state = STATE_ACCEPTED;
        return RESULT_OK;
    }

    /* Called only after the backend has successfully submitted the full frame. */
    Result mark_submitted() {
        if (state == STATE_REJECTED) return RESULT_FRAME_REJECTED;
        if (state != STATE_ACCEPTED) return RESULT_INVALID_STATE;
        state = STATE_SUBMITTED;
        return RESULT_OK;
    }

    Result submission_failed() {
        if (state != STATE_ACCEPTED) return RESULT_INVALID_STATE;
        return reject(REJECT_SUBMISSION_FAILURE, OP_UNKNOWN, RESULT_FRAME_REJECTED);
    }

    Result abort_frame() {
        if (state != STATE_RECORDING && state != STATE_ACCEPTED && state != STATE_REJECTED)
            return RESULT_INVALID_STATE;
        if (state != STATE_REJECTED) {
            state = STATE_ABORTED;
            reject_reason = REJECT_ABORTED;
            rejected_operation = OP_UNKNOWN;
        }
        return RESULT_OK;
    }

    State get_state() const { return state; }
    RejectReason get_reject_reason() const { return reject_reason; }
    OperationType get_rejected_operation() const { return rejected_operation; }
    const Stats &get_stats() const { return stats; }

    /* The CPU frame remains authoritative until the GPU submission succeeds. */
    bool requires_cpu_fallback() const { return state != STATE_SUBMITTED; }
    bool gpu_frame_submitted() const { return state == STATE_SUBMITTED; }
};

#endif
