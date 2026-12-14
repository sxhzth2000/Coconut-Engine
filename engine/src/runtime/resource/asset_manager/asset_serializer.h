//
// AssetSerializer: .casset 二进制读写
//
// 写入:
//   SceneData (CPU 端) -> .casset
// 读取:
//   .casset -> SceneData (CPU 端, 可直接上传 GPU)
//
// 读取路径不做任何解析/解码, 所以比 glTF 快一个数量级。
//

#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "runtime/function/render/render_type.h"
#include "runtime/resource/asset_manager/asset_format.h"

namespace Coconut {

    class AssetSerializer {
    public:
        // ---------------------------------------------------------------------
        // 写入: 把 SceneData 序列化为 .casset
        //   source_path : 原始源文件路径 (记录在 metadata 里, 用于热重载定位)
        //   source_hash : 源文件内容哈希 (热重载比对)
        // 返回 true 表示成功。
        // ---------------------------------------------------------------------
        static bool write(const SceneData& scene,
                          const std::string& output_path,
                          const std::string& source_path,
                          uint64_t source_hash);

        // ---------------------------------------------------------------------
        // 读取: 从 .casset 反序列化为 SceneData
        // 失败时 out_error 带原因, 返回 false。
        // ---------------------------------------------------------------------
        static bool read(const std::string& asset_path,
                         SceneData& out_scene,
                         std::string* out_error = nullptr);

        // 只读头部 (检查版本/魔数), 不加载全部数据。用于快速判断文件是否有效。
        static bool probe(const std::string& asset_path,
                          AssetHeader& out_header,
                          std::string* out_error = nullptr);

        // 计算文件内容哈希 (FNV-1a 64), 用于热重载比对
        static uint64_t hashFile(const std::string& path);

    private:
        // ---- 写入辅助 ----
        struct WriteBuffer {
            std::vector<uint8_t> data;

            template <typename T>
            void put(const T& value) {
                const uint8_t* ptr = reinterpret_cast<const uint8_t*>(&value);
                data.insert(data.end(), ptr, ptr + sizeof(T));
            }

            void putBytes(const void* ptr, size_t size) {
                const uint8_t* p = static_cast<const uint8_t*>(ptr);
                data.insert(data.end(), p, p + size);
            }

            void putString(const std::string& str) {
                put(static_cast<uint32_t>(str.size()));
                putBytes(str.data(), str.size());
            }

            void alignTo(size_t alignment) {
                while (data.size() % alignment != 0) {
                    data.push_back(0);
                }
            }

            size_t size() const { return data.size(); }
        };

        // ---- 读取辅助 ----
        struct ReadBuffer {
            const uint8_t* data{nullptr};
            size_t         size{0};
            size_t         cursor{0};
            bool           failed{false};

            bool canRead(size_t bytes) const { return !failed && cursor + bytes <= size; }

            template <typename T>
            bool get(T& out) {
                if (!canRead(sizeof(T))) {
                    failed = true;
                    return false;
                }
                std::memcpy(&out, data + cursor, sizeof(T));
                cursor += sizeof(T);
                return true;
            }

            bool getBytes(void* out, size_t bytes) {
                if (!canRead(bytes)) {
                    failed = true;
                    return false;
                }
                std::memcpy(out, data + cursor, bytes);
                cursor += bytes;
                return true;
            }

            bool skip(size_t bytes) {
                if (!canRead(bytes)) {
                    failed = true;
                    return false;
                }
                cursor += bytes;
                return true;
            }

            bool getString(std::string& out) {
                uint32_t length = 0;
                if (!get(length)) {
                    return false;
                }
                if (!canRead(length)) {
                    failed = true;
                    return false;
                }
                out.assign(reinterpret_cast<const char*>(data + cursor), length);
                cursor += length;
                return true;
            }

            void seek(size_t offset) {
                if (offset > size) {
                    failed = true;
                    return;
                }
                cursor = offset;
            }
        };

        static void writeVertices(WriteBuffer& out, const SceneData& scene);
        static void writeIndices(WriteBuffer& out, const SceneData& scene);
        static void writeSubMeshes(WriteBuffer& out, const SceneData& scene);
        static void writeMaterials(WriteBuffer& out, const SceneData& scene);
        static void writeTextures(WriteBuffer& out, const SceneData& scene);
        static void writeNodes(WriteBuffer& out, const SceneData& scene);
        static void writeAnimations(WriteBuffer& out, const SceneData& scene);
        static void writeSkeletons(WriteBuffer& out, const SceneData& scene);
    };

}  // namespace Coconut

