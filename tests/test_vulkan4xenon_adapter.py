#!/usr/bin/env python3
"""Source contracts for the standalone pinned Vulkan4xenon device adapter."""

from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
PORT = ROOT / "godot-port/platform/xbox360"
DECISION = ROOT / "docs/GPU_RENDERER_BACKEND_DECISION.md"


class Vulkan4xenonAdapterTests(unittest.TestCase):
    def test_adapter_uses_private_vulkan_handles_and_neutral_public_contract(self):
        public = (PORT / "vulkan4xenon_gpu_device.h").read_text(encoding="utf-8")
        source = (PORT / "vulkan4xenon_gpu_device.cpp").read_text(encoding="utf-8")
        neutral = (PORT / "xbox360_gpu_device.h").read_text(encoding="utf-8")
        self.assertIn("class Xbox360Vulkan4xenonGpuDevice : public Xbox360GpuDevice", public)
        self.assertIn("struct State;", public)
        self.assertNotIn("#include <vulkan/", public)
        self.assertNotIn("VkDevice", public)
        self.assertIn("vkCreateInstance", source)
        self.assertIn("vkCreateDevice", source)
        self.assertIn("vkCreateDisplayPlaneSurfaceKHR", source)
        self.assertIn("vkCreateSwapchainKHR", source)
        self.assertIn("vkCreateGraphicsPipelines", source)
        self.assertIn("vkQueueSubmit", source)
        self.assertIn("vkQueuePresentKHR", source)
        self.assertIn("VK_PRESENT_MODE_FIFO_KHR", source)
        self.assertIn("Xbox360GpuDevice", neutral)

    def test_adapter_rejects_unavailable_formats_and_memory_types(self):
        source = (PORT / "vulkan4xenon_gpu_device.cpp").read_text(encoding="utf-8")
        self.assertIn("VK_FORMAT_B8G8R8A8_UNORM", source)
        self.assertIn("VK_FORMAT_D24_UNORM_S8_UINT", source)
        self.assertIn("VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT", source)
        self.assertIn("VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT", source)
        self.assertIn("VK_MEMORY_PROPERTY_HOST_COHERENT_BIT", source)
        self.assertIn("vkGetPhysicalDeviceSurfaceSupportKHR", source)
        self.assertIn("VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT", source)
        self.assertIn("VULKAN4XENON_IMAGE_COUNT = 3", source)

    def test_adapter_does_not_reuse_vertex_buffer_or_semaphores_after_failed_submission(self):
        source = (PORT / "vulkan4xenon_gpu_device.cpp").read_text(encoding="utf-8")
        submit = source[source.index("Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::submit_and_present"):
                        source.index("void Xbox360Vulkan4xenonGpuDevice::abort_frame")]
        # The recorded framebuffer must belong to the image acquired for this frame.
        self.assertLess(submit.index("vkAcquireNextImageKHR"),
                        submit.index("framebuffers[state->image_index]"))
        self.assertLess(submit.index("vkEndCommandBuffer"), submit.index("vkResetFences"))
        self.assertLess(submit.index("vkResetFences"), submit.index("vkQueueSubmit"))
        self.assertIn("state->initialized = false;", submit)
        self.assertIn("state->submission_pending = true;", submit)
        self.assertIn("if (idle_result != VK_SUCCESS)", submit)
        self.assertIn("state->submission_pending = true;", submit)
        begin = source[source.index("Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::begin_frame"):
                       source.index("Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::clear")]
        self.assertIn("!state->initialized", begin)
        idle = source[source.index("Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::wait_idle"):
                      source.index("void Xbox360Vulkan4xenonGpuDevice::shutdown")]
        self.assertIn("vkWaitForFences", idle)
        self.assertIn("return RESULT_SUBMISSION_FAILED;", idle)
        self.assertIn("vkDeviceWaitIdle(state->device)", idle)
        pending = idle[idle.index("if (state->submission_pending)"):
                       idle.index("(void)timeout_ms;")]
        self.assertIn("vkWaitForFences", pending)
        self.assertNotIn("vkDeviceWaitIdle(state->device)", pending)

    def test_adapter_preflight_covers_operations_and_submission_failure_paths(self):
        source = (PORT / "vulkan4xenon_gpu_device.cpp").read_text(encoding="utf-8")
        for token in (
            "frame_preflight.begin_frame()",
            "frame_preflight.record(operation)",
            "frame_preflight.finish_preflight()",
            "frame_preflight.mark_submitted()",
            "fail_frame_preflight(state->frame_preflight)",
            "(void)preflight.abort_frame();",
        ):
            self.assertIn(token, source)
        submit = source[source.index("Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::submit_and_present"):
                        source.index("void Xbox360Vulkan4xenonGpuDevice::abort_frame")]
        for failed_call in (
            "vkWaitForFences",
            "vkAcquireNextImageKHR",
            "vkResetCommandBuffer",
            "vkBeginCommandBuffer",
            "vkEndCommandBuffer",
            "vkResetFences",
            "vkQueueSubmit",
            "vkQueuePresentKHR",
            "vkQueueWaitIdle",
        ):
            self.assertIn(failed_call, submit)
        self.assertIn("fail_frame_preflight(state->frame_preflight)", submit)

    def test_typed_resource_updates_and_destroys_check_registry_kind(self):
        source = (PORT / "vulkan4xenon_gpu_device.cpp").read_text(encoding="utf-8")
        methods = (
            ("update_vertex_buffer", "RESOURCE_VERTEX_BUFFER"),
            ("update_index_buffer", "RESOURCE_INDEX_BUFFER"),
            ("destroy_vertex_buffer", "RESOURCE_VERTEX_BUFFER"),
            ("destroy_index_buffer", "RESOURCE_INDEX_BUFFER"),
        )
        for method, kind in methods:
            start = source.index("Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::" + method)
            end = source.index("\n}\n", start)
            body = source[start:end]
            self.assertIn("resource_registry.resolve", body, method)
            self.assertIn("resource_registry.inspect", body, method)
            self.assertIn("current_info.kind != Xbox360GpuResourceRegistry::" + kind, body, method)

    def test_rgba8_texture_upload_sampling_and_fence_lifetime(self):
        source = (PORT / "vulkan4xenon_gpu_device.cpp").read_text(encoding="utf-8")
        public = (PORT / "xbox360_gpu_device.h").read_text(encoding="utf-8")
        smoke = (ROOT / "tests/xbox360_vulkan4xenon_smoke.cpp").read_text(encoding="utf-8")
        for token in (
            "FEATURE_RGBA8_TEXTURES",
            "FEATURE_TEXTURED_TRIANGLES",
            "create_texture_rgba8",
            "update_texture_rgba8",
            "destroy_texture",
            "draw_opaque_textured_triangles",
            "struct TextureVertex",
        ):
            self.assertIn(token, public)
        for token in (
            "VK_FORMAT_R8G8B8A8_UNORM",
            "VK_IMAGE_USAGE_SAMPLED_BIT",
            "VK_IMAGE_USAGE_TRANSFER_DST_BIT",
            "vkCmdCopyBufferToImage",
            "VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL",
            "VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL",
            "VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER",
            "vkCreateDescriptorSetLayout",
            "vkCreateSampler",
            "vkCmdBindDescriptorSets",
            "state->texture_pipeline",
            "resource_registry.pin(to_registry_reference(texture_reference))",
            "state->frame_texture_reference, resource_fence_value",
            "destroy_native_texture",
            "row[(size_t)x * 4u + 3u] != 255u",
            "return Xbox360GpuDevice::RESULT_DEVICE_LOST;",
            "result = vkQueueSubmit(queue, 1, &submit_info, VK_NULL_HANDLE)",
            "result = vkQueueWaitIdle(queue)",
            "pending_texture_upload = native",
            "pending_texture_upload_active = true",
        ):
            self.assertIn(token, source)
        upload = source[source.index("static Xbox360GpuDevice::Result allocate_native_texture_rgba8"):
                        source.index("struct Xbox360Vulkan4xenonGpuDevice::State")]
        upload_cleanup = source[source.index("static void destroy_native_texture_upload"):
                                source.index("static void destroy_native_texture(")]
        self.assertLess(upload_cleanup.index("vkFreeCommandBuffers"),
                        upload_cleanup.index("vkUnmapMemory"))
        self.assertLess(upload_cleanup.index("vkUnmapMemory"),
                        upload_cleanup.index("vkDestroyBuffer"))
        self.assertLess(upload_cleanup.index("vkDestroyBuffer"),
                        upload_cleanup.index("vkFreeMemory"))
        command_alloc_failure = upload[upload.index("vkAllocateCommandBuffers"):
                                       upload.index("VkCommandBufferBeginInfo")]
        self.assertIn("destroy_native_texture(device, command_pool, out_resource)",
                      command_alloc_failure)
        staging_memory_failure = upload[upload.index("if (upload_memory_type == UINT32_MAX)"):
                                           upload.index("VkMemoryAllocateInfo staging_allocation")]
        self.assertIn("destroy_native_texture(device, command_pool, out_resource)",
                      staging_memory_failure)
        self.assertNotIn("vkDestroyBuffer", staging_memory_failure)
        successful_upload_cleanup = upload[upload.index("destroy_native_texture_upload(device, command_pool, out_resource)"):
                                           upload.index("if (result != VK_SUCCESS)", upload.index("destroy_native_texture_upload(device, command_pool, out_resource)"))]
        self.assertIn("destroy_native_texture_upload", successful_upload_cleanup)
        queue_wait = upload.index("result = vkQueueWaitIdle(queue)")
        queue_drain_failure = upload[queue_wait:
                                     upload.index("destroy_native_texture_upload(device, command_pool, out_resource)", queue_wait)]
        self.assertIn("RESULT_DEVICE_LOST", queue_drain_failure)
        self.assertNotIn("destroy_native_texture_upload", queue_drain_failure)
        self.assertNotIn("vkDestroyBuffer", queue_drain_failure)
        self.assertNotIn("vkFreeMemory", queue_drain_failure)
        shutdown = source[source.index("void Xbox360Vulkan4xenonGpuDevice::shutdown()"):]
        self.assertIn("destroy_native_texture(state->device, state->command_pool,", shutdown)
        self.assertIn("&state->pending_texture_upload", shutdown)
        self.assertIn("device.create_texture_rgba8(2, 2", smoke)
        self.assertIn("device.draw_opaque_textured_triangles(textured_triangle, 3, texture)", smoke)
        self.assertIn("device.update_texture_rgba8(texture.handle", smoke)
        self.assertIn("device.destroy_texture(updated_texture.handle)", smoke)
        draw_pos = smoke.index("device.draw_opaque_textured_triangles(textured_triangle, 3, texture)")
        update_pos = smoke.index("device.update_texture_rgba8(texture.handle", draw_pos)
        submit_pos = smoke.index("device.submit_and_present()", update_pos)
        self.assertLess(draw_pos, update_pos)
        self.assertLess(update_pos, submit_pos)

    def test_affine_transform_shader_uses_pinned_uniform_matrix_pipeline(self):
        source = (PORT / "vulkan4xenon_gpu_device.cpp").read_text(encoding="utf-8")
        public = (PORT / "xbox360_gpu_device.h").read_text(encoding="utf-8")
        shader_header = (PORT / "vulkan4xenon_smoke_shaders.h").read_text(encoding="utf-8")
        shader_source = (PORT / "vulkan4xenon_smoke_shaders.c").read_text(encoding="utf-8")
        smoke = (ROOT / "tests/xbox360_vulkan4xenon_smoke.cpp").read_text(encoding="utf-8")
        self.assertIn("FEATURE_AFFINE_TRANSFORMS", public)
        self.assertIn("struct TransformVertex", public)
        self.assertIn("draw_affine_opaque_triangles", public)
        self.assertIn("XBOX360_V4X_MATRIX_INDEX_VERT_SPIRV_BYTES = 1716", shader_header)
        self.assertIn("0x7FE8FDDA40D6F24Full", shader_source)
        for token in (
            "xbox360_v4x_matrix_index_vert_spirv",
            "xbox360_v4x_matrix_index_vert_container",
            "xbox360_v4x_matrix_index_vert_resources",
        ):
            self.assertIn(token, shader_source)
        for token in (
            "maxUniformBufferRange >= 256u",
            "VK_FORMAT_R32G32B32A32_SFLOAT",
            "VK_FORMAT_R32_SFLOAT",
            "VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT",
            "FEATURE_AFFINE_TRANSFORMS",
            "VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT",
            "VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER",
            "XBOX360_V4X_MATRIX_INDEX_VERT_SPIRV_BYTES",
            "transform_vertex_shader",
            "transform_pipeline",
            "transform_descriptor_set",
            "offsetof(TransformVertex, matrix_index)",
            "VK_FORMAT_R32_SFLOAT",
            "matrix_index != 0.0f",
            "position[3] < 0.999f",
            "memcpy(state->mapped_transform_uniforms, transform_rows, 12u * sizeof(float))",
            "(uint8_t *)state->mapped_transform_uniforms + 192u",
            "state->frame_uses_affine = true",
            "vkCmdBindDescriptorSets",
        ):
            self.assertIn(token, source)
        self.assertIn("draw_affine_opaque_triangles(", smoke)
        self.assertIn("FEATURE_AFFINE_TRANSFORMS", smoke)
        self.assertIn("affine_rows[12]", smoke)

    def test_affine_transform_pipeline_resources_are_destroyed_before_device_teardown(self):
        source = (PORT / "vulkan4xenon_gpu_device.cpp").read_text(encoding="utf-8")
        shutdown = source[source.index("void Xbox360Vulkan4xenonGpuDevice::shutdown"):
                          source.index("uint32_t Xbox360Vulkan4xenonGpuDevice::recorded_vertex_count")]
        for token in (
            "vkDestroyPipeline(state->device, state->transform_pipeline",
            "vkDestroyPipelineLayout(state->device, state->transform_pipeline_layout",
            "vkDestroyShaderModule(state->device, state->transform_vertex_shader",
            "vkDestroyDescriptorPool(state->device, state->transform_descriptor_pool",
            "vkDestroyDescriptorSetLayout(state->device, state->transform_descriptor_set_layout",
            "vkUnmapMemory(state->device, state->transform_uniform_memory)",
            "vkDestroyBuffer(state->device, state->transform_uniform_buffer",
            "vkFreeMemory(state->device, state->transform_uniform_memory",
        ):
            self.assertIn(token, shutdown)
        self.assertLess(shutdown.index("vkDestroyBuffer(state->device, state->transform_uniform_buffer"),
                        shutdown.index("vkFreeMemory(state->device, state->transform_uniform_memory"))

    def test_persistent_indexed_meshes_pin_both_buffers_and_draw_indexed(self):
        source = (PORT / "vulkan4xenon_gpu_device.cpp").read_text(encoding="utf-8")
        public = (PORT / "xbox360_gpu_device.h").read_text(encoding="utf-8")
        smoke = (ROOT / "tests/xbox360_vulkan4xenon_smoke.cpp").read_text(encoding="utf-8")
        for token in (
            "FEATURE_INDEXED_TRIANGLES",
            "create_index_buffer",
            "update_index_buffer",
            "destroy_index_buffer",
            "draw_opaque_indexed_triangles",
        ):
            self.assertIn(token, public)
        for token in (
            "VK_BUFFER_USAGE_INDEX_BUFFER_BIT",
            "VK_INDEX_TYPE_UINT32",
            "vkCmdBindIndexBuffer",
            "vkCmdDrawIndexed",
            "resource_registry.pin(to_registry_reference(vertex_reference))",
            "resource_registry.pin(to_registry_reference(index_reference))",
            "resource_registry.mark_submitted(",
            "state->frame_index_resource_reference, resource_fence_value",
            "destroy_native_index_buffer",
            "RESOURCE_INDEX_BUFFER",
        ):
            self.assertIn(token, source)
        submit = source[source.index("Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::submit_and_present"):
                        source.index("void Xbox360Vulkan4xenonGpuDevice::abort_frame")]
        self.assertIn("frame_uses_index_buffer", submit)
        self.assertIn("frame_index_count", submit)
        self.assertIn("vkCmdDrawIndexed", submit)
        self.assertIn("device.create_index_buffer(triangle_indices, 3", smoke)
        self.assertIn("device.update_index_buffer(index_buffer.handle", smoke)
        self.assertIn("draw_opaque_indexed_triangles", smoke)
        self.assertIn("destroy_index_buffer(updated_index_buffer.handle)", smoke)

    def test_persistent_vertex_buffers_are_revisioned_and_fence_retired(self):
        source = (PORT / "vulkan4xenon_gpu_device.cpp").read_text(encoding="utf-8")
        public = (PORT / "xbox360_gpu_device.h").read_text(encoding="utf-8")
        smoke = (ROOT / "tests/xbox360_vulkan4xenon_smoke.cpp").read_text(encoding="utf-8")
        self.assertIn("FEATURE_PERSISTENT_VERTEX_BUFFERS", public)
        self.assertIn("create_vertex_buffer", public)
        self.assertIn("update_vertex_buffer", public)
        self.assertIn("destroy_vertex_buffer", public)
        self.assertIn("draw_opaque_vertex_buffer", public)
        for token in (
            "vkCreateBuffer",
            "vkAllocateMemory",
            "vkBindBufferMemory",
            "vkMapMemory",
            "vkDestroyBuffer",
            "vkFreeMemory",
            "resource_registry.create",
            "resource_registry.update",
            "resource_registry.pin",
            "resource_registry.mark_submitted",
            "resource_registry.collect",
            "collect_retired_resources",
        ):
            self.assertIn(token, source)
        submit = source[source.index("Xbox360GpuDevice::Result Xbox360Vulkan4xenonGpuDevice::submit_and_present"):]
        self.assertLess(submit.index("mark_submitted"), submit.index("vkQueueSubmit"))
        self.assertIn("completed_fence_value = state->submitted_fence_value", source)
        self.assertIn("idle_result = vkDeviceWaitIdle(state->device)", source)
        self.assertIn("destroy_native_vertex_buffer(state->device", source)
        self.assertIn("create_vertex_buffer(triangle, 3", smoke)
        self.assertIn("update_vertex_buffer(vertex_buffer.handle", smoke)
        self.assertIn("draw_opaque_vertex_buffer", smoke)
        self.assertIn("destroy_vertex_buffer(updated_vertex_buffer.handle)", smoke)

    def test_smoke_shader_bundle_matches_pinned_upstream_triangle_fixture(self):
        header = (PORT / "vulkan4xenon_smoke_shaders.h").read_text(encoding="utf-8")
        source = (PORT / "vulkan4xenon_smoke_shaders.c").read_text(encoding="utf-8")
        self.assertIn("XBOX360_V4X_TRIANGLE_VERT_SPIRV_BYTES = 840", header)
        self.assertIn("XBOX360_V4X_TRIANGLE_FRAG_SPIRV_BYTES = 372", header)
        self.assertIn("XBOX360_V4X_TEXTURE_VERT_SPIRV_BYTES = 888", header)
        self.assertIn("XBOX360_V4X_TEXTURE_FRAG_SPIRV_BYTES = 556", header)
        self.assertIn("XBOX360_V4X_MATRIX_INDEX_VERT_SPIRV_BYTES = 1716", header)
        self.assertIn("0x1497DA5509A7A8C3ull", source)
        self.assertIn("0x58184EA43D98582Cull", source)
        self.assertIn("0x44C70BCFE37A5B64ull", source)
        self.assertIn("0xF6F8C61514FAA97Cull", source)
        self.assertIn("0x7FE8FDDA40D6F24Full", source)
        self.assertIn("V4X_RESOURCE_INSTANCE", source)
        self.assertIn("const V4xShaderBundle v4x_shader_bundle", source)
        for name in (
            "xbox360_v4x_triangle_vert_spirv",
            "xbox360_v4x_triangle_vert_container",
            "xbox360_v4x_triangle_vert_instanced_container",
            "xbox360_v4x_triangle_frag_spirv",
            "xbox360_v4x_triangle_frag_container",
            "xbox360_v4x_texture_vert_spirv",
            "xbox360_v4x_texture_vert_container",
            "xbox360_v4x_texture_frag_spirv",
            "xbox360_v4x_texture_frag_container",
            "xbox360_v4x_matrix_index_vert_spirv",
            "xbox360_v4x_matrix_index_vert_container",
            "xbox360_v4x_matrix_index_vert_resources",
        ):
            self.assertIn(name + "[] = {", source)

        def spirv_words(name):
            match = re.search(
                r"(?:const|static const) uint32_t " + re.escape(name) + r"\[\] = \{(.*?)\};",
                source,
                re.S,
            )
            self.assertIsNotNone(match, name)
            return [int(word, 16) for word in re.findall(r"0x([0-9A-Fa-f]+)", match.group(1))]

        def fnv1a64(words):
            value = 0xCBF29CE484222325
            for word in words:
                for shift in (0, 8, 16, 24):
                    value ^= (word >> shift) & 0xFF
                    value = (value * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
            return value

        self.assertEqual(len(spirv_words("xbox360_v4x_triangle_vert_spirv")) * 4, 840)
        self.assertEqual(len(spirv_words("xbox360_v4x_triangle_frag_spirv")) * 4, 372)
        self.assertEqual(len(spirv_words("xbox360_v4x_texture_vert_spirv")) * 4, 888)
        self.assertEqual(len(spirv_words("xbox360_v4x_texture_frag_spirv")) * 4, 556)
        self.assertEqual(len(spirv_words("xbox360_v4x_matrix_index_vert_spirv")) * 4, 1716)
        self.assertEqual(fnv1a64(spirv_words("xbox360_v4x_triangle_vert_spirv")), 0x1497DA5509A7A8C3)
        self.assertEqual(fnv1a64(spirv_words("xbox360_v4x_triangle_frag_spirv")), 0x58184EA43D98582C)
        self.assertEqual(fnv1a64(spirv_words("xbox360_v4x_texture_vert_spirv")), 0x44C70BCFE37A5B64)
        self.assertEqual(fnv1a64(spirv_words("xbox360_v4x_texture_frag_spirv")), 0xF6F8C61514FAA97C)
        self.assertEqual(fnv1a64(spirv_words("xbox360_v4x_matrix_index_vert_spirv")), 0x7FE8FDDA40D6F24F)

    def test_console_smoke_build_is_part_of_pinned_vulkan_workflow(self):
        script = (ROOT / "scripts/build_vulkan4xenon_smoke.sh").read_text(encoding="utf-8")
        workflow = (ROOT / ".github/workflows/vulkan4xenon-validation.yml").read_text(encoding="utf-8")
        smoke = (ROOT / "tests/xbox360_vulkan4xenon_smoke.cpp").read_text(encoding="utf-8")
        self.assertIn("libvulkan4xenon.a", script)
        self.assertIn("libxsdk.a", script)
        self.assertIn("elf2xex.py", script)
        self.assertIn("xbox360_vulkan4xenon_smoke.xex", script)
        self.assertIn("Build Godot Vulkan4xenon API adapter smoke XEX", workflow)
        self.assertIn("xbox360_vulkan4xenon_smoke.xex", workflow)
        self.assertIn("draw_opaque_triangles(triangle, 3)", smoke)
        self.assertIn("submit_and_present()", smoke)


if __name__ == "__main__":
    unittest.main()
