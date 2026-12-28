//
// Created by Tan Hao on 2026/7/30.
//

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <vulkan/vulkan.hpp>
#include <VulkanMemoryAllocator/include/vk_mem_alloc.h>

#include "runtime/function/render/common/render_common.h"
#include "runtime/function/render/common/render_mesh.h"
#include "runtime/function/render/resource/render_resource_base.h"
#include "runtime/function/render/scene/render_scene.h"
#include "runtime/resource/res_type/components/static_mesh_component.h"
#include "runtime/resource/res_type/types.h"

namespace Coconut {

    class RHI;
    class ResourceManager;

    struct VmaBuffer
    {
        vk::Buffer    _buffer_{nullptr};
        VmaAllocation vmaAllocation{nullptr};
    };

    struct Texture
    {
        vk::Image     _image_{nullptr};
        vk::ImageView _image_view{nullptr};
        vk::Sampler   _sampler_{nullptr};
        VmaAllocation vmaAllocation{nullptr};
    };

    struct StorageBuffer {
        vk::Buffer    _buffer{nullptr};
        VmaAllocation _vmaAllocation{nullptr};
        void*         _mappedData = nullptr;
    };

    // 4 个独立顶点流 (position / normal+tangent / uv / skin) + 1 个索引缓冲
    struct VulkanMeshBuffer {
        VmaBuffer _vertex_position_buffer;
        VmaBuffer _vertex_normal_tangent_buffer;
        VmaBuffer _vertex_uv_buffer;
        VmaBuffer _vertex_skin_buffer;
        VmaBuffer _index_buffer;
    };

    // 一个材质对应的所有 GPU 资源
    struct MaterialRenderResource
    {
        PBRMaterialUniformObject _uniform_data;

        vk::Buffer    _uniform_buffer{nullptr};
        VmaAllocation _uniform_buffer_allocation{nullptr};

        vk::Sampler   _sampler{nullptr};
        vk::ImageView _base_color_view{nullptr};
        vk::ImageView _metallic_roughness_view{nullptr};
        vk::ImageView _normal_view{nullptr};
        vk::ImageView _occlusion_view{nullptr};
        vk::ImageView _emissive_view{nullptr};

        // 由 MainCameraPass 写入
        vk::DescriptorSet _descriptor_set{nullptr};
    };

    struct GlobalRenderResource
    {
        StorageBuffer _storageBuffer;

        VulkanMeshBuffer _meshBuffer;

        SceneData                  _scene;
        std::vector<Texture>       _textures;   // 与 _scene.textures 一一对应
        std::vector<MaterialRenderResource> _materials;

        // ECS 世界: 每个 submesh 一个实体, 携带 Transform/Mesh/Material/PBRMaterial 组件
        RenderScene _render_scene;

        // ---------------------------------------------------------------------
        // 每帧由 ECS 收集的绘制列表 (替代原先遍历 _scene.meshes[].m_submeshes)
        //
        // 渲染不再依赖静态的 glTF 结构, 因此 UI 增删实体能立即生效。
        // ---------------------------------------------------------------------
        std::vector<RenderDrawCall> _opaque_draw_calls;
        std::vector<RenderDrawCall> _transparent_draw_calls;

        // 缺失贴图时使用的 1x1 默认贴图
        Texture _default_white;
        Texture _default_black;
        Texture _default_flat_normal;
        Texture _default_metallic_roughness;

        // 环境贴图 (equirectangular HDR, 如 .exr)。
        // 由 EXR 解码后上传为 float 格式纹理, 供 IBL 计算间接漫反射/镜面反射。
        Texture     _environment_map;
        bool        _has_environment_map{false};
        std::string _environment_map_path;
        // 环境光强度 (UI 可调)
        float       _environment_intensity{1.0f};
        // 环境贴图代数: 每次重新加载递增, MainCameraPass 据此重绑 descriptor
        uint32_t    _environment_generation{0};

        // 每个 draw call 的 model matrix, 顺序与 MainCameraPass 遍历 submesh 的顺序一致
        std::vector<glm::mat4> _draw_model_matrices;
        uint32_t               _draw_call_count{0};
        // 其中走 forward lighting subpass 的透明 draw call 数量
        uint32_t               _transparent_draw_call_count{0};
        uint32_t               _vertex_count{0};
        uint32_t               _triangle_count{0};
    };


    class RenderResource : public RenderResourceBase {
    public:
        // 初始化空场景: 不加载任何模型, 但创建全部 GPU 资源与默认相机/灯光实体。
        // 用于"启动时无模型"或加载 .cscene 前的基础设施准备。
        void initializeEmpty(RHI* rhi);
        // 用已保存的 m_rhi 初始化空场景 (UI Load 用)
        void initializeEmpty();

        // 按场景实体的 StaticMeshComponent 配方重建全部几何。
        // 遍历 scene registry 中所有几何实体, 清空 GPU 后逐个 append,
        // 并把新的 index_start/material_index 写回组件。
        void rebuildGeometryFromRecipes(ResourceManager* asset_manager);

        // 请求下一帧重建几何 (UI 回调里调用, 不能在命令录制后立即重建)。
        // 真正重建发生在下一帧 tick 开头 (flushPendingBufferDestroys 之后)。
        void requestGeometryRebuild() { m_pending_rebuild_request = true; }

        // 若有待处理的几何重建请求, 执行它 (tick 开头调用, 命令录制前)。
        void processPendingRebuild(ResourceManager* asset_manager);

        // 只重置 GPU 几何/材质/贴图资源与 CPU 镜像, 不触碰场景 registry 实体。
        // 供 rebuildGeometryFromRecipes 使用 (实体句柄必须保持有效)。
        void resetGpuGeometry();

        // 释放 initializeEmpty() 创建的全部 GPU 资源。
        // 必须在 RHI 销毁 (device 仍在) 之前调用。
        // 可重复调用, 内部会把句柄置空。
        void destroy();

        // ---------------------------------------------------------------------
        // 运行时追加内置图元 (立方体/球/平面/圆柱/胶囊)
        //
        // 把新图元的顶点/索引追加到统一的 GPU 缓冲, 并创建一个默认材质,
        // 返回 (index_start, index_count, material_index)。
        // 返回 false 表示追加失败。
        // ---------------------------------------------------------------------
        bool appendPrimitive(const Geometry& geometry, const glm::vec4& base_color,
                             uint32_t& out_index_start, uint32_t& out_index_count,
                             int32_t& out_material_index);

        // 追加一个新材质 (返回其索引)
        int32_t appendMaterial(const glm::vec4& base_color, float metallic, float roughness,
                               uint32_t alpha_mode = 0);

        // 动态追加一个外部模型 (SceneData) 到 GPU 缓冲。
        // 把所有 mesh 的顶点/索引合并追加, 每个 submesh 创建一个材质。
        // 返回创建的 draw call 信息: index_start / material_index 数组。
        struct AppendedSubMesh {
            uint32_t index_start{0};
            uint32_t index_count{0};
            int32_t  material_index{-1};
            // 贴图引用索引 (指向 _textures), 由 appendScene 上传后填入
            int32_t base_color_texture{-1};
            int32_t metallic_roughness_texture{-1};
            int32_t normal_texture{-1};
            int32_t occlusion_texture{-1};
            int32_t emissive_texture{-1};
            glm::vec4 base_color{0.8f};   // glTF 材质的基础色, 供 UI 组件显示

            // 该 submesh 所属 glTF 节点的世界变换 (顶点本身是节点局部坐标)。
            // 必须一路带到 SubMesh.local_transform, 否则车轮/指针这类
            // 带自身 TRS 的节点会全部堆到模型原点那一份姿态上。
            glm::mat4 local_transform{1.0f};

            // 蒙皮网格所属 skin 下标 (-1 = 非蒙皮网格)
            int32_t skin_index{-1};

            // 导入材质的透明属性。必须复制进 PBRMaterialComponent, 否则
            // syncMaterials() 每帧都会用它把 GPU uniform 覆盖回 OPAQUE。
            uint32_t alpha_mode{0};        // 0: OPAQUE, 1: MASK, 2: BLEND
            bool     double_sided{false};
            bool     has_alpha_texture{false};
        };
        bool appendScene(const SceneData& scene,
                         std::vector<AppendedSubMesh>& out_submeshes);

        // 用完整 MaterialData (含贴图索引) 创建 GPU 材质。
        // texture_base 是贴图全局索引偏移 (appendScene 已上传新贴图)。
        int32_t appendMaterialFull(const MaterialData& material, int32_t texture_base,
                                   AppendedSubMesh& out_info);

        // ---------------------------------------------------------------------
        // 实体级材质独立化 + 换纹理
        // ---------------------------------------------------------------------

        // 给材质的某个槽位换贴图 (加载文件 -> 上传 -> 绑定 view)。
        //   slot: 0=baseColor 1=metallicRoughness 2=normal 3=occlusion 4=emissive
        //   path: 图片路径 (空字符串表示恢复默认)
        // 成功后材质的 _descriptor_set 置空, 下一帧由 refreshMaterialDescriptors 重建。
        bool setMaterialTexture(int32_t material_index, uint32_t slot, const std::string& path);

        // 若 material_index 被多个 submesh 共用 (同模型的多个实例), 克隆一份独占材质
        // 返回新材质索引; 独占时原样返回 material_index。
        // 用于按单个 submesh 改贴图前, 避免连带改掉共享该材质的其它实例。
        int32_t detachMaterialIfShared(int32_t material_index);

        // 加载一张图片为 GPU 纹理, 返回其贴图索引 (指向 _textures); 失败返回 -1。
        int32_t loadTextureToPool(const std::string& path, bool is_srgb);

        // 每帧帧首调用: waitIdle 后释放上一帧待销毁的旧缓冲。
        // 必须在任何命令录制之前调用, 否则会销毁正在被引用的 buffer。
        void flushPendingBufferDestroys();

        // 同步 ECS 材质组件 -> GPU uniform buffer。
        // 逐字段比较 CPU 组件与 GPU uniform, 不同则上传 (不依赖 dirty 标志,
        // 因为反射 setter 不设置 dirty)。
        void syncMaterials();

        // 加载 HDR 环境贴图 (equirectangular .exr / .hdr) 并上传为 float 纹理。
        // 成功返回 true。旧环境贴图会先入队延迟销毁。
        bool loadEnvironmentMap(const std::string& path);

        // 环境贴图强度 (UI 调节)
        void  setEnvironmentIntensity(float intensity) {
            m_global_render_resource._environment_intensity = intensity;
        }
        float environmentIntensity() const {
            return m_global_render_resource._environment_intensity;
        }
        bool hasEnvironmentMap() const {
            return m_global_render_resource._has_environment_map;
        }
        const std::string& environmentMapPath() const {
            return m_global_render_resource._environment_map_path;
        }

        // 从 submesh 内嵌材质的贴图路径重新加载并绑定贴图。
        // 用于场景反序列化后: 材质的 5 个 *_texture 字段只保存了文件路径,
        // 需要在 GPU 侧重新加载并绑定。
        void applyTextureSlotsFromComponents();

        // 计算 StaticMesh 在实体本地空间的 AABB:
        //   traverse 每个 submesh 的索引范围, 取 CPU 镜像顶点 × submesh.local_transform 的并集。
        //   导入模型用它自动生成匹配的碰撞体 (half_extents = 半尺寸, collider_offset = 中心)。
        //   蒙皮网格传入 skeleton 时会先按当前姿态 skin_matrix 蒙皮再取包围盒。
        // 返回 false 表示没有任何有效顶点 (CPU 镜像尚未建立该网格)。
        bool computeLocalBounds(const StaticMeshComponent& mesh, glm::vec3& out_min,
                                glm::vec3& out_max,
                                const SkeletonComponent* skeleton = nullptr) const;

        // 为每个 draw call 计算保守的世界空间 AABB, 写入 RenderDrawCall::world_bounds。
        // 用于阴影 pass 按级联光空间盒裁剪投射物。
        //   - 局部 (骨骼绑定空间) AABB 按索引范围缓存, 只有首次见到该段几何时遍历 CPU 镜像;
        //   - 非蒙皮: 局部 AABB 8 个角点 × world_matrix;
        //   - 蒙皮: 每个骨骼 skin_matrix 展开局部 AABB 后取并集 (保守覆盖当前姿态)。
        void updateDrawCallWorldBounds(std::vector<RenderDrawCall>& draw_calls);

        // 顶点/索引总数 (追加图元后更新)
        uint32_t vertexCount() const { return m_global_render_resource._vertex_count; }
        uint32_t indexCount() const;

        // 每帧更新 per-frame / per-draw 数据 (frame_index 决定写入哪一帧的区域)
        // bone_matrices[i] 是第 i 个 draw call 的蒙皮矩阵 (空 = 非蒙皮)。
        void updatePerFrameData(uint32_t frame_index,
                                const MeshPerframeStorageBufferObject& perframe_object,
                                const std::vector<glm::mat4>&         model_matrices,
                                const std::vector<std::vector<glm::mat4>>& bone_matrices);

        // global rendering resource, include IBL data, global storage buffer
        GlobalRenderResource m_global_render_resource;

    private:
        Texture createTextureFromPixels(const unsigned char* pixels, uint32_t width, uint32_t height,
                                        bool is_srgb);
        Texture createTexture(const TextureData& texture_data);

        // 从 float RGBA 像素创建 HDR 纹理 (R16G16B16A16_SFLOAT, 线性空间)。
        // 用于环境贴图 (EXR/HDR), 避免 8-bit 量化丢失高动态范围。
        Texture createHdrTextureFromFloatPixels(const float* pixels, uint32_t width, uint32_t height);

        void createTextures();

        void createMaterials();

        void createGlobalStorageBuffer();

        // 单个贴图的释放 (image + view)
        void destroyTexture(Texture& texture);

        // ---------------------------------------------------------------------
        // CPU 侧顶点/索引镜像
        //
        // GPU 缓冲是定长的, 追加图元时必须重建。保留一份 CPU 副本,
        // 追加时合并后整体重传 (代价低: 只在用户点"添加模型"时发生一次)。
        // ---------------------------------------------------------------------
        std::vector<MeshVertexPosition>      m_cpu_positions;
        std::vector<MeshVertexNormalTangent> m_cpu_normal_tangents;
        std::vector<MeshVertexUV>            m_cpu_uvs;
        std::vector<MeshVertexSkin>          m_cpu_skins;
        std::vector<uint32_t>                m_cpu_indices;

        // 局部 AABB 缓存: key = (index_start << 32) | index_count。
        // 几何重建 (resetGpuGeometry) 时清空。
        struct CachedBounds {
            glm::vec3 min{0.0f};
            glm::vec3 max{0.0f};
            bool      valid{false};
        };
        struct CachedLocalBounds {
            // 全部顶点 (绑定姿态)
            CachedBounds overall;
            // 每根骨骼影响顶点的绑定空间 AABB (仅蒙皮网格填充)
            std::vector<CachedBounds> joints;
        };
        std::unordered_map<uint64_t, CachedLocalBounds> m_local_bounds_cache;

        // 把 CPU 镜像整体上传到 GPU (旧缓冲进入延迟销毁队列)
        void rebuildMeshBuffers();

        // 同 source_path 模型实体的共享几何/材质模板 (首次 appendScene 的结果)。
        // 重复实体复用同一 index 段与同一材质索引, 这样同网格同材质的实例
        // 才能被 groupOpaqueDrawCalls 合并成一次 instanced draw。
        // 几何重建 (resetGpuGeometry) 时清空。
        std::unordered_map<std::string, std::vector<AppendedSubMesh>> m_shared_model_templates;

        // 某个材质索引当前被多少个 submesh 引用 (判断是否需要 COW 分离)
        uint32_t materialReferenceCount(int32_t material_index) const;

        // 克隆一份新材质 (独立 uniform buffer / descriptor set, 贴图 view 共享)。
        // uniform_override 非空时用它作为新材质的参数。
        int32_t cloneMaterial(int32_t src_index,
                              const PBRMaterialUniformObject* uniform_override);

    private:
        RHI* m_rhi{nullptr};

        // 延迟销毁队列: 运行时追加图元重建缓冲时, 旧 buffer 可能仍被
        // 3 帧在飞的 command buffer 引用 (甚至正在录制), 不能立即 destroy。
        // 这里暂存, 下一帧开始 waitIdle() 后统一释放。
        std::vector<VmaBuffer> m_pending_buffer_destroys;

        // 延迟销毁的 descriptor set (同样可能被在飞的 command buffer 引用)。
        // flushPendingBufferDestroys() 时 waitIdle 后一起归还 pool。
        std::vector<vk::DescriptorSet> m_pending_descriptor_set_frees;

        // 延迟销毁的贴图 (image + view)。与 descriptor/buffer 同理。
        std::vector<Texture> m_pending_texture_destroys;

        // 待处理的几何重建请求 (由 UI 回调设置, 下一帧 tick 开头执行)
        bool m_pending_rebuild_request{false};
    };

}


