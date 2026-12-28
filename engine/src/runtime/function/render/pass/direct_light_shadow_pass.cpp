#include "direct_light_shadow_pass.h"

#include <algorithm>
#include <array>
#include <limits>

#include "runtime/function/render/common/render_mesh.h"
#include "runtime/core/base/macro.h"
#include "runtime/function/render/rhi/vulkan/vulkan_rhi.h"
#include "runtime/function/render/resource/render_resource.h"

namespace Coconut {

    namespace {
        constexpr vk::Format k_shadow_depth_format = vk::Format::eD32Sfloat;

        // ---- 阴影投射物裁剪 (Cascade Frustum Culling) ----
        //
        // 每级级联只服务相机视锥 [split_{c-1}, split_c] 切片内的接收片元。
        // 一个投射物需要绘制, 当且仅当它的阴影体积 (世界 AABB 沿光线方向扫掠)
        // 与这个切片 (凸六面体) 相交。
        //
        // 光空间 VP 是正交投影, 在 clip/NDC 空间里:
        //   - 光线方向恰好沿 +Z (沿光线走, 深度 z 增大);
        //   - 世界 AABB 变成光空间 AABB (取变换后角点包围盒, 保守),
        //     其阴影体积就是同一 xy 矩形沿 +Z 半无限延伸, 与切片 z 区间求交后
        //     得到一个轴对齐盒子 B。
        // 于是问题化为两个凸多面体 (盒 B 与切片六面体) 的相交测试, 用 SAT 精确判定:
        //   分离轴 ∈ {盒 3 轴, 切片 6 个面法线, 切片 12 条边 × 盒 3 轴}。
        //
        // 比"投射物 AABB vs 级联光空间正交盒"紧得多: 光空间盒只是切片在光空间
        // 投影的 AABB, 远处级联下几乎包住整个场景; 而这里要求阴影真的能落在
        // 切片体积上, 能把挡在切片后面 / 投影只是擦过包围盒的物体全部剔除。

        struct SliceCullVolume {
            struct Axis {
                glm::vec3 normal{0.0f};
                float     slice_min{0.0f};
                float     slice_max{0.0f};
            };
            std::array<Axis, 48> axes{};
            uint32_t             axis_count{0};
            float                slice_zmin{0.0f};
            float                slice_zmax{0.0f};
        };

        void addSliceAxis(SliceCullVolume& volume, const glm::vec3& axis,
                          const std::array<glm::vec3, 8>& corners) {
            const float length = glm::length(axis);
            if (length < 1e-7f || volume.axis_count >= volume.axes.size()) {
                return;
            }
            const glm::vec3 normal = axis / length;
            float min_proj = std::numeric_limits<float>::max();
            float max_proj = std::numeric_limits<float>::lowest();
            for (const glm::vec3& corner : corners) {
                const float proj = glm::dot(corner, normal);
                min_proj = std::min(min_proj, proj);
                max_proj = std::max(max_proj, proj);
            }
            volume.axes[volume.axis_count++] = SliceCullVolume::Axis{normal, min_proj, max_proj};
        }

        SliceCullVolume buildSliceCullVolume(const std::array<glm::vec3, 8>& corners) {
            SliceCullVolume volume{};
            volume.slice_zmin = std::numeric_limits<float>::max();
            volume.slice_zmax = std::numeric_limits<float>::lowest();
            for (const glm::vec3& c : corners) {
                volume.slice_zmin = std::min(volume.slice_zmin, c.z);
                volume.slice_zmax = std::max(volume.slice_zmax, c.z);
            }

            // 角点拓扑: 0..3 近环, 4..7 远环, 环内顺序 (-x,-y)->(+x,-y)->(+x,+y)->(-x,+y)
            static constexpr int k_faces[6][4] = {
                {0, 1, 2, 3}, {4, 5, 6, 7},
                {0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7},
            };
            for (const auto& face : k_faces) {
                const glm::vec3 c0 = corners[face[0]];
                const glm::vec3 c1 = corners[face[1]];
                const glm::vec3 c2 = corners[face[2]];
                const glm::vec3 c3 = corners[face[3]];
                addSliceAxis(volume, glm::cross(c2 - c0, c3 - c1), corners);
            }

            addSliceAxis(volume, glm::vec3(1.0f, 0.0f, 0.0f), corners);
            addSliceAxis(volume, glm::vec3(0.0f, 1.0f, 0.0f), corners);
            addSliceAxis(volume, glm::vec3(0.0f, 0.0f, 1.0f), corners);

            static constexpr int k_edges[12][2] = {
                {0, 1}, {1, 2}, {2, 3}, {3, 0},
                {4, 5}, {5, 6}, {6, 7}, {7, 4},
                {0, 4}, {1, 5}, {2, 6}, {3, 7},
            };
            const glm::vec3 box_axes[3] = {{1.0f, 0.0f, 0.0f},
                                           {0.0f, 1.0f, 0.0f},
                                           {0.0f, 0.0f, 1.0f}};
            for (const auto& edge : k_edges) {
                const glm::vec3 dir = corners[edge[1]] - corners[edge[0]];
                for (const glm::vec3& box_axis : box_axes) {
                    addSliceAxis(volume, glm::cross(dir, box_axis), corners);
                }
            }
            return volume;
        }

        // 投射物世界 AABB 沿光线扫掠后, 是否与当前级联的接收切片相交。
        bool boundsCastIntoSlice(const RenderBounds& bounds,
                                 const glm::mat4& light_space_matrix,
                                 const SliceCullVolume& slice) {
            if (!bounds.valid) {
                return true;  // 无包围盒信息: 保守不裁剪
            }

            // 世界 AABB -> 光空间 clip (正交投影 w=1): 取 8 角点包围盒
            glm::vec3 mn(std::numeric_limits<float>::max());
            glm::vec3 mx(std::numeric_limits<float>::lowest());
            for (int corner = 0; corner < 8; ++corner) {
                const glm::vec3 p((corner & 1) ? bounds.max.x : bounds.min.x,
                                  (corner & 2) ? bounds.max.y : bounds.min.y,
                                  (corner & 4) ? bounds.max.z : bounds.min.z);
                const glm::vec4 clip = light_space_matrix * glm::vec4(p, 1.0f);
                mn = glm::min(mn, glm::vec3(clip));
                mx = glm::max(mx, glm::vec3(clip));
            }

            // 阴影体积 = 盒沿 +Z 延伸到无穷; 与切片 z 区间求交
            if (mn.z > slice.slice_zmax) {
                return false;
            }
            const float z_lo = std::max(mn.z, slice.slice_zmin);
            const float z_hi = slice.slice_zmax;
            const glm::vec3 center((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f,
                                   (z_lo + z_hi) * 0.5f);
            const glm::vec3 half((mx.x - mn.x) * 0.5f, (mx.y - mn.y) * 0.5f,
                                 (z_hi - z_lo) * 0.5f);

            const float eps = 1e-4f;
            for (uint32_t i = 0; i < slice.axis_count; ++i) {
                const SliceCullVolume::Axis& axis = slice.axes[i];
                const float c = glm::dot(center, axis.normal);
                const float r = std::abs(axis.normal.x) * half.x +
                                std::abs(axis.normal.y) * half.y +
                                std::abs(axis.normal.z) * half.z;
                if (c + r < axis.slice_min - eps || c - r > axis.slice_max + eps) {
                    return false;  // 找到分离轴
                }
            }
            return true;
        }
    }

    void DirectLightShadowPass::init(const RenderPassInitInfo* info) {
        LOG_INFO("DirectLightShadowPass::init start");
        RenderPass::init(info);

        if (!m_rhi) {
            LOG_ERROR("DirectLightShadowPass: rhi is null");
            return;
        }

        if (info) {
            const auto* shadow_info = static_cast<const DirectLightShadowPassInitInfo*>(info);
            m_shadow_map_width  = shadow_info->shadow_map_width;
            m_shadow_map_height = shadow_info->shadow_map_height;
        }

        m_global_render_resource =
            &static_cast<RenderResource*>(m_render_resource.get())->m_global_render_resource;

        setupShadowMap();
        setupRenderPass();
        setupDescriptorSetLayout();
        setupPipeline();
        setupDescriptorSet();
        setupFramebuffer();

        m_ready = true;
        LOG_INFO("DirectLightShadowPass::init end ({}x{} atlas, {} cascades)",
                 m_shadow_map_width, m_shadow_map_height, k_shadow_cascade_count);
    }

    void DirectLightShadowPass::setupShadowMap() {
        vk::ImageCreateInfo image_info{};
        image_info.imageType     = vk::ImageType::e2D;
        image_info.extent.width  = m_shadow_map_width;
        image_info.extent.height = m_shadow_map_height;
        image_info.extent.depth  = 1;
        image_info.mipLevels     = 1;
        image_info.arrayLayers   = 1;
        image_info.format        = k_shadow_depth_format;
        image_info.tiling        = vk::ImageTiling::eOptimal;
        image_info.initialLayout = vk::ImageLayout::eUndefined;
        image_info.usage         = vk::ImageUsageFlagBits::eDepthStencilAttachment |
                                   vk::ImageUsageFlagBits::eSampled;
        image_info.samples     = vk::SampleCountFlagBits::e1;
        image_info.sharingMode = vk::SharingMode::eExclusive;

        if (!m_rhi->createImageVMA(image_info, VMA_MEMORY_USAGE_GPU_ONLY,
                                   m_shadow_attachment.image, m_shadow_attachment.allocation)) {
            LOG_ERROR("DirectLightShadowPass: failed to create shadow map image");
            return;
        }
        m_shadow_attachment.format = k_shadow_depth_format;

        vk::ImageViewCreateInfo view_info{};
        view_info.image                           = m_shadow_attachment.image;
        view_info.viewType                        = vk::ImageViewType::e2D;
        view_info.format                          = k_shadow_depth_format;
        view_info.subresourceRange.aspectMask     = vk::ImageAspectFlagBits::eDepth;
        view_info.subresourceRange.baseMipLevel   = 0;
        view_info.subresourceRange.levelCount     = 1;
        view_info.subresourceRange.baseArrayLayer = 0;
        view_info.subresourceRange.layerCount     = 1;
        m_shadow_attachment.view = m_rhi->createImageView(view_info);

        // 深度比较采样器 (compareEnable = true, LessOrEqual): 供 lighting pass 的
        // sampler2DShadow 硬件 2x2 PCF 使用。与 RHI 默认采样器共享静态缓存。
        m_shadow_sampler = m_rhi->getOrCreateDefaultSampler(Default_Sampler_Shadow);
    }

    void DirectLightShadowPass::setupRenderPass() {
        vk::AttachmentDescription depth_attachment{};
        depth_attachment.format         = k_shadow_depth_format;
        depth_attachment.samples        = vk::SampleCountFlagBits::e1;
        depth_attachment.loadOp         = vk::AttachmentLoadOp::eClear;
        depth_attachment.storeOp        = vk::AttachmentStoreOp::eStore;
        depth_attachment.stencilLoadOp  = vk::AttachmentLoadOp::eDontCare;
        depth_attachment.stencilStoreOp = vk::AttachmentStoreOp::eDontCare;
        depth_attachment.initialLayout  = vk::ImageLayout::eUndefined;
        depth_attachment.finalLayout    = vk::ImageLayout::eShaderReadOnlyOptimal;

        vk::AttachmentReference depth_ref{};
        depth_ref.attachment = 0;
        depth_ref.layout     = vk::ImageLayout::eDepthStencilAttachmentOptimal;

        vk::SubpassDescription subpass{};
        subpass.pipelineBindPoint       = vk::PipelineBindPoint::eGraphics;
        subpass.colorAttachmentCount    = 0;
        subpass.pDepthStencilAttachment = &depth_ref;

        std::array<vk::SubpassDependency, 2> dependencies{};

        dependencies[0].srcSubpass      = VK_SUBPASS_EXTERNAL;
        dependencies[0].dstSubpass      = 0;
        dependencies[0].srcStageMask    = vk::PipelineStageFlagBits::eFragmentShader;
        dependencies[0].dstStageMask    = vk::PipelineStageFlagBits::eEarlyFragmentTests;
        dependencies[0].srcAccessMask   = vk::AccessFlagBits::eShaderRead;
        dependencies[0].dstAccessMask   = vk::AccessFlagBits::eDepthStencilAttachmentWrite;
        dependencies[0].dependencyFlags = vk::DependencyFlagBits::eByRegion;

        dependencies[1].srcSubpass      = 0;
        dependencies[1].dstSubpass      = VK_SUBPASS_EXTERNAL;
        dependencies[1].srcStageMask    = vk::PipelineStageFlagBits::eLateFragmentTests;
        dependencies[1].dstStageMask    = vk::PipelineStageFlagBits::eFragmentShader;
        dependencies[1].srcAccessMask   = vk::AccessFlagBits::eDepthStencilAttachmentWrite;
        dependencies[1].dstAccessMask   = vk::AccessFlagBits::eShaderRead;
        dependencies[1].dependencyFlags = vk::DependencyFlagBits::eByRegion;

        vk::RenderPassCreateInfo render_pass_info{};
        render_pass_info.attachmentCount = 1;
        render_pass_info.pAttachments    = &depth_attachment;
        render_pass_info.subpassCount    = 1;
        render_pass_info.pSubpasses      = &subpass;
        render_pass_info.dependencyCount = static_cast<uint32_t>(dependencies.size());
        render_pass_info.pDependencies   = dependencies.data();

        if (!m_rhi->createRenderPass(render_pass_info, m_render_pass)) {
            LOG_ERROR("DirectLightShadowPass: failed to create render pass");
        }
    }

    void DirectLightShadowPass::setupDescriptorSetLayout() {
        // set 0: binding 1 = per-draw storage buffer (dynamic), 与主通道一致
        vk::DescriptorSetLayoutBinding binding{};
        binding.binding         = 1;
        binding.descriptorType  = vk::DescriptorType::eStorageBufferDynamic;
        binding.descriptorCount = 1;
        binding.stageFlags      = vk::ShaderStageFlagBits::eVertex;

        vk::DescriptorSetLayoutCreateInfo info{};
        info.bindingCount = 1;
        info.pBindings    = &binding;
        m_rhi->createDescriptorSetLayout(info, m_set_layout);
    }

    void DirectLightShadowPass::setupPipeline() {
        vk::PushConstantRange push_constant{};
        push_constant.stageFlags = vk::ShaderStageFlagBits::eVertex;
        push_constant.offset     = 0;
        push_constant.size       = sizeof(glm::mat4); // light_space_matrix

        vk::PipelineLayoutCreateInfo layout_info{};
        layout_info.setLayoutCount         = 1;
        layout_info.pSetLayouts            = &m_set_layout;
        layout_info.pushConstantRangeCount = 1;
        layout_info.pPushConstantRanges    = &push_constant;

        m_rhi->createPipelineLayout(layout_info, m_pipeline_layout);

        auto vertex_code   = VulkanUtil::readSPVFile("shaders/direct_light_shadow_vert.spv");
        auto fragment_code = VulkanUtil::readSPVFile("shaders/direct_light_shadow_frag.spv");

        vk::ShaderModule vert_module = m_rhi->createShaderModule(vertex_code);
        vk::ShaderModule frag_module = m_rhi->createShaderModule(fragment_code);

        vk::PipelineShaderStageCreateInfo stages[2]{};
        stages[0].stage  = vk::ShaderStageFlagBits::eVertex;
        stages[0].module = vert_module;
        stages[0].pName  = "main";
        stages[1].stage  = vk::ShaderStageFlagBits::eFragment;
        stages[1].module = frag_module;
        stages[1].pName  = "main";

        // Shadow pass: position (location 0, binding 0) + skin stream
        // (location 4/5, binding 1) 以便蒙皮物体投影与主通道一致。
        vk::VertexInputBindingDescription binding_descs[2]{};
        binding_descs[0].binding   = 0;
        binding_descs[0].stride    = sizeof(MeshVertexPosition);
        binding_descs[0].inputRate = vk::VertexInputRate::eVertex;
        binding_descs[1].binding   = 1;
        binding_descs[1].stride    = sizeof(MeshVertexSkin);
        binding_descs[1].inputRate = vk::VertexInputRate::eVertex;

        vk::VertexInputAttributeDescription attr_descs[3]{};
        attr_descs[0].location = 0;
        attr_descs[0].binding  = 0;
        attr_descs[0].format   = vk::Format::eR32G32B32Sfloat;
        attr_descs[0].offset   = 0;

        attr_descs[1].location = 4;
        attr_descs[1].binding  = 1;
        attr_descs[1].format   = vk::Format::eR32G32B32A32Sfloat;
        attr_descs[1].offset   = offsetof(MeshVertexSkin, joints);

        attr_descs[2].location = 5;
        attr_descs[2].binding  = 1;
        attr_descs[2].format   = vk::Format::eR32G32B32A32Sfloat;
        attr_descs[2].offset   = offsetof(MeshVertexSkin, weights);

        vk::PipelineVertexInputStateCreateInfo vertex_input{};
        vertex_input.vertexBindingDescriptionCount   = 2;
        vertex_input.pVertexBindingDescriptions      = binding_descs;
        vertex_input.vertexAttributeDescriptionCount = 3;
        vertex_input.pVertexAttributeDescriptions    = attr_descs;

        vk::PipelineInputAssemblyStateCreateInfo input_assembly{};
        input_assembly.topology = vk::PrimitiveTopology::eTriangleList;

        vk::Viewport viewport{};
        viewport.x        = 0.0f;
        viewport.y        = 0.0f;
        viewport.width    = static_cast<float>(m_shadow_map_width);
        viewport.height   = static_cast<float>(m_shadow_map_height);
        viewport.minDepth = 0.0f;
        viewport.maxDepth = 1.0f;

        vk::Rect2D scissor{};
        scissor.offset = vk::Offset2D{0, 0};
        scissor.extent = vk::Extent2D{m_shadow_map_width, m_shadow_map_height};

        vk::PipelineViewportStateCreateInfo viewport_state{};
        viewport_state.viewportCount = 1;
        viewport_state.pViewports    = &viewport;
        viewport_state.scissorCount  = 1;
        viewport_state.pScissors     = &scissor;

        vk::PipelineRasterizationStateCreateInfo rasterizer{};
        rasterizer.polygonMode     = vk::PolygonMode::eFill;
        rasterizer.lineWidth       = 1.0f;
        // 剔除背面 (只写朝向光源的正面): 若剔除正面, 落地物体会只把离地最近的
        // 背面写进阴影图, 接触处深度差最小, 容易被 bias 判成受光 -> 接触阴影漏光/悬浮。
        rasterizer.cullMode        = vk::CullModeFlagBits::eBack;
        rasterizer.frontFace       = vk::FrontFace::eCounterClockwise;
        rasterizer.depthBiasEnable = vk::True;

        vk::PipelineMultisampleStateCreateInfo multisampling{};
        multisampling.rasterizationSamples = vk::SampleCountFlagBits::e1;

        vk::PipelineDepthStencilStateCreateInfo depth_stencil{};
        depth_stencil.depthTestEnable  = vk::True;
        depth_stencil.depthWriteEnable = vk::True;
        depth_stencil.depthCompareOp   = vk::CompareOp::eLess;

        vk::PipelineColorBlendStateCreateInfo color_blend{};
        color_blend.attachmentCount = 0;

        std::array<vk::DynamicState, 3> dynamic_states = {
            vk::DynamicState::eViewport, vk::DynamicState::eScissor, vk::DynamicState::eDepthBias};
        vk::PipelineDynamicStateCreateInfo dynamic_state{};
        dynamic_state.dynamicStateCount = static_cast<uint32_t>(dynamic_states.size());
        dynamic_state.pDynamicStates    = dynamic_states.data();

        vk::GraphicsPipelineCreateInfo pipeline_info{};
        pipeline_info.stageCount          = 2;
        pipeline_info.pStages             = stages;
        pipeline_info.pVertexInputState   = &vertex_input;
        pipeline_info.pInputAssemblyState = &input_assembly;
        pipeline_info.pViewportState      = &viewport_state;
        pipeline_info.pRasterizationState = &rasterizer;
        pipeline_info.pMultisampleState   = &multisampling;
        pipeline_info.pDepthStencilState  = &depth_stencil;
        pipeline_info.pColorBlendState    = &color_blend;
        pipeline_info.pDynamicState       = &dynamic_state;
        pipeline_info.layout              = m_pipeline_layout;
        pipeline_info.renderPass          = m_render_pass;
        pipeline_info.subpass             = 0;

        if (!m_rhi->createGraphicsPipeline(pipeline_info, m_pipeline)) {
            LOG_ERROR("DirectLightShadowPass: failed to create pipeline");
        }

        m_rhi->destroyShaderModule(vert_module);
        m_rhi->destroyShaderModule(frag_module);
    }

    void DirectLightShadowPass::setupDescriptorSet() {
        vk::DescriptorSetAllocateInfo alloc_info{};
        alloc_info.descriptorPool     = m_rhi->getDescriptorPool();
        alloc_info.descriptorSetCount = 1;
        alloc_info.pSetLayouts        = &m_set_layout;

        if (!m_rhi->allocateDescriptorSets(alloc_info, m_descriptor_set)) {
            LOG_ERROR("DirectLightShadowPass: failed to allocate descriptor set");
            return;
        }

        auto& storage_buffer = m_global_render_resource->_storageBuffer;

        vk::DescriptorBufferInfo per_draw_info{};
        per_draw_info.buffer = storage_buffer._buffer;
        per_draw_info.offset = 0;
        per_draw_info.range  = k_per_draw_group_range;

        vk::WriteDescriptorSet write{};
        write.dstSet          = m_descriptor_set;
        write.dstBinding      = 1;
        write.descriptorType  = vk::DescriptorType::eStorageBufferDynamic;
        write.descriptorCount = 1;
        write.pBufferInfo     = &per_draw_info;

        m_rhi->updateDescriptorSets({write});
    }

    void DirectLightShadowPass::setupFramebuffer() {
        vk::ImageView attachments[] = {m_shadow_attachment.view};

        vk::FramebufferCreateInfo info{};
        info.renderPass      = m_render_pass;
        info.attachmentCount = 1;
        info.pAttachments    = attachments;
        info.width           = m_shadow_map_width;
        info.height          = m_shadow_map_height;
        info.layers          = 1;

        m_rhi->createFramebuffer(info, m_shadow_framebuffer);
    }

    void DirectLightShadowPass::draw(uint32_t frame_index) {
        if (!m_ready || !m_rhi || !m_global_render_resource) {
            return;
        }

        vk::CommandBuffer cmd = m_rhi->getCurrentCommandBuffer();

        vk::ClearValue clear_value{};
        clear_value.depthStencil = vk::ClearDepthStencilValue{1.0f, 0};

        vk::RenderPassBeginInfo rp_info{};
        rp_info.renderPass        = m_render_pass;
        rp_info.framebuffer       = m_shadow_framebuffer;
        rp_info.renderArea.offset = vk::Offset2D{0, 0};
        rp_info.renderArea.extent = vk::Extent2D{m_shadow_map_width, m_shadow_map_height};
        rp_info.clearValueCount   = 1;
        rp_info.pClearValues      = &clear_value;

        m_rhi->cmdBeginRenderPass(cmd, rp_info);

        m_rhi->cmdBindPipeline(cmd, vk::PipelineBindPoint::eGraphics, m_pipeline);

        auto& mesh_buffer = m_global_render_resource->_meshBuffer;
        std::vector<vk::Buffer> vertex_buffers = {mesh_buffer._vertex_position_buffer._buffer_,
                                                  mesh_buffer._vertex_skin_buffer._buffer_};
        std::vector<vk::DeviceSize> offsets = {0, 0};
        m_rhi->cmdBindVertexBuffers(cmd, 0, vertex_buffers, offsets);
        m_rhi->cmdBindIndexBuffer(cmd, mesh_buffer._index_buffer._buffer_, vk::IndexType::eUint32);

        const uint32_t tile_w = m_shadow_map_width / k_shadow_atlas_tiles;
        const uint32_t tile_h = m_shadow_map_height / k_shadow_atlas_tiles;

        // 不透明物体投射阴影 (透明物体先不参与, 避免玻璃遮挡阴影)
        const auto& draws = m_global_render_resource->_opaque_draw_calls;

        // 4 级级联共用一次 render pass: 清屏一次, 每级用 viewport/scissor 写自己的 tile
        for (uint32_t cascade = 0; cascade < k_shadow_cascade_count; ++cascade) {
            const uint32_t tile_x = (cascade % k_shadow_atlas_tiles) * tile_w;
            const uint32_t tile_y = (cascade / k_shadow_atlas_tiles) * tile_h;

            vk::Viewport viewport{};
            viewport.x        = static_cast<float>(tile_x);
            viewport.y        = static_cast<float>(tile_y);
            viewport.width    = static_cast<float>(tile_w);
            viewport.height   = static_cast<float>(tile_h);
            viewport.minDepth = 0.0f;
            viewport.maxDepth = 1.0f;
            m_rhi->cmdSetViewport(cmd, viewport);

            vk::Rect2D scissor{};
            scissor.offset = vk::Offset2D{static_cast<int32_t>(tile_x), static_cast<int32_t>(tile_y)};
            scissor.extent = vk::Extent2D{tile_w, tile_h};
            m_rhi->cmdSetScissor(cmd, scissor);

            // 背面剔除后不再需要那么大的深度偏移; 过大的偏移会把阴影从接触面推开
            cmd.setDepthBias(1.0f, 0.0f, 1.5f);

            const glm::mat4& light_space_matrix = m_light_space_matrices[cascade];
            const SliceCullVolume slice_volume =
                m_has_slice_corners ? buildSliceCullVolume(m_slice_corners[cascade])
                                    : SliceCullVolume{};
            cmd.pushConstants(m_pipeline_layout, vk::ShaderStageFlagBits::eVertex, 0,
                              sizeof(glm::mat4), &light_space_matrix);

            for (uint32_t i = 0; i < draws.size(); ++i) {
                const auto& dc = draws[i];
                if (dc.index_count == 0 || dc.instance_count == 0) continue;
                if (i >= k_max_draw_calls) break;

                // 剔除阴影体积与当前级联接收切片不相交的投射物 (按实例组包围盒整体判断)
                if (m_has_slice_corners &&
                    !boundsCastIntoSlice(dc.world_bounds, light_space_matrix, slice_volume)) {
                    continue;
                }

                const std::vector<uint32_t> dynamic_offsets = {
                    static_cast<uint32_t>(k_per_draw_offset + frame_index * k_per_draw_frame_stride + i * k_per_draw_stride)};

                m_rhi->cmdBindDescriptorSets(cmd, vk::PipelineBindPoint::eGraphics, m_pipeline_layout,
                                             0, 1, m_descriptor_set, dynamic_offsets);
                m_rhi->cmdDrewIndexed(cmd, dc.index_count, dc.instance_count, dc.index_start, 0, 0);
            }
        }

        m_rhi->cmdEndRenderPass(cmd);
    }

    void DirectLightShadowPass::destroy() {
        if (!m_rhi) return;
        LOG_INFO("DirectLightShadowPass::destroy start");
        m_rhi->waitIdle();

        if (m_shadow_framebuffer) {
            m_rhi->destroyFramebuffer(m_shadow_framebuffer);
            m_shadow_framebuffer = nullptr;
        }
        if (m_pipeline) {
            m_rhi->destroyPipeline(m_pipeline);
            m_pipeline = nullptr;
        }
        if (m_pipeline_layout) {
            m_rhi->destroyPipelineLayout(m_pipeline_layout);
            m_pipeline_layout = nullptr;
        }
        if (m_descriptor_set) {
            std::vector<vk::DescriptorSet> sets{m_descriptor_set};
            m_rhi->freeDescriptorSets(sets);
            m_descriptor_set = nullptr;
        }
        if (m_set_layout) {
            m_rhi->destroyDescriptorSetLayout(m_set_layout);
            m_set_layout = nullptr;
        }
        if (m_render_pass) {
            m_rhi->destroyRenderPass(m_render_pass);
            m_render_pass = nullptr;
        }
        if (m_shadow_attachment.view) {
            m_rhi->destroyImageView(m_shadow_attachment.view);
            m_shadow_attachment.view = nullptr;
        }
        if (m_shadow_attachment.image) {
            m_rhi->destroyImage(m_shadow_attachment.image, m_shadow_attachment.allocation);
            m_shadow_attachment.image = nullptr;
            m_shadow_attachment.allocation = nullptr;
        }
        m_shadow_sampler = nullptr;
        m_ready = false;
        LOG_INFO("DirectLightShadowPass::destroy end");
    }

} // namespace Coconut
