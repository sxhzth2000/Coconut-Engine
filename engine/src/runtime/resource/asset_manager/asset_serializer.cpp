//
// AssetSerializer 实现
//

#include "asset_serializer.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/render_mehs.h"

namespace Coconut {

    namespace {

        // 顶点流的内存布局与 GPU 侧一致 (见 render_mehs.h)
        using VertexPosition      = MeshVertexPosition;
        using VertexNormalTangent = MeshVertexNormalTangent;
        using VertexUV            = MeshVertexUV;

        void copyStringToArray(char* dst, size_t dst_size, const std::string& src) {
            const size_t copy_length = std::min(dst_size - 1, src.size());
            std::memcpy(dst, src.data(), copy_length);
            dst[copy_length] = '\0';
        }

        uint32_t computeValueDimension(AnimationChannel::Path path) {
            switch (path) {
                case AnimationChannel::Path::Rotation:
                    return 4;
                case AnimationChannel::Path::Weights:
                    return 1;
                default:
                    return 3;
            }
        }

    }  // namespace

    // =========================================================================
    // 写入
    // =========================================================================

    void AssetSerializer::writeVertices(WriteBuffer& out, const SceneData& scene) {
        // 先把 3 个流拆好, 与 GPU 布局一致
        std::vector<VertexPosition>      positions;
        std::vector<VertexNormalTangent> normal_tangents;
        std::vector<VertexUV>            uvs;

        uint32_t vertex_total = 0;
        for (const StaticMeshData& mesh : scene.meshes) {
            if (mesh.m_vertex_buffer_data) {
                vertex_total += static_cast<uint32_t>(mesh.m_vertex_buffer_data->size());
            }
        }

        positions.reserve(vertex_total);
        normal_tangents.reserve(vertex_total);
        uvs.reserve(vertex_total);

        for (const StaticMeshData& mesh : scene.meshes) {
            if (!mesh.m_vertex_buffer_data) {
                continue;
            }

            for (const MeshVertexData& vertex : *mesh.m_vertex_buffer_data) {
                VertexPosition position{};
                position.position = glm::vec4(vertex.position, 1.0f);

                VertexNormalTangent normal_tangent{};
                normal_tangent.normal  = glm::vec4(vertex.normal, 0.0f);
                normal_tangent.tangent = glm::vec4(vertex.tangent, 0.0f);

                VertexUV uv{};
                uv.texcoord = glm::vec4(vertex.uv, 0.0f, 0.0f);

                positions.push_back(position);
                normal_tangents.push_back(normal_tangent);
                uvs.push_back(uv);
            }
        }

        // 布局描述 + 3 个流
        AssetVertexLayout layout{};
        layout.vertex_count = static_cast<uint32_t>(positions.size());
        layout.position_stride       = sizeof(VertexPosition);
        layout.normal_tangent_stride = sizeof(VertexNormalTangent);
        layout.uv_stride             = sizeof(VertexUV);
        out.put(layout);

        out.putBytes(positions.data(), positions.size() * sizeof(VertexPosition));
        out.putBytes(normal_tangents.data(), normal_tangents.size() * sizeof(VertexNormalTangent));
        out.putBytes(uvs.data(), uvs.size() * sizeof(VertexUV));
    }

    void AssetSerializer::writeIndices(WriteBuffer& out, const SceneData& scene) {
        std::vector<uint32_t> indices;

        uint32_t index_total = 0;
        for (const StaticMeshData& mesh : scene.meshes) {
            if (mesh.m_index_buffer_data) {
                index_total += static_cast<uint32_t>(mesh.m_index_buffer_data->size());
            }
        }
        indices.reserve(index_total);

        for (const StaticMeshData& mesh : scene.meshes) {
            if (!mesh.m_index_buffer_data) {
                continue;
            }
            indices.insert(indices.end(), mesh.m_index_buffer_data->begin(),
                           mesh.m_index_buffer_data->end());
        }

        out.putBytes(indices.data(), indices.size() * sizeof(uint32_t));
    }

    void AssetSerializer::writeSubMeshes(WriteBuffer& out, const SceneData& scene) {
        for (const StaticMeshData& mesh : scene.meshes) {
            for (const StaticMeshData::SubMesh& submesh : mesh.m_submeshes) {
                AssetSubMeshRecord record{};
                record.index_start    = submesh.index_start;
                record.index_count    = submesh.index_count;
                record.material_index = submesh.material_index;

                std::memcpy(record.model_matrix, &submesh.model_matrix[0][0],
                            sizeof(float) * 16);

                out.put(record);
            }
        }
    }

    void AssetSerializer::writeMaterials(WriteBuffer& out, const SceneData& scene) {
        for (const MaterialData& material : scene.materials) {
            AssetMaterialRecord record{};

            record.base_color_factor[0] = material.base_color_factor.x;
            record.base_color_factor[1] = material.base_color_factor.y;
            record.base_color_factor[2] = material.base_color_factor.z;
            record.base_color_factor[3] = material.base_color_factor.w;

            record.emissive_factor[0] = material.emissive_factor.x;
            record.emissive_factor[1] = material.emissive_factor.y;
            record.emissive_factor[2] = material.emissive_factor.z;

            record.metallic_factor    = material.metallic_factor;
            record.roughness_factor   = material.roughness_factor;
            record.normal_scale       = material.normal_scale;
            record.occlusion_strength = material.occlusion_strength;
            record.alpha_cutoff       = material.alpha_cutoff;

            record.alpha_mode                 = static_cast<uint32_t>(material.alpha_mode);
            record.double_sided               = material.double_sided ? 1u : 0u;
            record.base_color_texture_has_alpha =
                material.base_color_texture_has_alpha ? 1u : 0u;

            record.base_color_texture         = material.base_color_texture_index;
            record.metallic_roughness_texture = material.metallic_roughness_texture_index;
            record.normal_texture             = material.normal_texture_index;
            record.occlusion_texture          = material.occlusion_texture_index;
            record.emissive_texture           = material.emissive_texture_index;

            out.put(record);

            // 材质名紧跟记录 (便于调试与后续反射使用)
            out.putString(material.name);
        }
    }

    void AssetSerializer::writeTextures(WriteBuffer& out, const SceneData& scene) {
        for (const auto& texture : scene.textures) {
            AssetTextureRecord record{};

            if (texture && texture->m_pixels) {
                record.width     = static_cast<uint32_t>(texture->m_width);
                record.height    = static_cast<uint32_t>(texture->m_height);
                record.channels  = static_cast<uint32_t>(texture->m_channels);
                record.is_srgb   = texture->m_is_srgb ? 1u : 0u;
                record.has_alpha = texture->m_has_alpha ? 1u : 0u;
                record.data_size = record.width * record.height * 4;
            }

            out.put(record);

            if (record.data_size > 0) {
                out.putBytes(texture->m_pixels, record.data_size);
            }

            out.putString(texture ? texture->m_name : std::string{});
        }
    }

    void AssetSerializer::writeNodes(WriteBuffer& out, const SceneData& scene) {
        // 先写入所有节点记录与子节点索引数组
        std::vector<uint32_t> child_indices;
        uint32_t              child_offset = 0;

        for (const SceneData::Node& node : scene.nodes) {
            AssetNodeRecord record{};
            record.mesh_index = node.mesh_index;
            record.skin_index = node.skin_index;
            record.parent     = -1;

            record.child_count  = static_cast<uint32_t>(node.children.size());
            record.child_offset = child_offset;

            std::memcpy(record.local_transform, &node.local_transform[0][0],
                        sizeof(float) * 16);

            out.put(record);

            for (int child : node.children) {
                child_indices.push_back(static_cast<uint32_t>(child));
            }
            child_offset += static_cast<uint32_t>(node.children.size());

            out.putString(node.name);
        }

        for (uint32_t index : child_indices) {
            out.put(index);
        }
    }

    void AssetSerializer::writeAnimations(WriteBuffer& out, const SceneData& scene) {
        for (const AnimationClip& clip : scene.animations) {
            AssetAnimationClipRecord clip_record{};
            clip_record.duration      = clip.duration;
            clip_record.channel_count = static_cast<uint32_t>(clip.channels.size());

            // 先占位, 稍后回填 offset
            const size_t clip_record_pos = out.size();
            out.put(clip_record);

            // 名称
            out.putString(clip.name);

            // 每条轨道: 记录 + times 数组 + values 数组
            // 为避免重复计算相对偏移, 这里记录段起始位置
            const size_t anim_section_base = clip_record_pos;

            std::vector<AssetAnimationChannelRecord> channel_records;
            channel_records.reserve(clip.channels.size());

            // 先算出所有 times/values 的绝对位置, 再回填相对偏移
            // 简化做法: 先写记录区(带相对偏移), 再写数据区
            for (const AnimationChannel& channel : clip.channels) {
                AssetAnimationChannelRecord channel_record{};
                channel_record.target_node   = channel.target_node;
                channel_record.path          = static_cast<uint32_t>(channel.path);
                channel_record.keyframe_count = static_cast<uint32_t>(channel.times.size());
                channel_record.value_dimension =
                    channel.value_dimension != 0 ? channel.value_dimension
                                                 : computeValueDimension(channel.path);

                // 占位, 数据写完再回填
                const size_t record_pos = out.size();
                out.put(channel_record);
                channel_record.times_offset  = record_pos;  // 临时记录位置
                channel_record.values_offset = record_pos;
                channel_records.push_back(channel_record);

                // 名称/数据在记录区之后写, 但这里为了简单, 每写完记录就写其数据
                // 用绝对位置回填相对偏移
            }

            // 记录区末尾位置
            const size_t data_area_start = out.size();

            // 回填 channel_offset (记录区紧跟在 clip 记录+名称之后)
            // 简化: 记录区起始 = clip 记录之后 + 名称长度
            // 由于 channel_records 是顺序写入的, 其起始位置 = clip_record_pos + sizeof(clip) + 4 + name_len
            const size_t channel_area_start =
                clip_record_pos + sizeof(AssetAnimationClipRecord) + sizeof(uint32_t) + clip.name.size();

            for (size_t i = 0; i < clip.channels.size(); ++i) {
                const AnimationChannel& channel = clip.channels[i];

                const size_t times_pos  = out.size();
                out.putBytes(channel.times.data(), channel.times.size() * sizeof(float));

                out.alignTo(4);

                const size_t values_pos = out.size();
                out.putBytes(channel.values.data(), channel.values.size() * sizeof(float));

                // 回填偏移 (相对于动画段起始, 这里用文件内绝对偏移, 读取时同样按绝对处理)
                channel_records[i].times_offset  = times_pos;
                channel_records[i].values_offset = values_pos;
            }

            // 把回填好的记录写回记录区 (覆盖之前的占位)
            for (size_t i = 0; i < channel_records.size(); ++i) {
                const size_t record_pos = channel_area_start + i * sizeof(AssetAnimationChannelRecord);
                std::memcpy(out.data.data() + record_pos, &channel_records[i],
                            sizeof(AssetAnimationChannelRecord));
            }

            // 回填 clip 记录的 channel_offset
            clip_record.channel_offset = static_cast<uint32_t>(channel_area_start);
            std::memcpy(out.data.data() + clip_record_pos, &clip_record,
                        sizeof(AssetAnimationClipRecord));

            (void)anim_section_base;
            (void)data_area_start;
        }
    }

    void AssetSerializer::writeSkeletons(WriteBuffer& out, const SceneData& scene) {
        for (const SkeletonData& skeleton : scene.skins) {
            AssetSkeletonRecord record{};
            record.joint_count = static_cast<uint32_t>(skeleton.joints.size());

            const size_t record_pos = out.size();
            out.put(record);
            out.putString(skeleton.name);

            const size_t joint_area = out.size();
            for (const SkeletonJoint& joint : skeleton.joints) {
                AssetSkeletonJointRecord joint_record{};
                joint_record.node_index   = joint.node_index;
                joint_record.parent_joint = joint.parent_joint;
                std::memcpy(joint_record.inverse_bind_matrix,
                            &joint.inverse_bind_matrix[0][0], sizeof(float) * 16);
                out.put(joint_record);
            }

            record.joint_offset = static_cast<uint32_t>(joint_area);
            std::memcpy(out.data.data() + record_pos, &record, sizeof(AssetSkeletonRecord));
        }
    }

    bool AssetSerializer::write(const SceneData& scene,
                                const std::string& output_path,
                                const std::string& source_path,
                                uint64_t source_hash) {
        WriteBuffer buffer;

        // 1. 头部占位
        AssetHeader header{};
        std::memcpy(header.magic, k_asset_magic, sizeof(k_asset_magic));
        header.version      = k_asset_version;
        header.source_hash  = source_hash;
        header.section_count = static_cast<uint32_t>(AssetSectionType::Count);
        buffer.put(header);

        // 2. 段表占位
        const size_t table_pos = buffer.size();
        AssetSectionTable table{};
        buffer.put(table);

        // 3. 依次写入各段, 记录偏移与大小
        auto write_section = [&](AssetSectionType type, uint32_t count,
                                 const std::function<void(WriteBuffer&)>& writer) {
            buffer.alignTo(16);

            AssetSectionEntry& entry = table.entries[static_cast<uint32_t>(type)];
            entry.type   = static_cast<uint32_t>(type);
            entry.offset = buffer.size();
            entry.count  = count;

            writer(buffer);

            entry.size = buffer.size() - entry.offset;
        };

        write_section(AssetSectionType::Vertices, 0,
                      [&](WriteBuffer& b) { writeVertices(b, scene); });

        write_section(AssetSectionType::Indices, 0,
                      [&](WriteBuffer& b) { writeIndices(b, scene); });

        // submesh 总数 = 所有 mesh 的 submeshes 数量之和。
        // 之前这里传 0, 导致 .casset 读取时 submeshes.count=0,
        // 恢复出的 SceneData 没有 submesh (顶点有但无法绘制)。
        uint32_t submesh_count = 0;
        for (const StaticMeshData& mesh : scene.meshes) {
            submesh_count += static_cast<uint32_t>(mesh.m_submeshes.size());
        }
        write_section(AssetSectionType::SubMeshes, submesh_count,
                      [&](WriteBuffer& b) { writeSubMeshes(b, scene); });

        write_section(AssetSectionType::Materials, static_cast<uint32_t>(scene.materials.size()),
                      [&](WriteBuffer& b) { writeMaterials(b, scene); });

        write_section(AssetSectionType::Textures, static_cast<uint32_t>(scene.textures.size()),
                      [&](WriteBuffer& b) { writeTextures(b, scene); });

        write_section(AssetSectionType::Nodes, static_cast<uint32_t>(scene.nodes.size()),
                      [&](WriteBuffer& b) { writeNodes(b, scene); });

        write_section(AssetSectionType::Animations,
                      static_cast<uint32_t>(scene.animations.size()),
                      [&](WriteBuffer& b) { writeAnimations(b, scene); });

        write_section(AssetSectionType::Skeletons, static_cast<uint32_t>(scene.skins.size()),
                      [&](WriteBuffer& b) { writeSkeletons(b, scene); });

        // 4. 回填段表
        header.section_table_offset = static_cast<uint32_t>(table_pos);
        std::memcpy(buffer.data.data(), &header, sizeof(AssetHeader));
        std::memcpy(buffer.data.data() + table_pos, &table, sizeof(AssetSectionTable));

        // 5. 落盘
        std::ofstream file(output_path, std::ios::binary | std::ios::trunc);
        if (!file.is_open()) {
            LOG_ERROR("AssetSerializer::write: cannot open '{}' for writing", output_path);
            return false;
        }

        file.write(reinterpret_cast<const char*>(buffer.data.data()),
                   static_cast<std::streamsize>(buffer.data.size()));
        file.close();

        LOG_INFO("AssetSerializer: wrote '{}' ({} bytes)", output_path, buffer.data.size());
        return true;
    }

    // =========================================================================
    // 读取
    // =========================================================================

    bool AssetSerializer::probe(const std::string& asset_path, AssetHeader& out_header,
                                std::string* out_error) {
        std::ifstream file(asset_path, std::ios::binary);
        if (!file.is_open()) {
            if (out_error) {
                *out_error = "cannot open file";
            }
            return false;
        }

        file.read(reinterpret_cast<char*>(&out_header), sizeof(AssetHeader));

        if (file.gcount() != static_cast<std::streamsize>(sizeof(AssetHeader))) {
            if (out_error) {
                *out_error = "file too small for header";
            }
            return false;
        }

        if (std::memcmp(out_header.magic, k_asset_magic, sizeof(k_asset_magic)) != 0) {
            if (out_error) {
                *out_error = "bad magic (not a .casset file)";
            }
            return false;
        }

        if (out_header.version != k_asset_version) {
            if (out_error) {
                *out_error = "version mismatch: file=" + std::to_string(out_header.version) +
                             " expected=" + std::to_string(k_asset_version);
            }
            return false;
        }

        return true;
    }

    bool AssetSerializer::read(const std::string& asset_path, SceneData& out_scene,
                               std::string* out_error) {
        // 1. 读取整个文件
        std::ifstream file(asset_path, std::ios::binary | std::ios::ate);
        if (!file.is_open()) {
            if (out_error) {
                *out_error = "cannot open file: " + asset_path;
            }
            return false;
        }

        const std::streamsize file_size = file.tellg();
        file.seekg(0);

        std::vector<uint8_t> file_data(static_cast<size_t>(file_size));
        file.read(reinterpret_cast<char*>(file_data.data()), file_size);
        file.close();

        ReadBuffer reader;
        reader.data = file_data.data();
        reader.size = file_data.size();

        // 2. 头部
        AssetHeader header{};
        if (!reader.get(header)) {
            if (out_error) {
                *out_error = "truncated header";
            }
            return false;
        }

        if (std::memcmp(header.magic, k_asset_magic, sizeof(k_asset_magic)) != 0) {
            if (out_error) {
                *out_error = "bad magic";
            }
            return false;
        }

        if (header.version != k_asset_version) {
            if (out_error) {
                *out_error = "version mismatch";
            }
            return false;
        }

        // 3. 段表
        AssetSectionTable table{};
        reader.seek(header.section_table_offset);
        if (!reader.get(table)) {
            if (out_error) {
                *out_error = "truncated section table";
            }
            return false;
        }

        auto section_of = [&](AssetSectionType type) -> const AssetSectionEntry& {
            return table.entries[static_cast<uint32_t>(type)];
        };

        // 4. 顶点 + 索引 -> 组装 StaticMeshData
        {
            const AssetSectionEntry& vtx = section_of(AssetSectionType::Vertices);
            const AssetSectionEntry& idx = section_of(AssetSectionType::Indices);

            AssetVertexLayout layout{};
            reader.seek(vtx.offset);
            if (!reader.get(layout)) {
                if (out_error) {
                    *out_error = "truncated vertex layout";
                }
                return false;
            }

            const size_t positions_size = layout.vertex_count * sizeof(MeshVertexPosition);
            const size_t normals_size   = layout.vertex_count * sizeof(MeshVertexNormalTangent);
            const size_t uvs_size       = layout.vertex_count * sizeof(MeshVertexUV);

            std::vector<MeshVertexPosition>      positions(layout.vertex_count);
            std::vector<MeshVertexNormalTangent> normal_tangents(layout.vertex_count);
            std::vector<MeshVertexUV>            uvs(layout.vertex_count);

            if (!reader.getBytes(positions.data(), positions_size) ||
                !reader.getBytes(normal_tangents.data(), normals_size) ||
                !reader.getBytes(uvs.data(), uvs_size)) {
                if (out_error) {
                    *out_error = "truncated vertex data";
                }
                return false;
            }

            // 合并成一个 StaticMeshData (索引在下面填充)
            StaticMeshData mesh;
            mesh.m_vertex_buffer_data = std::make_shared<std::vector<MeshVertexData>>();
            mesh.m_vertex_buffer_data->resize(layout.vertex_count);

            for (uint32_t i = 0; i < layout.vertex_count; ++i) {
                MeshVertexData& vertex = (*mesh.m_vertex_buffer_data)[i];
                vertex.position = glm::vec3(positions[i].position);
                vertex.normal   = glm::vec3(normal_tangents[i].normal);
                vertex.tangent  = glm::vec3(normal_tangents[i].tangent);
                vertex.uv       = glm::vec2(uvs[i].texcoord);
            }

            // 索引
            const size_t index_bytes = idx.size;
            mesh.m_index_buffer_data = std::make_shared<std::vector<uint32_t>>();
            mesh.m_index_buffer_data->resize(index_bytes / sizeof(uint32_t));

            reader.seek(idx.offset);
            if (!reader.getBytes(mesh.m_index_buffer_data->data(), index_bytes)) {
                if (out_error) {
                    *out_error = "truncated index data";
                }
                return false;
            }

            out_scene.meshes.push_back(std::move(mesh));
        }

        // 5. 子网格 -> 挂到唯一 mesh 上
        {
            const AssetSectionEntry& submeshes = section_of(AssetSectionType::SubMeshes);

            reader.seek(submeshes.offset);
            for (size_t i = 0; i < submeshes.count; ++i) {
                AssetSubMeshRecord record{};
                if (!reader.get(record)) {
                    if (out_error) {
                        *out_error = "truncated submesh record";
                    }
                    return false;
                }

                StaticMeshData::SubMesh submesh{};
                submesh.index_start    = record.index_start;
                submesh.index_count    = record.index_count;
                submesh.material_index = record.material_index;
                std::memcpy(&submesh.model_matrix[0][0], record.model_matrix,
                            sizeof(float) * 16);

                if (!out_scene.meshes.empty()) {
                    out_scene.meshes[0].m_submeshes.push_back(submesh);
                }
            }
        }

        // 6. 材质
        {
            const AssetSectionEntry& materials = section_of(AssetSectionType::Materials);
            reader.seek(materials.offset);

            for (size_t i = 0; i < materials.count; ++i) {
                AssetMaterialRecord record{};
                if (!reader.get(record)) {
                    if (out_error) {
                        *out_error = "truncated material record";
                    }
                    return false;
                }

                MaterialData material;
                material.base_color_factor =
                    glm::vec4(record.base_color_factor[0], record.base_color_factor[1],
                              record.base_color_factor[2], record.base_color_factor[3]);
                material.emissive_factor =
                    glm::vec3(record.emissive_factor[0], record.emissive_factor[1],
                              record.emissive_factor[2]);
                material.metallic_factor        = record.metallic_factor;
                material.roughness_factor       = record.roughness_factor;
                material.normal_scale           = record.normal_scale;
                material.occlusion_strength     = record.occlusion_strength;
                material.alpha_cutoff           = record.alpha_cutoff;
                material.alpha_mode             = static_cast<int>(record.alpha_mode);
                material.alpha_mode_opaque      = (record.alpha_mode == 0);
                material.double_sided           = record.double_sided != 0;
                material.base_color_texture_has_alpha =
                    record.base_color_texture_has_alpha != 0;

                material.base_color_texture_index        = record.base_color_texture;
                material.metallic_roughness_texture_index = record.metallic_roughness_texture;
                material.normal_texture_index            = record.normal_texture;
                material.occlusion_texture_index         = record.occlusion_texture;
                material.emissive_texture_index          = record.emissive_texture;

                reader.getString(material.name);

                out_scene.materials.push_back(std::move(material));
            }
        }

        // 7. 贴图
        {
            const AssetSectionEntry& textures = section_of(AssetSectionType::Textures);
            reader.seek(textures.offset);

            for (size_t i = 0; i < textures.count; ++i) {
                AssetTextureRecord record{};
                if (!reader.get(record)) {
                    if (out_error) {
                        *out_error = "truncated texture record";
                    }
                    return false;
                }

                auto texture = std::make_shared<TextureData>();
                texture->m_width      = static_cast<int>(record.width);
                texture->m_height     = static_cast<int>(record.height);
                texture->m_channels   = static_cast<int>(record.channels);
                texture->m_is_srgb    = record.is_srgb != 0;
                texture->m_has_alpha  = record.has_alpha != 0;
                texture->m_mip_levels = 1;

                if (record.data_size > 0) {
                    // 用 malloc 而不是 stbi__malloc: 后者是 stb 内部符号,
                    // 且 TextureData 析构里调用 stbi_image_free (其默认实现是 free),
                    // 两者必须匹配, 所以这里也必须用 malloc/free 家族。
                    texture->m_pixels = static_cast<unsigned char*>(std::malloc(record.data_size));
                    if (!texture->m_pixels) {
                        if (out_error) {
                            *out_error = "out of memory for texture";
                        }
                        return false;
                    }

                    if (!reader.getBytes(texture->m_pixels, record.data_size)) {
                        if (out_error) {
                            *out_error = "truncated texture data";
                        }
                        return false;
                    }
                }

                reader.getString(texture->m_name);

                out_scene.textures.push_back(texture);
            }
        }

        // 8. 节点
        {
            const AssetSectionEntry& nodes = section_of(AssetSectionType::Nodes);
            reader.seek(nodes.offset);

            // 节点记录与名称交错存放, 子节点索引数组在最后
            std::vector<AssetNodeRecord> raw_nodes;
            raw_nodes.reserve(nodes.count);

            for (size_t i = 0; i < nodes.count; ++i) {
                AssetNodeRecord record{};
                if (!reader.get(record)) {
                    if (out_error) {
                        *out_error = "truncated node record";
                    }
                    return false;
                }

                SceneData::Node node;
                node.mesh_index = record.mesh_index;
                node.skin_index = record.skin_index;
                std::memcpy(&node.local_transform[0][0], record.local_transform,
                            sizeof(float) * 16);

                reader.getString(node.name);

                raw_nodes.push_back(record);
                out_scene.nodes.push_back(std::move(node));
            }

            // 子节点索引数组
            for (size_t i = 0; i < raw_nodes.size(); ++i) {
                const AssetNodeRecord& record = raw_nodes[i];
                for (uint32_t c = 0; c < record.child_count; ++c) {
                    uint32_t child = 0;
                    if (!reader.get(child)) {
                        if (out_error) {
                            *out_error = "truncated child indices";
                        }
                        return false;
                    }
                    out_scene.nodes[i].children.push_back(static_cast<int>(child));
                }
            }

            // 没有父节点的即为根
            std::vector<bool> has_parent(out_scene.nodes.size(), false);
            for (const SceneData::Node& node : out_scene.nodes) {
                for (int child : node.children) {
                    if (child >= 0 && child < static_cast<int>(has_parent.size())) {
                        has_parent[child] = true;
                    }
                }
            }
            for (size_t i = 0; i < has_parent.size(); ++i) {
                if (!has_parent[i]) {
                    out_scene.root_nodes.push_back(static_cast<int>(i));
                }
            }
        }

        // 9. 动画
        {
            const AssetSectionEntry& animations = section_of(AssetSectionType::Animations);
            reader.seek(animations.offset);

            for (size_t a = 0; a < animations.count; ++a) {
                AssetAnimationClipRecord clip_record{};
                if (!reader.get(clip_record)) {
                    if (out_error) {
                        *out_error = "truncated animation clip";
                    }
                    return false;
                }

                AnimationClip clip;
                clip.duration = clip_record.duration;
                reader.getString(clip.name);

                // 轨道记录区 (绝对偏移)
                const size_t channel_area = clip_record.channel_offset;
                const size_t saved_cursor = reader.cursor;

                for (uint32_t c = 0; c < clip_record.channel_count; ++c) {
                    reader.seek(channel_area + c * sizeof(AssetAnimationChannelRecord));

                    AssetAnimationChannelRecord channel_record{};
                    if (!reader.get(channel_record)) {
                        if (out_error) {
                            *out_error = "truncated animation channel";
                        }
                        return false;
                    }

                    AnimationChannel channel;
                    channel.target_node = channel_record.target_node;
                    channel.path        = static_cast<AnimationChannel::Path>(channel_record.path);
                    channel.value_dimension = channel_record.value_dimension;

                    channel.times.resize(channel_record.keyframe_count);
                    if (!channel.times.empty()) {
                        reader.seek(channel_record.times_offset);
                        if (!reader.getBytes(channel.times.data(),
                                             channel.times.size() * sizeof(float))) {
                            if (out_error) {
                                *out_error = "truncated keyframe times";
                            }
                            return false;
                        }
                    }

                    const size_t value_count =
                        static_cast<size_t>(channel_record.keyframe_count) *
                        channel_record.value_dimension;
                    channel.values.resize(value_count);
                    if (value_count > 0) {
                        reader.seek(channel_record.values_offset);
                        if (!reader.getBytes(channel.values.data(),
                                             value_count * sizeof(float))) {
                            if (out_error) {
                                *out_error = "truncated keyframe values";
                            }
                            return false;
                        }
                    }

                    clip.channels.push_back(std::move(channel));
                }

                reader.cursor = saved_cursor;
                out_scene.animations.push_back(std::move(clip));
            }
        }

        // 10. 骨骼
        {
            const AssetSectionEntry& skeletons = section_of(AssetSectionType::Skeletons);
            reader.seek(skeletons.offset);

            for (size_t s = 0; s < skeletons.count; ++s) {
                AssetSkeletonRecord record{};
                if (!reader.get(record)) {
                    if (out_error) {
                        *out_error = "truncated skeleton record";
                    }
                    return false;
                }

                SkeletonData skeleton;
                reader.getString(skeleton.name);

                const size_t saved_cursor = reader.cursor;
                reader.seek(record.joint_offset);

                for (uint32_t j = 0; j < record.joint_count; ++j) {
                    AssetSkeletonJointRecord joint_record{};
                    if (!reader.get(joint_record)) {
                        if (out_error) {
                            *out_error = "truncated joint record";
                        }
                        return false;
                    }

                    SkeletonJoint joint;
                    joint.node_index   = joint_record.node_index;
                    joint.parent_joint = joint_record.parent_joint;
                    std::memcpy(&joint.inverse_bind_matrix[0][0],
                                joint_record.inverse_bind_matrix, sizeof(float) * 16);

                    skeleton.joints.push_back(std::move(joint));
                }

                reader.cursor = saved_cursor;
                out_scene.skins.push_back(std::move(skeleton));
            }
        }

        return true;
    }

    uint64_t AssetSerializer::hashFile(const std::string& path) {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file.is_open()) {
            return 0;
        }

        const std::streamsize file_size = file.tellg();
        file.seekg(0);

        std::vector<uint8_t> data(static_cast<size_t>(file_size));
        file.read(reinterpret_cast<char*>(data.data()), file_size);
        file.close();

        // FNV-1a 64
        uint64_t hash = 1469598103934665603ull;
        for (uint8_t byte : data) {
            hash ^= byte;
            hash *= 1099511628211ull;
        }
        return hash;
    }

}  // namespace Coconut

