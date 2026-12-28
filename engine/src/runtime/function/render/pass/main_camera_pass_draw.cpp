//
// MainCameraPass: G-Buffer / 延迟光照 / 前向透明 subpass 命令录制
//

#include "main_camera_pass.h"

#include <algorithm>
#include <array>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/common/render_common.h"
#include "runtime/function/render/common/render_mesh.h"
#include "runtime/function/render/resource/render_resource.h"
#include "runtime/function/render/rhi/vulkan/vulkan_rhi.h"

namespace Coconut {

    void MainCameraPass::drawMeshGbuffer(uint32_t image_index, uint32_t frame_index) {
        (void)image_index;

        if (!m_global_render_resource) {
            return;
        }

        vk::CommandBuffer command_buffer = m_rhi->getCurrentCommandBuffer();

        auto &mesh_buffer = m_global_render_resource->_meshBuffer;
        auto &materials   = m_global_render_resource->_materials;

        if (!mesh_buffer._vertex_position_buffer._buffer_ || !mesh_buffer._index_buffer._buffer_) {
            return;
        }

        // 1. pipeline
        m_rhi->cmdBindPipeline(command_buffer, vk::PipelineBindPoint::eGraphics,
                               m_render_pipelines[_render_pipeline_type_mesh_gbuffer].pipeline);

        // 2. vertex / index buffers (4 个独立顶点流: position / normal+tangent / uv / skin)
        std::vector<vk::Buffer> vertex_buffers = {
            mesh_buffer._vertex_position_buffer._buffer_,
            mesh_buffer._vertex_normal_tangent_buffer._buffer_,
            mesh_buffer._vertex_uv_buffer._buffer_,
            mesh_buffer._vertex_skin_buffer._buffer_};
        std::vector<vk::DeviceSize> vertex_offsets = {0, 0, 0, 0};

        m_rhi->cmdBindVertexBuffers(command_buffer, 0, vertex_buffers, vertex_offsets);
        m_rhi->cmdBindIndexBuffer(command_buffer, mesh_buffer._index_buffer._buffer_,
                                  vk::IndexType::eUint32);

        // 3. draw calls
        //
        //    遍历由 ECS 收集的 _opaque_draw_calls (见 RenderPipeline::preparePassData)。
        //    storage buffer 的 slot 顺序 = 不透明在前、透明在后,
        //    因此 G-Buffer 的 draw_index 直接从 0 开始即可。
        uint32_t draw_index = 0;

        for (const RenderDrawCall& draw_call : m_global_render_resource->_opaque_draw_calls) {
            if (draw_index >= k_max_draw_calls) {
                LOG_ERROR("draw call exceeds k_max_draw_calls");
                return;
            }
            // slot 索引 = 列表下标 (被实例组吸收的项也占 slot, 才能保证组内实例连续)
            const uint32_t slot_index = draw_index;
            ++draw_index;

            // instance_count == 0: 已被前面的实例组吸收, 不单独提交
            if (draw_call.instance_count == 0) {
                continue;
            }

            const bool has_material =
                draw_call.material_index >= 0 &&
                draw_call.material_index < static_cast<int32_t>(materials.size()) &&
                static_cast<bool>(materials[draw_call.material_index]._descriptor_set);

            if (has_material && draw_call.index_count > 0) {
                // binding 0: 当前帧的 per-frame 数据
                // binding 1: 当前实例组起始 slot (dynamic offset), 组内实例由 gl_InstanceIndex 索引
                const std::vector<uint32_t> dynamic_offsets = {
                    static_cast<uint32_t>(frame_index * k_per_frame_section_size),
                    static_cast<uint32_t>(k_per_draw_offset +
                                          frame_index * k_per_draw_frame_stride +
                                          slot_index * k_per_draw_stride)};

                m_rhi->cmdBindDescriptorSets(
                    command_buffer, vk::PipelineBindPoint::eGraphics,
                    m_render_pipelines[_render_pipeline_type_mesh_gbuffer].layout, 0, 1,
                    m_descriptors[_mesh_global].descriptor_set, dynamic_offsets);

                m_rhi->cmdBindDescriptorSets(
                    command_buffer, vk::PipelineBindPoint::eGraphics,
                    m_render_pipelines[_render_pipeline_type_mesh_gbuffer].layout, 1, 1,
                    materials[draw_call.material_index]._descriptor_set);

                m_rhi->cmdDrewIndexed(command_buffer, draw_call.index_count,
                                      draw_call.instance_count, draw_call.index_start, 0, 0);
            }
        }
    }


    void MainCameraPass::drawForwardTransparent(uint32_t image_index, uint32_t frame_index) {
        (void)image_index;

        if (!m_global_render_resource) {
            return;
        }

        vk::CommandBuffer command_buffer = m_rhi->getCurrentCommandBuffer();

        auto &mesh_buffer = m_global_render_resource->_meshBuffer;
        auto &materials   = m_global_render_resource->_materials;

        if (!mesh_buffer._vertex_position_buffer._buffer_ || !mesh_buffer._index_buffer._buffer_) {
            return;
        }

        // 1. 收集需要前向渲染的透明 draw call
        //
        //    列表已在 RenderPipeline::preparePassData 中由 ECS 收集并按
        //    与相机的距离从远到近排好序, 这里只需接上正确的 storage buffer slot:
        //    不透明占 [0, opaque_count), 透明从 opaque_count 开始。
        struct TransparentDrawCall {
            uint32_t  draw_index;
            uint32_t  index_count;
            uint32_t  index_start;
            int32_t   material_index;
            float     view_depth;
        };

        std::vector<TransparentDrawCall> transparent_draw_calls;
        transparent_draw_calls.reserve(m_global_render_resource->_transparent_draw_calls.size());

        uint32_t draw_index =
            static_cast<uint32_t>(m_global_render_resource->_opaque_draw_calls.size());

        for (const RenderDrawCall& ecs_draw_call :
             m_global_render_resource->_transparent_draw_calls) {
            const bool has_material =
                ecs_draw_call.material_index >= 0 &&
                ecs_draw_call.material_index < static_cast<int32_t>(materials.size()) &&
                static_cast<bool>(materials[ecs_draw_call.material_index]._descriptor_set);

            if (has_material && ecs_draw_call.index_count > 0) {
                TransparentDrawCall draw_call{};
                draw_call.draw_index     = draw_index;
                draw_call.index_count    = ecs_draw_call.index_count;
                draw_call.index_start    = ecs_draw_call.index_start;
                draw_call.material_index = ecs_draw_call.material_index;
                draw_call.view_depth     = ecs_draw_call.view_depth;

                transparent_draw_calls.push_back(draw_call);
            }

            ++draw_index;
        }

        if (transparent_draw_calls.empty()) {
            return;
        }

        std::vector<vk::Buffer> vertex_buffers = {
            mesh_buffer._vertex_position_buffer._buffer_,
            mesh_buffer._vertex_normal_tangent_buffer._buffer_,
            mesh_buffer._vertex_uv_buffer._buffer_,
            mesh_buffer._vertex_skin_buffer._buffer_};
        std::vector<vk::DeviceSize> vertex_offsets = {0, 0, 0, 0};

        // 3. 分两遍绘制双面透明材质 (与 Unreal/Unity 的透明双面处理一致):
        //    第 1 遍: 只画背面, 先铺出透过玻璃看到的内壁
        //    第 2 遍: 只画正面, 再叠加朝向观察者的外层
        //    如果只画一遍且不剔除, 正反两层会同时混合, 玻璃会显得异常透明、
        //    转向时看不到厚度。
        const vk::Pipeline     *forward_pipelines[2] = {
            &m_render_pipelines[_render_pipeline_type_forward_lighting_back].pipeline,
            &m_render_pipelines[_render_pipeline_type_forward_lighting].pipeline};

        const vk::PipelineLayout *forward_layouts[2] = {
            &m_render_pipelines[_render_pipeline_type_forward_lighting_back].layout,
            &m_render_pipelines[_render_pipeline_type_forward_lighting].layout};

        for (int pass = 0; pass < 2; ++pass) {
            if (!*forward_pipelines[pass] || !*forward_layouts[pass]) {
                continue;
            }

            m_rhi->cmdBindPipeline(command_buffer, vk::PipelineBindPoint::eGraphics,
                                   *forward_pipelines[pass]);

            m_rhi->cmdBindVertexBuffers(command_buffer, 0, vertex_buffers, vertex_offsets);
            m_rhi->cmdBindIndexBuffer(command_buffer, mesh_buffer._index_buffer._buffer_,
                                      vk::IndexType::eUint32);

            for (const TransparentDrawCall &draw_call : transparent_draw_calls) {
                const std::vector<uint32_t> dynamic_offsets = {
                    static_cast<uint32_t>(frame_index * k_per_frame_section_size),
                    static_cast<uint32_t>(k_per_draw_offset +
                                          frame_index * k_per_draw_frame_stride +
                                          draw_call.draw_index * k_per_draw_stride)};

                m_rhi->cmdBindDescriptorSets(
                    command_buffer, vk::PipelineBindPoint::eGraphics, *forward_layouts[pass], 0, 1,
                    m_descriptors[_mesh_global].descriptor_set, dynamic_offsets);

                m_rhi->cmdBindDescriptorSets(
                    command_buffer, vk::PipelineBindPoint::eGraphics, *forward_layouts[pass], 1, 1,
                    materials[draw_call.material_index]._descriptor_set);

                m_rhi->cmdDrewIndexed(command_buffer, draw_call.index_count, 1,
                                      draw_call.index_start, 0, 0);
            }
        }
    }


    void MainCameraPass::drawDeferredLighting(uint32_t image_index, uint32_t frame_index) {
        if (image_index >= m_lighting_descriptor_sets.size() ||
            !m_lighting_descriptor_sets[image_index]) {
            LOG_ERROR("invalid deferred lighting descriptor set: {}", image_index);
            return;
        }

        vk::CommandBuffer command_buffer = m_rhi->getCurrentCommandBuffer();

        m_rhi->cmdBindPipeline(command_buffer, vk::PipelineBindPoint::eGraphics,
                               m_render_pipelines[_render_pipeline_type_deferred_lighting].pipeline);

        // binding 4 是 dynamic storage buffer, 偏移到当前帧的 per-frame 数据
        const std::vector<uint32_t> dynamic_offsets = {
            static_cast<uint32_t>(frame_index * k_per_frame_section_size)};

        m_rhi->cmdBindDescriptorSets(
            command_buffer, vk::PipelineBindPoint::eGraphics,
            m_render_pipelines[_render_pipeline_type_deferred_lighting].layout, 0, 1,
            m_lighting_descriptor_sets[image_index], dynamic_offsets);

        // fullscreen triangle
        m_rhi->cmdDraw(command_buffer, 3, 1, 0, 0);
    }

}  // namespace Coconut
