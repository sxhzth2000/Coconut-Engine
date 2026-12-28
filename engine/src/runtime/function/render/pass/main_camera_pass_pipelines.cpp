//
// MainCameraPass: 四条图形管线的创建 (G-Buffer / 延迟光照 / 前向透明正面/背面)
//

#include "runtime/function/render/pass/main_camera_pass.h"

#include <algorithm>
#include <array>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/common/render_common.h"
#include "runtime/function/render/common/render_mesh.h"
#include "runtime/function/render/resource/render_resource.h"
#include "runtime/function/render/rhi/vulkan/vulkan_rhi.h"

namespace Coconut {

    // -------------------------------------------------------------------------
    // g-buffer pipeline
    // -------------------------------------------------------------------------
    void MainCameraPass::createMeshGbufferPipeline() {
        const vk::Viewport viewport = m_rhi->getSwapchainInfo().viewport;
        const vk::Rect2D   scissor  = m_rhi->getSwapchainInfo().scissor;

        vk::DescriptorSetLayout descriptor_set_layouts[2] = {
            m_descriptors[_mesh_global].layout,
            m_descriptors[_mesh_per_material].layout};

        vk::PipelineLayoutCreateInfo pipeline_layout_create_info{};
        pipeline_layout_create_info.setLayoutCount = 2;
        pipeline_layout_create_info.pSetLayouts    = descriptor_set_layouts;

        m_rhi->createPipelineLayout(pipeline_layout_create_info,
                                    m_render_pipelines[_render_pipeline_type_mesh_gbuffer].layout);

        auto vertex_code   = VulkanUtil::readSPVFile("shaders/mesh_vert.spv");
        auto fragment_code = VulkanUtil::readSPVFile("shaders/mesh_gbuffer_frag.spv");

        vk::ShaderModule shader_module_vertex   = m_rhi->createShaderModule(vertex_code);
        vk::ShaderModule shader_module_fragment = m_rhi->createShaderModule(fragment_code);

        vk::PipelineShaderStageCreateInfo shader_stages[2] = {};
        shader_stages[0].stage  = vk::ShaderStageFlagBits::eVertex;
        shader_stages[0].pName  = "main";
        shader_stages[0].module = shader_module_vertex;
        shader_stages[1].stage  = vk::ShaderStageFlagBits::eFragment;
        shader_stages[1].pName  = "main";
        shader_stages[1].module = shader_module_fragment;

        auto vertex_binding_descriptions    = MeshVertex::getBindingDescriptions();
        auto vertex_attribute_descriptions  = MeshVertex::getAttributeDescriptions();

        vk::PipelineVertexInputStateCreateInfo vertex_input_create_info{};
        vertex_input_create_info.vertexBindingDescriptionCount =
            static_cast<uint32_t>(vertex_binding_descriptions.size());
        vertex_input_create_info.pVertexBindingDescriptions = vertex_binding_descriptions.data();
        vertex_input_create_info.vertexAttributeDescriptionCount =
            static_cast<uint32_t>(vertex_attribute_descriptions.size());
        vertex_input_create_info.pVertexAttributeDescriptions = vertex_attribute_descriptions.data();

        vk::PipelineInputAssemblyStateCreateInfo input_assembly_create_info{};
        input_assembly_create_info.topology               = vk::PrimitiveTopology::eTriangleList;
        input_assembly_create_info.primitiveRestartEnable = vk::False;

        vk::PipelineViewportStateCreateInfo viewport_state_create_info{};
        viewport_state_create_info.viewportCount = 1;
        viewport_state_create_info.pViewports    = &viewport;
        viewport_state_create_info.scissorCount  = 1;
        viewport_state_create_info.pScissors     = &scissor;

        vk::PipelineRasterizationStateCreateInfo rasterization_state_create_info{};
        rasterization_state_create_info.depthClampEnable        = vk::False;
        rasterization_state_create_info.rasterizerDiscardEnable = vk::False;
        rasterization_state_create_info.polygonMode             = vk::PolygonMode::eFill;
        rasterization_state_create_info.lineWidth               = 1.0f;
        rasterization_state_create_info.cullMode                = vk::CullModeFlagBits::eNone;
        rasterization_state_create_info.frontFace               = vk::FrontFace::eCounterClockwise;
        rasterization_state_create_info.depthBiasEnable         = vk::False;

        vk::PipelineMultisampleStateCreateInfo multisample_state_create_info{};
        multisample_state_create_info.sampleShadingEnable  = vk::False;
        multisample_state_create_info.rasterizationSamples = vk::SampleCountFlagBits::e1;

        vk::PipelineColorBlendAttachmentState color_blend_attachments[3] = {};
        for (int i = 0; i < 3; ++i) {
            color_blend_attachments[i].colorWriteMask =
                vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
                vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA;
            color_blend_attachments[i].blendEnable = vk::False;
        }

        vk::PipelineColorBlendStateCreateInfo color_blend_state_create_info{};
        color_blend_state_create_info.logicOpEnable = vk::False;
        color_blend_state_create_info.logicOp       = vk::LogicOp::eCopy;
        color_blend_state_create_info.attachmentCount = 3;
        color_blend_state_create_info.pAttachments    = color_blend_attachments;

        vk::PipelineDepthStencilStateCreateInfo depth_stencil_create_info{};
        depth_stencil_create_info.depthTestEnable  = vk::True;
        depth_stencil_create_info.depthWriteEnable = vk::True;
        depth_stencil_create_info.depthCompareOp   = vk::CompareOp::eLess;
        depth_stencil_create_info.depthBoundsTestEnable = vk::False;
        depth_stencil_create_info.stencilTestEnable     = vk::False;

        std::array<vk::DynamicState, 2> dynamic_states{vk::DynamicState::eViewport,
                                                       vk::DynamicState::eScissor};
        vk::PipelineDynamicStateCreateInfo dynamic_state_create_info{};
        dynamic_state_create_info.dynamicStateCount = static_cast<uint32_t>(dynamic_states.size());
        dynamic_state_create_info.pDynamicStates    = dynamic_states.data();

        vk::GraphicsPipelineCreateInfo graphics_pipeline_create_info{};
        graphics_pipeline_create_info.stageCount          = 2;
        graphics_pipeline_create_info.pStages             = shader_stages;
        graphics_pipeline_create_info.pVertexInputState   = &vertex_input_create_info;
        graphics_pipeline_create_info.pInputAssemblyState = &input_assembly_create_info;
        graphics_pipeline_create_info.pViewportState      = &viewport_state_create_info;
        graphics_pipeline_create_info.pRasterizationState = &rasterization_state_create_info;
        graphics_pipeline_create_info.pMultisampleState   = &multisample_state_create_info;
        graphics_pipeline_create_info.pColorBlendState    = &color_blend_state_create_info;
        graphics_pipeline_create_info.pDepthStencilState  = &depth_stencil_create_info;
        graphics_pipeline_create_info.pDynamicState       = &dynamic_state_create_info;
        graphics_pipeline_create_info.layout              = m_render_pipelines[_render_pipeline_type_mesh_gbuffer].layout;
        graphics_pipeline_create_info.renderPass          = m_framebuffer.render_pass;
        graphics_pipeline_create_info.subpass             = _main_camera_subpass_gbuffer;

        if (!m_rhi->createGraphicsPipeline(
                graphics_pipeline_create_info,
                m_render_pipelines[_render_pipeline_type_mesh_gbuffer].pipeline)) {
            LOG_ERROR("failed to create g-buffer pipeline");
        }

        // shader module 仅在创建 pipeline 时使用, 建完即可销毁
        m_rhi->destroyShaderModule(shader_module_vertex);
        m_rhi->destroyShaderModule(shader_module_fragment);

        LOG_INFO("create gbuffer pipeline end");
        LOG_INFO("createMeshGbufferPipeline end");
    }

    // -------------------------------------------------------------------------
    // deferred lighting pipeline (fullscreen triangle)
    // -------------------------------------------------------------------------
    void MainCameraPass::createDeferredLightingPipeline() {
        const vk::Viewport viewport = m_rhi->getSwapchainInfo().viewport;
        const vk::Rect2D   scissor  = m_rhi->getSwapchainInfo().scissor;

        vk::DescriptorSetLayout descriptor_set_layouts[1] = {
            m_descriptors[_deferred_lighting].layout};

        vk::PipelineLayoutCreateInfo pipeline_layout_create_info{};
        pipeline_layout_create_info.setLayoutCount = 1;
        pipeline_layout_create_info.pSetLayouts    = descriptor_set_layouts;

        m_rhi->createPipelineLayout(pipeline_layout_create_info,
                                    m_render_pipelines[_render_pipeline_type_deferred_lighting].layout);

        auto vertex_code   = VulkanUtil::readSPVFile("shaders/deferred_lighting_vert.spv");
        auto fragment_code = VulkanUtil::readSPVFile("shaders/deferred_lighting_frag.spv");

        vk::ShaderModule shader_module_vertex   = m_rhi->createShaderModule(vertex_code);
        vk::ShaderModule shader_module_fragment = m_rhi->createShaderModule(fragment_code);

        vk::PipelineShaderStageCreateInfo shader_stages[2] = {};
        shader_stages[0].stage  = vk::ShaderStageFlagBits::eVertex;
        shader_stages[0].pName  = "main";
        shader_stages[0].module = shader_module_vertex;
        shader_stages[1].stage  = vk::ShaderStageFlagBits::eFragment;
        shader_stages[1].pName  = "main";
        shader_stages[1].module = shader_module_fragment;

        vk::PipelineVertexInputStateCreateInfo vertex_input_create_info{};

        vk::PipelineInputAssemblyStateCreateInfo input_assembly_create_info{};
        input_assembly_create_info.topology               = vk::PrimitiveTopology::eTriangleList;
        input_assembly_create_info.primitiveRestartEnable = vk::False;

        vk::PipelineViewportStateCreateInfo viewport_state_create_info{};
        viewport_state_create_info.viewportCount = 1;
        viewport_state_create_info.pViewports    = &viewport;
        viewport_state_create_info.scissorCount  = 1;
        viewport_state_create_info.pScissors     = &scissor;

        vk::PipelineRasterizationStateCreateInfo rasterization_state_create_info{};
        rasterization_state_create_info.depthClampEnable        = vk::False;
        rasterization_state_create_info.rasterizerDiscardEnable = vk::False;
        rasterization_state_create_info.polygonMode             = vk::PolygonMode::eFill;
        rasterization_state_create_info.lineWidth               = 1.0f;
        rasterization_state_create_info.cullMode                = vk::CullModeFlagBits::eNone;
        rasterization_state_create_info.frontFace               = vk::FrontFace::eCounterClockwise;
        rasterization_state_create_info.depthBiasEnable         = vk::False;

        vk::PipelineMultisampleStateCreateInfo multisample_state_create_info{};
        multisample_state_create_info.sampleShadingEnable  = vk::False;
        multisample_state_create_info.rasterizationSamples = vk::SampleCountFlagBits::e1;

        vk::PipelineColorBlendAttachmentState color_blend_attachment{};
        color_blend_attachment.colorWriteMask =
            vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
            vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA;
        color_blend_attachment.blendEnable = vk::False;

        vk::PipelineColorBlendStateCreateInfo color_blend_state_create_info{};
        color_blend_state_create_info.logicOpEnable   = vk::False;
        color_blend_state_create_info.logicOp         = vk::LogicOp::eCopy;
        color_blend_state_create_info.attachmentCount = 1;
        color_blend_state_create_info.pAttachments    = &color_blend_attachment;

        // 这个子通道没有深度附件, 必须关闭深度测试
        vk::PipelineDepthStencilStateCreateInfo depth_stencil_create_info{};
        depth_stencil_create_info.depthTestEnable       = vk::False;
        depth_stencil_create_info.depthWriteEnable      = vk::False;
        depth_stencil_create_info.depthCompareOp        = vk::CompareOp::eAlways;
        depth_stencil_create_info.depthBoundsTestEnable = vk::False;
        depth_stencil_create_info.stencilTestEnable     = vk::False;

        std::array<vk::DynamicState, 2> dynamic_states{vk::DynamicState::eViewport,
                                                       vk::DynamicState::eScissor};
        vk::PipelineDynamicStateCreateInfo dynamic_state_create_info{};
        dynamic_state_create_info.dynamicStateCount = static_cast<uint32_t>(dynamic_states.size());
        dynamic_state_create_info.pDynamicStates    = dynamic_states.data();

        vk::GraphicsPipelineCreateInfo graphics_pipeline_create_info{};
        graphics_pipeline_create_info.stageCount          = 2;
        graphics_pipeline_create_info.pStages             = shader_stages;
        graphics_pipeline_create_info.pVertexInputState   = &vertex_input_create_info;
        graphics_pipeline_create_info.pInputAssemblyState = &input_assembly_create_info;
        graphics_pipeline_create_info.pViewportState      = &viewport_state_create_info;
        graphics_pipeline_create_info.pRasterizationState = &rasterization_state_create_info;
        graphics_pipeline_create_info.pMultisampleState   = &multisample_state_create_info;
        graphics_pipeline_create_info.pColorBlendState    = &color_blend_state_create_info;
        graphics_pipeline_create_info.pDepthStencilState  = &depth_stencil_create_info;
        graphics_pipeline_create_info.pDynamicState       = &dynamic_state_create_info;
        graphics_pipeline_create_info.layout =
            m_render_pipelines[_render_pipeline_type_deferred_lighting].layout;
        graphics_pipeline_create_info.renderPass = m_framebuffer.render_pass;
        graphics_pipeline_create_info.subpass    = _main_camera_subpass_deferred_lighting;

        if (!m_rhi->createGraphicsPipeline(
                graphics_pipeline_create_info,
                m_render_pipelines[_render_pipeline_type_deferred_lighting].pipeline)) {
            LOG_ERROR("failed to create deferred lighting pipeline");
        }

        // shader module 仅在创建 pipeline 时使用, 建完即可销毁
        m_rhi->destroyShaderModule(shader_module_vertex);
        m_rhi->destroyShaderModule(shader_module_fragment);

        LOG_INFO("create deferred lighting pipeline end");
        LOG_INFO("createDeferredLightingPipeline end");
    }

    // -------------------------------------------------------------------------
    // forward lighting pipeline (透明材质)
    // 复用 g-buffer 的 descriptor set layout (set 0 = 全局数据, set 1 = 材质),
    // 顶点布局与 mesh.vert 相同, 区别在于:
    //   - 打开 alpha 混合 (src_alpha, 1 - src_alpha)
    //   - 深度测试开启但禁止写入, 避免透明物体破坏深度
    //   - 关闭背面剔除, 玻璃等双面材质需要看到背面
    // -------------------------------------------------------------------------
    void MainCameraPass::createForwardLightingPipeline() {
        const vk::Viewport viewport = m_rhi->getSwapchainInfo().viewport;
        const vk::Rect2D   scissor  = m_rhi->getSwapchainInfo().scissor;

        vk::DescriptorSetLayout descriptor_set_layouts[2] = {
            m_descriptors[_mesh_global].layout,
            m_descriptors[_mesh_per_material].layout};

        vk::PipelineLayoutCreateInfo pipeline_layout_create_info{};
        pipeline_layout_create_info.setLayoutCount = 2;
        pipeline_layout_create_info.pSetLayouts    = descriptor_set_layouts;

        m_rhi->createPipelineLayout(
            pipeline_layout_create_info,
            m_render_pipelines[_render_pipeline_type_forward_lighting].layout);

        auto vertex_code   = VulkanUtil::readSPVFile("shaders/mesh_vert.spv");
        auto fragment_code = VulkanUtil::readSPVFile("shaders/forward_lighting_frag.spv");

        vk::ShaderModule shader_module_vertex   = m_rhi->createShaderModule(vertex_code);
        vk::ShaderModule shader_module_fragment = m_rhi->createShaderModule(fragment_code);

        vk::PipelineShaderStageCreateInfo shader_stages[2] = {};
        shader_stages[0].stage  = vk::ShaderStageFlagBits::eVertex;
        shader_stages[0].pName  = "main";
        shader_stages[0].module = shader_module_vertex;
        shader_stages[1].stage  = vk::ShaderStageFlagBits::eFragment;
        shader_stages[1].pName  = "main";
        shader_stages[1].module = shader_module_fragment;

        auto vertex_binding_descriptions   = MeshVertex::getBindingDescriptions();
        auto vertex_attribute_descriptions = MeshVertex::getAttributeDescriptions();

        vk::PipelineVertexInputStateCreateInfo vertex_input_create_info{};
        vertex_input_create_info.vertexBindingDescriptionCount =
            static_cast<uint32_t>(vertex_binding_descriptions.size());
        vertex_input_create_info.pVertexBindingDescriptions = vertex_binding_descriptions.data();
        vertex_input_create_info.vertexAttributeDescriptionCount =
            static_cast<uint32_t>(vertex_attribute_descriptions.size());
        vertex_input_create_info.pVertexAttributeDescriptions =
            vertex_attribute_descriptions.data();

        vk::PipelineInputAssemblyStateCreateInfo input_assembly_create_info{};
        input_assembly_create_info.topology               = vk::PrimitiveTopology::eTriangleList;
        input_assembly_create_info.primitiveRestartEnable = vk::False;

        vk::PipelineViewportStateCreateInfo viewport_state_create_info{};
        viewport_state_create_info.viewportCount = 1;
        viewport_state_create_info.pViewports    = &viewport;
        viewport_state_create_info.scissorCount  = 1;
        viewport_state_create_info.pScissors     = &scissor;

        vk::PipelineRasterizationStateCreateInfo rasterization_state_create_info{};
        rasterization_state_create_info.depthClampEnable        = vk::False;
        rasterization_state_create_info.rasterizerDiscardEnable = vk::False;
        rasterization_state_create_info.polygonMode             = vk::PolygonMode::eFill;
        rasterization_state_create_info.lineWidth               = 1.0f;
        // 只画正面: 双面透明材质的第 2 遍 (背面由 forward_lighting_back 管线绘制)
        rasterization_state_create_info.cullMode                = vk::CullModeFlagBits::eBack;
        rasterization_state_create_info.frontFace               = vk::FrontFace::eCounterClockwise;
        rasterization_state_create_info.depthBiasEnable         = vk::False;

        vk::PipelineMultisampleStateCreateInfo multisample_state_create_info{};
        multisample_state_create_info.sampleShadingEnable  = vk::False;
        multisample_state_create_info.rasterizationSamples = vk::SampleCountFlagBits::e1;

        vk::PipelineColorBlendAttachmentState color_blend_attachment{};
        color_blend_attachment.colorWriteMask =
            vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
            vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA;
        color_blend_attachment.blendEnable         = vk::True;
        color_blend_attachment.srcColorBlendFactor = vk::BlendFactor::eSrcAlpha;
        color_blend_attachment.dstColorBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha;
        color_blend_attachment.colorBlendOp        = vk::BlendOp::eAdd;
        // 预乘 alpha 的 alpha 通道: dst = src_alpha * 1 + dst * (1 - src_alpha)
        color_blend_attachment.srcAlphaBlendFactor = vk::BlendFactor::eOne;
        color_blend_attachment.dstAlphaBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha;
        color_blend_attachment.alphaBlendOp        = vk::BlendOp::eAdd;

        vk::PipelineColorBlendStateCreateInfo color_blend_state_create_info{};
        color_blend_state_create_info.logicOpEnable   = vk::False;
        color_blend_state_create_info.logicOp         = vk::LogicOp::eCopy;
        color_blend_state_create_info.attachmentCount = 1;
        color_blend_state_create_info.pAttachments    = &color_blend_attachment;

        // 透明材质参与深度测试 (被不透明物体遮挡), 但不写深度
        //
        // 用 eLessOrEqual:
        //   - 玻璃在 G-Buffer 阶段被跳过, 其覆盖区域的深度仍是 clear 值 1.0,
        //     玻璃自身深度 < 1.0, 所以能通过测试
        //   - 玻璃与钟体重叠处, 钟体深度更大(更远), 玻璃在前, 同样通过
        //   因此透明物体能被不透明物体正确遮挡。
        vk::PipelineDepthStencilStateCreateInfo depth_stencil_create_info{};
        depth_stencil_create_info.depthTestEnable       = vk::True;
        depth_stencil_create_info.depthWriteEnable      = vk::False;
        depth_stencil_create_info.depthCompareOp        = vk::CompareOp::eLessOrEqual;
        depth_stencil_create_info.depthBoundsTestEnable = vk::False;
        depth_stencil_create_info.stencilTestEnable     = vk::False;

        std::array<vk::DynamicState, 2> dynamic_states{vk::DynamicState::eViewport,
                                                       vk::DynamicState::eScissor};
        vk::PipelineDynamicStateCreateInfo dynamic_state_create_info{};
        dynamic_state_create_info.dynamicStateCount = static_cast<uint32_t>(dynamic_states.size());
        dynamic_state_create_info.pDynamicStates    = dynamic_states.data();

        vk::GraphicsPipelineCreateInfo graphics_pipeline_create_info{};
        graphics_pipeline_create_info.stageCount          = 2;
        graphics_pipeline_create_info.pStages             = shader_stages;
        graphics_pipeline_create_info.pVertexInputState   = &vertex_input_create_info;
        graphics_pipeline_create_info.pInputAssemblyState = &input_assembly_create_info;
        graphics_pipeline_create_info.pViewportState      = &viewport_state_create_info;
        graphics_pipeline_create_info.pRasterizationState = &rasterization_state_create_info;
        graphics_pipeline_create_info.pMultisampleState   = &multisample_state_create_info;
        graphics_pipeline_create_info.pColorBlendState    = &color_blend_state_create_info;
        graphics_pipeline_create_info.pDepthStencilState  = &depth_stencil_create_info;
        graphics_pipeline_create_info.pDynamicState       = &dynamic_state_create_info;
        graphics_pipeline_create_info.layout =
            m_render_pipelines[_render_pipeline_type_forward_lighting].layout;
        graphics_pipeline_create_info.renderPass = m_framebuffer.render_pass;
        graphics_pipeline_create_info.subpass    = _main_camera_subpass_forward_lighting;

        if (!m_rhi->createGraphicsPipeline(
                graphics_pipeline_create_info,
                m_render_pipelines[_render_pipeline_type_forward_lighting].pipeline)) {
            LOG_ERROR("failed to create forward lighting pipeline");
        }

        // shader module 仅在创建 pipeline 时使用, 建完即可销毁
        m_rhi->destroyShaderModule(shader_module_vertex);
        m_rhi->destroyShaderModule(shader_module_fragment);

        LOG_INFO("create forward lighting pipeline end");
        LOG_INFO("createForwardLightingPipeline end");
    }

    // -------------------------------------------------------------------------
    // forward lighting pipeline (透明材质, 只画背面)
    // 双面透明材质 (玻璃罩) 需要分两遍绘制才能得到正确的外观:
    //   第 1 遍: 剔除正面, 只画背面  -> 先铺上透过玻璃看到的"内壁"
    //   第 2 遍: 剔除背面, 只画正面  -> 再叠加朝向观察者的外层
    // 如果只用 cullMode = eNone 一遍画完, 正反两层会被同时混合,
    // 表现为物体一转过来就异常透明、看不到厚度 (背面没有剔除的错觉)。
    // -------------------------------------------------------------------------
    void MainCameraPass::createForwardLightingBackPipeline() {
        const vk::Viewport viewport = m_rhi->getSwapchainInfo().viewport;
        const vk::Rect2D   scissor  = m_rhi->getSwapchainInfo().scissor;

        vk::DescriptorSetLayout descriptor_set_layouts[2] = {
            m_descriptors[_mesh_global].layout,
            m_descriptors[_mesh_per_material].layout};

        vk::PipelineLayoutCreateInfo pipeline_layout_create_info{};
        pipeline_layout_create_info.setLayoutCount = 2;
        pipeline_layout_create_info.pSetLayouts    = descriptor_set_layouts;

        m_rhi->createPipelineLayout(
            pipeline_layout_create_info,
            m_render_pipelines[_render_pipeline_type_forward_lighting_back].layout);

        auto vertex_code   = VulkanUtil::readSPVFile("shaders/mesh_vert.spv");
        auto fragment_code = VulkanUtil::readSPVFile("shaders/forward_lighting_frag.spv");

        vk::ShaderModule shader_module_vertex   = m_rhi->createShaderModule(vertex_code);
        vk::ShaderModule shader_module_fragment = m_rhi->createShaderModule(fragment_code);

        vk::PipelineShaderStageCreateInfo shader_stages[2] = {};
        shader_stages[0].stage  = vk::ShaderStageFlagBits::eVertex;
        shader_stages[0].pName  = "main";
        shader_stages[0].module = shader_module_vertex;
        shader_stages[1].stage  = vk::ShaderStageFlagBits::eFragment;
        shader_stages[1].pName  = "main";
        shader_stages[1].module = shader_module_fragment;

        auto vertex_binding_descriptions   = MeshVertex::getBindingDescriptions();
        auto vertex_attribute_descriptions = MeshVertex::getAttributeDescriptions();

        vk::PipelineVertexInputStateCreateInfo vertex_input_create_info{};
        vertex_input_create_info.vertexBindingDescriptionCount =
            static_cast<uint32_t>(vertex_binding_descriptions.size());
        vertex_input_create_info.pVertexBindingDescriptions = vertex_binding_descriptions.data();
        vertex_input_create_info.vertexAttributeDescriptionCount =
            static_cast<uint32_t>(vertex_attribute_descriptions.size());
        vertex_input_create_info.pVertexAttributeDescriptions =
            vertex_attribute_descriptions.data();

        vk::PipelineInputAssemblyStateCreateInfo input_assembly_create_info{};
        input_assembly_create_info.topology               = vk::PrimitiveTopology::eTriangleList;
        input_assembly_create_info.primitiveRestartEnable = vk::False;

        vk::PipelineViewportStateCreateInfo viewport_state_create_info{};
        viewport_state_create_info.viewportCount = 1;
        viewport_state_create_info.pViewports    = &viewport;
        viewport_state_create_info.scissorCount  = 1;
        viewport_state_create_info.pScissors     = &scissor;

        vk::PipelineRasterizationStateCreateInfo rasterization_state_create_info{};
        rasterization_state_create_info.depthClampEnable        = vk::False;
        rasterization_state_create_info.rasterizerDiscardEnable = vk::False;
        rasterization_state_create_info.polygonMode             = vk::PolygonMode::eFill;
        rasterization_state_create_info.lineWidth               = 1.0f;
        // 只画背面: 从内侧看到的那一层
        rasterization_state_create_info.cullMode                = vk::CullModeFlagBits::eFront;
        rasterization_state_create_info.frontFace               = vk::FrontFace::eCounterClockwise;
        rasterization_state_create_info.depthBiasEnable         = vk::False;

        vk::PipelineMultisampleStateCreateInfo multisample_state_create_info{};
        multisample_state_create_info.sampleShadingEnable  = vk::False;
        multisample_state_create_info.rasterizationSamples = vk::SampleCountFlagBits::e1;

        vk::PipelineColorBlendAttachmentState color_blend_attachment{};
        color_blend_attachment.colorWriteMask =
            vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
            vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA;
        color_blend_attachment.blendEnable         = vk::True;
        color_blend_attachment.srcColorBlendFactor = vk::BlendFactor::eSrcAlpha;
        color_blend_attachment.dstColorBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha;
        color_blend_attachment.colorBlendOp        = vk::BlendOp::eAdd;
        color_blend_attachment.srcAlphaBlendFactor = vk::BlendFactor::eOne;
        color_blend_attachment.dstAlphaBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha;
        color_blend_attachment.alphaBlendOp        = vk::BlendOp::eAdd;

        vk::PipelineColorBlendStateCreateInfo color_blend_state_create_info{};
        color_blend_state_create_info.logicOpEnable   = vk::False;
        color_blend_state_create_info.logicOp         = vk::LogicOp::eCopy;
        color_blend_state_create_info.attachmentCount = 1;
        color_blend_state_create_info.pAttachments    = &color_blend_attachment;

        vk::PipelineDepthStencilStateCreateInfo depth_stencil_create_info{};
        depth_stencil_create_info.depthTestEnable       = vk::True;
        depth_stencil_create_info.depthWriteEnable      = vk::False;
        depth_stencil_create_info.depthCompareOp        = vk::CompareOp::eLessOrEqual;
        depth_stencil_create_info.depthBoundsTestEnable = vk::False;
        depth_stencil_create_info.stencilTestEnable     = vk::False;

        std::array<vk::DynamicState, 2> dynamic_states{vk::DynamicState::eViewport,
                                                       vk::DynamicState::eScissor};
        vk::PipelineDynamicStateCreateInfo dynamic_state_create_info{};
        dynamic_state_create_info.dynamicStateCount = static_cast<uint32_t>(dynamic_states.size());
        dynamic_state_create_info.pDynamicStates    = dynamic_states.data();

        vk::GraphicsPipelineCreateInfo graphics_pipeline_create_info{};
        graphics_pipeline_create_info.stageCount          = 2;
        graphics_pipeline_create_info.pStages             = shader_stages;
        graphics_pipeline_create_info.pVertexInputState   = &vertex_input_create_info;
        graphics_pipeline_create_info.pInputAssemblyState = &input_assembly_create_info;
        graphics_pipeline_create_info.pViewportState      = &viewport_state_create_info;
        graphics_pipeline_create_info.pRasterizationState = &rasterization_state_create_info;
        graphics_pipeline_create_info.pMultisampleState   = &multisample_state_create_info;
        graphics_pipeline_create_info.pColorBlendState    = &color_blend_state_create_info;
        graphics_pipeline_create_info.pDepthStencilState  = &depth_stencil_create_info;
        graphics_pipeline_create_info.pDynamicState       = &dynamic_state_create_info;
        graphics_pipeline_create_info.layout =
            m_render_pipelines[_render_pipeline_type_forward_lighting_back].layout;
        graphics_pipeline_create_info.renderPass = m_framebuffer.render_pass;
        graphics_pipeline_create_info.subpass    = _main_camera_subpass_forward_lighting;

        if (!m_rhi->createGraphicsPipeline(
                graphics_pipeline_create_info,
                m_render_pipelines[_render_pipeline_type_forward_lighting_back].pipeline)) {
            LOG_ERROR("failed to create forward lighting (back face) pipeline");
        }

        // shader module 仅在创建 pipeline 时使用, 建完即可销毁。
        // 不销毁会导致它在 vkDestroyDevice 前仍然存活 (验证层 VUID-vkDestroyDevice-device-05137)。
        m_rhi->destroyShaderModule(shader_module_vertex);
        m_rhi->destroyShaderModule(shader_module_fragment);

        LOG_INFO("create forward lighting (back face) pipeline end");
        LOG_INFO("createForwardLightingBackPipeline end");
    }

}  // namespace Coconut
