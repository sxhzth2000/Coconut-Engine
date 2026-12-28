//
// MainCameraPass: ring buffer 与各 descriptor set 分配/更新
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

    void MainCameraPass::refreshMaterialDescriptors() {
        if (!m_rhi || !m_global_render_resource) {
            return;
        }

        // 只处理还没有 descriptor set 的材质 (新追加的)
        auto& materials = m_global_render_resource->_materials;

        for (MaterialRenderResource& material : materials) {
            if (material._descriptor_set) {
                continue;
            }

            vk::DescriptorSetAllocateInfo allocate_info{};
            allocate_info.descriptorPool     = m_rhi->getDescriptorPool();
            allocate_info.descriptorSetCount = 1;
            allocate_info.pSetLayouts        = &m_descriptors[_mesh_per_material].layout;

            if (!m_rhi->allocateDescriptorSets(allocate_info, material._descriptor_set)) {
                LOG_ERROR("refreshMaterialDescriptors: allocation failed");
                continue;
            }

            vk::DescriptorBufferInfo uniform_buffer_info{};
            uniform_buffer_info.buffer = material._uniform_buffer;
            uniform_buffer_info.offset = 0;
            uniform_buffer_info.range  = sizeof(PBRMaterialUniformObject);

            const vk::Sampler sampler =
                material._sampler ? material._sampler
                                  : m_rhi->getOrCreateDefaultSampler(Default_Sampler_Linear);

            const vk::ImageView base_color_view =
                material._base_color_view ? material._base_color_view
                                          : m_global_render_resource->_default_white._image_view;
            const vk::ImageView mr_view =
                material._metallic_roughness_view
                    ? material._metallic_roughness_view
                    : m_global_render_resource->_default_metallic_roughness._image_view;
            const vk::ImageView normal_view =
                material._normal_view ? material._normal_view
                                      : m_global_render_resource->_default_flat_normal._image_view;
            const vk::ImageView occlusion_view =
                material._occlusion_view ? material._occlusion_view
                                         : m_global_render_resource->_default_white._image_view;
            const vk::ImageView emissive_view =
                material._emissive_view ? material._emissive_view
                                        : m_global_render_resource->_default_black._image_view;

            vk::DescriptorImageInfo image_infos[5] = {};
            image_infos[0] = vk::DescriptorImageInfo(sampler, base_color_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);
            image_infos[1] = vk::DescriptorImageInfo(sampler, mr_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);
            image_infos[2] = vk::DescriptorImageInfo(sampler, normal_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);
            image_infos[3] = vk::DescriptorImageInfo(sampler, occlusion_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);
            image_infos[4] = vk::DescriptorImageInfo(sampler, emissive_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);

            std::vector<vk::WriteDescriptorSet> writes;

            vk::WriteDescriptorSet uniform_write{};
            uniform_write.dstSet          = material._descriptor_set;
            uniform_write.dstBinding      = 0;
            uniform_write.descriptorCount = 1;
            uniform_write.descriptorType  = vk::DescriptorType::eUniformBuffer;
            uniform_write.pBufferInfo     = &uniform_buffer_info;
            writes.push_back(uniform_write);

            for (uint32_t i = 0; i < 5; ++i) {
                vk::WriteDescriptorSet image_write{};
                image_write.dstSet          = material._descriptor_set;
                image_write.dstBinding      = 1 + i;
                image_write.descriptorCount = 1;
                image_write.descriptorType  = vk::DescriptorType::eCombinedImageSampler;
                image_write.pImageInfo      = &image_infos[i];
                writes.push_back(image_write);
            }

            m_rhi->updateDescriptorSets(writes);

            LOG_INFO("refreshMaterialDescriptors: material descriptor rebuilt");
        }
    }


    // =========================================================================
    // ring buffer (per frame + per draw call storage buffer)
    // =========================================================================
    void MainCameraPass::initRingBuffer() {
        if (!m_global_render_resource) {
            LOG_ERROR("Global render resource is null!");
            return;
        }

        auto &storage_buffer = m_global_render_resource->_storageBuffer;

        if (!storage_buffer._buffer) {
            m_rhi->createBufferVMA(k_global_storage_buffer_size,
                                   vk::BufferUsageFlagBits::eStorageBuffer |
                                       vk::BufferUsageFlagBits::eTransferDst,
                                   VMA_MEMORY_USAGE_CPU_TO_GPU, storage_buffer._buffer,
                                   storage_buffer._vmaAllocation);
        }

        if (!storage_buffer._mappedData) {
            storage_buffer._mappedData = m_rhi->mapBuffer(storage_buffer._vmaAllocation);
        }

        if (!storage_buffer._buffer || !storage_buffer._mappedData) {
            LOG_ERROR("failed to prepare global storage buffer");
        }
    }


    // =========================================================================
    // descriptor sets
    // =========================================================================
    void MainCameraPass::setupDescriptorSet() {
        setupModelGlobalDescriptorSet();
        setupMaterialDescriptorSet();
        setupGbufferLightingDescriptorSet();
        setupFrameBufferDescriptorSet();
    }


    void MainCameraPass::setupModelGlobalDescriptorSet() {
        LOG_INFO("setupModelGlobalDescriptorSet start");

        if (!m_global_render_resource) {
            LOG_ERROR("Global render resource is null!");
            return;
        }

        auto &storage_buffer = m_global_render_resource->_storageBuffer;

        vk::DescriptorSetAllocateInfo allocate_info{};
        allocate_info.descriptorPool     = m_rhi->getDescriptorPool();
        allocate_info.descriptorSetCount = 1;
        allocate_info.pSetLayouts        = &m_descriptors[_mesh_global].layout;

        if (!m_rhi->allocateDescriptorSets(allocate_info, m_descriptors[_mesh_global].descriptor_set)) {
            LOG_ERROR("failed to allocate mesh global descriptor set");
            return;
        }

        vk::DescriptorBufferInfo perframe_buffer_info{};
        perframe_buffer_info.buffer = storage_buffer._buffer;
        perframe_buffer_info.offset = 0;
        perframe_buffer_info.range  = sizeof(MeshPerframeStorageBufferObject);

        vk::DescriptorBufferInfo perdrawcall_buffer_info{};
        perdrawcall_buffer_info.buffer = storage_buffer._buffer;
        perdrawcall_buffer_info.offset = 0;
        perdrawcall_buffer_info.range  = sizeof(MeshPerdrawcallStorageBufferObject);

        std::vector<vk::WriteDescriptorSet> writes;

        vk::WriteDescriptorSet perframe_write{};
        perframe_write.dstSet          = m_descriptors[_mesh_global].descriptor_set;
        perframe_write.dstBinding      = 0;
        perframe_write.descriptorCount = 1;
        perframe_write.descriptorType  = vk::DescriptorType::eStorageBufferDynamic;
        perframe_write.pBufferInfo     = &perframe_buffer_info;
        writes.push_back(perframe_write);

        vk::WriteDescriptorSet perdrawcall_write{};
        perdrawcall_write.dstSet          = m_descriptors[_mesh_global].descriptor_set;
        perdrawcall_write.dstBinding      = 1;
        perdrawcall_write.descriptorCount = 1;
        perdrawcall_write.descriptorType  = vk::DescriptorType::eStorageBufferDynamic;
        perdrawcall_write.pBufferInfo     = &perdrawcall_buffer_info;
        writes.push_back(perdrawcall_write);

        m_rhi->updateDescriptorSets(writes);

        LOG_INFO("setupModelGlobalDescriptorSet end");
    }


    void MainCameraPass::setupMaterialDescriptorSet() {
        LOG_INFO("setupMaterialDescriptorSet start");

        if (!m_global_render_resource) {
            LOG_ERROR("Global render resource is null!");
            return;
        }

        auto &materials = m_global_render_resource->_materials;

        for (MaterialRenderResource &material : materials) {
            vk::DescriptorSetAllocateInfo allocate_info{};
            allocate_info.descriptorPool     = m_rhi->getDescriptorPool();
            allocate_info.descriptorSetCount = 1;
            allocate_info.pSetLayouts        = &m_descriptors[_mesh_per_material].layout;

            if (!m_rhi->allocateDescriptorSets(allocate_info, material._descriptor_set)) {
                LOG_ERROR("failed to allocate material descriptor set");
                continue;
            }

            vk::DescriptorBufferInfo uniform_buffer_info{};
            uniform_buffer_info.buffer = material._uniform_buffer;
            uniform_buffer_info.offset = 0;
            uniform_buffer_info.range  = sizeof(PBRMaterialUniformObject);

            vk::DescriptorImageInfo image_infos[5] = {};
            image_infos[0] = vk::DescriptorImageInfo(material._sampler, material._base_color_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);
            image_infos[1] = vk::DescriptorImageInfo(material._sampler, material._metallic_roughness_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);
            image_infos[2] = vk::DescriptorImageInfo(material._sampler, material._normal_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);
            image_infos[3] = vk::DescriptorImageInfo(material._sampler, material._occlusion_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);
            image_infos[4] = vk::DescriptorImageInfo(material._sampler, material._emissive_view,
                                                     vk::ImageLayout::eShaderReadOnlyOptimal);

            std::vector<vk::WriteDescriptorSet> writes;

            vk::WriteDescriptorSet uniform_write{};
            uniform_write.dstSet          = material._descriptor_set;
            uniform_write.dstBinding      = 0;
            uniform_write.descriptorCount = 1;
            uniform_write.descriptorType  = vk::DescriptorType::eUniformBuffer;
            uniform_write.pBufferInfo     = &uniform_buffer_info;
            writes.push_back(uniform_write);

            for (uint32_t i = 0; i < 5; ++i) {
                vk::WriteDescriptorSet texture_write{};
                texture_write.dstSet          = material._descriptor_set;
                texture_write.dstBinding      = 1 + i;
                texture_write.descriptorCount = 1;
                texture_write.descriptorType  = vk::DescriptorType::eCombinedImageSampler;
                texture_write.pImageInfo      = &image_infos[i];
                writes.push_back(texture_write);
            }

            m_rhi->updateDescriptorSets(writes);
        }

        LOG_INFO("setupMaterialDescriptorSet end ({} materials)", materials.size());
    }


    void MainCameraPass::setupGbufferLightingDescriptorSet() {
        LOG_INFO("setupGbufferLightingDescriptorSet start");

        // 每张 swapchain image 的 G-Buffer / 深度不同, 需要各自一份 descriptor set
        const auto &swapchain_info = m_rhi->getSwapchainInfo();
        m_lighting_descriptor_sets.assign(swapchain_info.image_views.size(), vk::DescriptorSet{});

        for (size_t image_index = 0; image_index < m_lighting_descriptor_sets.size(); ++image_index) {
            vk::DescriptorSetAllocateInfo allocate_info{};
            allocate_info.descriptorPool     = m_rhi->getDescriptorPool();
            allocate_info.descriptorSetCount = 1;
            allocate_info.pSetLayouts        = &m_descriptors[_deferred_lighting].layout;

            if (!m_rhi->allocateDescriptorSets(allocate_info,
                                               m_lighting_descriptor_sets[image_index])) {
                LOG_ERROR("failed to allocate deferred lighting descriptor set: {}", image_index);
            }
        }
    }


    void MainCameraPass::setupFrameBufferDescriptorSet() {
        LOG_INFO("setupFrameBufferDescriptorSet start");

        if (!m_global_render_resource) {
            LOG_ERROR("Global render resource is null!");
            return;
        }

        auto &storage_buffer = m_global_render_resource->_storageBuffer;

        vk::DescriptorBufferInfo perframe_buffer_info{};
        perframe_buffer_info.buffer = storage_buffer._buffer;
        perframe_buffer_info.offset = 0;
        perframe_buffer_info.range  = sizeof(MeshPerframeStorageBufferObject);

        const vk::Sampler input_attachment_sampler =
            m_rhi->getOrCreateDefaultSampler(Default_Sampler_Nearest);

        for (size_t image_index = 0; image_index < m_lighting_descriptor_sets.size(); ++image_index) {
            if (!m_lighting_descriptor_sets[image_index]) {
                continue;
            }

            const FramebufferAttachment *gbuffer =
                &m_gbuffer_attachments[image_index * _main_camera_pass_custom_attachment_count];

            vk::DescriptorImageInfo input_attachment_infos[4] = {};
            input_attachment_infos[0] = vk::DescriptorImageInfo(
                input_attachment_sampler, gbuffer[_main_camera_pass_gbuffer_a].view,
                vk::ImageLayout::eShaderReadOnlyOptimal);
            input_attachment_infos[1] = vk::DescriptorImageInfo(
                input_attachment_sampler, gbuffer[_main_camera_pass_gbuffer_b].view,
                vk::ImageLayout::eShaderReadOnlyOptimal);
            input_attachment_infos[2] = vk::DescriptorImageInfo(
                input_attachment_sampler, gbuffer[_main_camera_pass_gbuffer_c].view,
                vk::ImageLayout::eShaderReadOnlyOptimal);
            input_attachment_infos[3] = vk::DescriptorImageInfo(
                input_attachment_sampler,
                m_rhi->getDepthImageInfo(static_cast<uint32_t>(image_index)).depth_image_view,
                vk::ImageLayout::eShaderReadOnlyOptimal);

            std::vector<vk::WriteDescriptorSet> writes;

            for (uint32_t i = 0; i < 4; ++i) {
                vk::WriteDescriptorSet input_write{};
                input_write.dstSet          = m_lighting_descriptor_sets[image_index];
                input_write.dstBinding      = i;
                input_write.descriptorCount = 1;
                input_write.descriptorType  = vk::DescriptorType::eInputAttachment;
                input_write.pImageInfo      = &input_attachment_infos[i];
                writes.push_back(input_write);
            }

            vk::WriteDescriptorSet perframe_write{};
            perframe_write.dstSet          = m_lighting_descriptor_sets[image_index];
            perframe_write.dstBinding      = 4;
            perframe_write.descriptorCount = 1;
            perframe_write.descriptorType  = vk::DescriptorType::eStorageBufferDynamic;
            perframe_write.pBufferInfo     = &perframe_buffer_info;
            writes.push_back(perframe_write);

            // binding 5: 环境贴图 (未加载时退化为默认黑色 1x1)
            const auto& env = m_global_render_resource->_environment_map;
            const vk::ImageView env_view =
                env._image_view ? env._image_view
                                : m_global_render_resource->_default_black._image_view;
            const vk::Sampler env_sampler =
                env._sampler_ ? env._sampler_
                              : m_rhi->getOrCreateDefaultSampler(Default_Sampler_Linear);

            vk::DescriptorImageInfo env_info{};
            env_info.sampler     = env_sampler;
            env_info.imageView   = env_view;
            env_info.imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal;

            vk::WriteDescriptorSet env_write{};
            env_write.dstSet          = m_lighting_descriptor_sets[image_index];
            env_write.dstBinding      = 5;
            env_write.descriptorCount = 1;
            env_write.descriptorType  = vk::DescriptorType::eCombinedImageSampler;
            env_write.pImageInfo      = &env_info;
            writes.push_back(env_write);

            // binding 6: 方向光阴影贴图 (未提供时回退到默认黑色纹理, 阴影关闭由 shader 控制)
            const vk::ImageView shadow_view =
                m_shadow_map_view ? m_shadow_map_view
                                  : m_global_render_resource->_default_white._image_view;
            const vk::Sampler shadow_sampler =
                m_shadow_map_sampler ? m_shadow_map_sampler
                                     : m_rhi->getOrCreateDefaultSampler(Default_Sampler_Linear);

            vk::DescriptorImageInfo shadow_info{};
            shadow_info.sampler     = shadow_sampler;
            shadow_info.imageView   = shadow_view;
            shadow_info.imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal;

            vk::WriteDescriptorSet shadow_write{};
            shadow_write.dstSet          = m_lighting_descriptor_sets[image_index];
            shadow_write.dstBinding      = 6;
            shadow_write.descriptorCount = 1;
            shadow_write.descriptorType  = vk::DescriptorType::eCombinedImageSampler;
            shadow_write.pImageInfo      = &shadow_info;
            writes.push_back(shadow_write);

            m_rhi->updateDescriptorSets(writes);
        }

        LOG_INFO("setupFrameBufferDescriptorSet end");
    }

}  // namespace Coconut
