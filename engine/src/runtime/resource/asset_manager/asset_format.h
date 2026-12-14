//
// .casset 二进制资源格式
//
// 设计目标:
//   1. 一次解析、多次加载 —— glTF 解析 + 贴图解码是主要启动开销,
//      预编译后可直接 mmap/顺序读入并一次性 memcpy 到内存。
//   2. 与外部格式解耦 —— 保留 .gltf/.glb 作为源文件, .casset 是派生产物;
//      源文件更新后可重新导入, .casset 可随时删除重建。
//   3. 自描述 —— 头部带 magic / 版本 / 内容哈希, 损坏或版本不符时拒绝加载。
//
// 布局 (小端):
//
//   AssetHeader (64 字节)
//   ├── magic[8]      "COCOASSET"
//   ├── version       uint32
//   ├── flags         uint32   (保留)
//   ├── source_hash   uint64   (源文件内容哈希, 用于热重载比对)
//   ├── section_count uint32
//   ├── section_table_offset uint32
//   └── reserved[32]
//
//   SectionTable (每项 24 字节, 共 section_count 项)
//   ├── type    uint32
//   ├── offset  uint64   从文件头开始的绝对偏移
//   ├── size    uint64
//   └── count   uint32   该段的元素个数
//
//   每个 Section 的数据区按类型自描述, 见 AssetSectionType。
//
// 字符串统一用 [uint32 length][bytes, 不含 \0] 编码。
//

#pragma once

#include <cstdint>

namespace Coconut {

    // 文件魔数: "COCOAST" 恰好 8 字节 (不含 \0)
    constexpr char k_asset_magic[8] = {'C', 'O', 'C', 'O', 'A', 'S', 'S', 'T'};

    // 版本号。结构体布局变更时必须 +1, 旧文件会被拒绝加载。
    constexpr uint32_t k_asset_version = 1;

    struct AssetHeader {
        char     magic[8]{};
        uint32_t version{0};
        uint32_t flags{0};
        // 源文件内容哈希 (FNV-1a 64), 热重载时比对
        uint64_t source_hash{0};
        uint32_t section_count{0};
        uint32_t section_table_offset{0};
        uint32_t reserved[8]{};
    };

    static_assert(sizeof(AssetHeader) == 64, "AssetHeader must be 64 bytes");

    // 段类型
    enum class AssetSectionType : uint32_t {
        // 元信息: 版本字符串、导入时间等
        Metadata = 0,
        // 顶点: 3 个流 (position / normal+tangent / uv), 见 AssetVertexLayout
        Vertices = 1,
        // 索引: uint32_t 数组
        Indices = 2,
        // 子网格
        SubMeshes = 3,
        // 材质
        Materials = 4,
        // 贴图 (RGBA8 像素, 已解码)
        Textures = 5,
        // 节点层级
        Nodes = 6,
        // 动画轨道
        Animations = 7,
        // 骨骼
        Skeletons = 8,

        Count
    };

    struct AssetSectionEntry {
        uint32_t type{0};
        uint32_t _padding{0};
        uint64_t offset{0};
        uint64_t size{0};
        uint32_t count{0};
        uint32_t _padding2{0};
    };

    static_assert(sizeof(AssetSectionEntry) == 32, "AssetSectionEntry must be 32 bytes");

    struct AssetSectionTable {
        AssetSectionEntry entries[static_cast<uint32_t>(AssetSectionType::Count)]{};
    };

    // -------------------------------------------------------------------------
    // 顶点布局 (与 pass/render_mehs.h 的 GPU 布局一致)
    //
    // 保存时就按 GPU 需要的 3 个流拆好, 加载后可以直接 memcpy 到 VkBuffer,
    // 不需要再逐顶点转换。
    // -------------------------------------------------------------------------
    struct AssetVertexLayout {
        // 每顶点 16 字节 (vec4)
        uint32_t position_stride{16};
        uint32_t normal_tangent_stride{32};  // 2 × vec4
        uint32_t uv_stride{16};              // vec4
        uint32_t index_stride{4};            // uint32

        uint32_t vertex_count{0};
        uint32_t index_count{0};
    };

    // -------------------------------------------------------------------------
    // 段内数据结构 (POD, 直接 binary dump)
    // -------------------------------------------------------------------------

    // 文件头之后紧跟的元信息段
    struct AssetMetadata {
        uint32_t format_version{0};
        uint32_t import_flags{0};
        // 原始源文件路径 (相对于 asset root)
        char     source_path[256]{};
        char     generator[64]{};
    };

    struct AssetSubMeshRecord {
        uint32_t index_start{0};
        uint32_t index_count{0};
        int32_t  material_index{-1};
        uint32_t _padding{0};
        // 节点世界矩阵 (列主序 16 float)
        float    model_matrix[16]{};
    };

    struct AssetMaterialRecord {
        float    base_color_factor[4]{};
        float    emissive_factor[3]{};
        float    metallic_factor{1.0f};
        float    roughness_factor{1.0f};
        float    normal_scale{1.0f};
        float    occlusion_strength{1.0f};
        float    alpha_cutoff{0.5f};
        uint32_t alpha_mode{0};
        uint32_t double_sided{0};
        uint32_t base_color_texture_has_alpha{0};
        // 贴图索引 (-1 = 无)
        int32_t  base_color_texture{-1};
        int32_t  metallic_roughness_texture{-1};
        int32_t  normal_texture{-1};
        int32_t  occlusion_texture{-1};
        int32_t  emissive_texture{-1};
        float    _padding[2]{};
    };

    struct AssetTextureRecord {
        uint32_t width{0};
        uint32_t height{0};
        uint32_t channels{4};
        uint32_t is_srgb{0};
        uint32_t has_alpha{0};
        uint32_t data_size{0};  // width*height*4
        uint32_t _padding[2]{};
    };

    struct AssetNodeRecord {
        int32_t  mesh_index{-1};
        int32_t  skin_index{-1};
        int32_t  parent{-1};
        uint32_t child_count{0};
        uint32_t child_offset{0};  // 指向子节点索引数组
        uint32_t _padding{0};
        float    local_transform[16]{};
    };

    struct AssetAnimationChannelRecord {
        int32_t  target_node{-1};
        uint32_t path{0};
        uint32_t keyframe_count{0};
        uint32_t value_dimension{0};
        uint64_t times_offset{0};   // 相对于动画段起始
        uint64_t values_offset{0};
    };

    struct AssetAnimationClipRecord {
        float    duration{0.0f};
        uint32_t channel_count{0};
        uint32_t channel_offset{0};
        uint32_t name_length{0};
        uint32_t _padding{0};
        // 名称紧跟在记录之后 (name_length 字节)
    };

    struct AssetSkeletonJointRecord {
        int32_t node_index{-1};
        int32_t parent_joint{-1};
        float   inverse_bind_matrix[16]{};
    };

    struct AssetSkeletonRecord {
        uint32_t joint_count{0};
        uint32_t joint_offset{0};
        uint32_t name_length{0};
        uint32_t _padding{0};
    };

}  // namespace Coconut
