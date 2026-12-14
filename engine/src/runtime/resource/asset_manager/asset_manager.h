//
// ResourceManager: 资源系统
//
// 能力:
//   - 引用计数   : std::shared_ptr 自动管理生命周期
//   - 缓存       : 同一路径只加载一次, 多个使用者共享同一实例
//   - 异步加载   : 后台线程加载, 主线程轮询状态
//   - 热重载     : 监听源文件 mtime, 变化后重新导入并替换
//   - 二进制导入 : glTF -> .casset (外部格式保留为源文件)
//
// 路径约定:
//   源文件  : engine/assert/xxx.gltf
//   编译产物: engine/assert/xxx.casset   (与源文件同目录, 换后缀)
//

#pragma once

#include <atomic>
#include <cstdint>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "runtime/function/render/render_type.h"

namespace Coconut {

    enum class AssetLoadState : uint8_t {
        NotLoaded = 0,
        Loading,  // 异步加载中
        Ready,    // 可用
        Failed,   // 加载失败
    };

    struct AssetRecord {
        std::string source_path;  // 源文件 (.gltf/.glb)
        std::string asset_path;   // 编译产物 (.casset)

        // 场景数据。异步加载时由后台线程写入, 主线程读取前需检查 state。
        std::shared_ptr<SceneData> scene;

        AssetLoadState state{AssetLoadState::NotLoaded};
        std::string    error;

        // 热重载: 上次加载时的源文件 mtime 与内容哈希
        uint64_t source_mtime{0};
        uint64_t source_hash{0};

        // 引用计数 (统计用; 实际存活由 shared_ptr 决定)
        uint32_t ref_count{0};

        // true = 从 .casset 加载, false = 从源文件导入
        bool loaded_from_binary{false};

        // 加载耗时 (毫秒), 用于对比二进制 vs 源文件导入
        float load_time_ms{0.0f};
    };

    class ResourceManager {
    public:
        ResourceManager();
        ~ResourceManager();

        // ---------------------------------------------------------------------
        // 导入: glTF -> .casset
        //   asset_path 为空时自动推导 (同名 .casset)
        //   force = true 时强制重新导入
        // ---------------------------------------------------------------------
        bool importAsset(const std::string& source_path,
                         const std::string& asset_path = {},
                         bool force = false);

        // ---------------------------------------------------------------------
        // 同步加载: 优先读 .casset; 不存在或过期时回退到导入源文件。
        // 多次调用同一路径返回同一实例 (缓存)。
        // ---------------------------------------------------------------------
        std::shared_ptr<SceneData> loadSync(const std::string& source_path,
                                            std::string* out_error = nullptr);

        // ---------------------------------------------------------------------
        // 异步加载: 立即返回, state 变为 Loading。
        // 主线程每帧调用 pollAsyncLoads() 推进完成状态。
        // ---------------------------------------------------------------------
        void loadAsync(const std::string& source_path);

        // 主线程每帧调用: 处理已完成的异步任务
        void pollAsyncLoads();

        // ---------------------------------------------------------------------
        // 热重载: 检查已加载资源的源文件 mtime, 变化则重新导入并替换。
        // 返回被重载的资源路径。
        // ---------------------------------------------------------------------
        std::vector<std::string> checkHotReload();

        // 强制重载单个资源
        bool reload(const std::string& source_path);

        // ---------------------------------------------------------------------
        // 查询
        // ---------------------------------------------------------------------
        AssetLoadState     getState(const std::string& source_path) const;
        const AssetRecord* getRecord(const std::string& source_path) const;
        std::vector<const AssetRecord*> getAllRecords() const;

        uint32_t cacheHits() const { return m_cache_hits.load(); }
        uint32_t totalLoads() const { return m_total_loads.load(); }

        // 从源路径推导 .casset 路径
        static std::string deriveAssetPath(const std::string& source_path);

        // 资源根目录 (为空时用默认 engine/assert)
        void        setAssetRoot(const std::string& root) { m_asset_root = root; }
        const std::string& assetRoot() const { return m_asset_root; }

    private:
        // 实际加载 (可在后台线程运行)
        std::shared_ptr<SceneData> loadInternal(const std::string& source_path,
                                                std::string& out_error,
                                                bool& out_from_binary,
                                                float& out_time_ms);

        bool     needsReimport(const std::string& source_path,
                               const std::string& asset_path) const;
        uint64_t fileMtime(const std::string& path) const;
        std::string resolvePath(const std::string& path) const;

    private:
        mutable std::mutex m_mutex;

        std::unordered_map<std::string, AssetRecord> m_records;

        struct AsyncTask {
            std::string                             source_path;
            std::future<std::shared_ptr<SceneData>> future;
            std::string                             error;
            bool                                    from_binary{false};
            float                                   time_ms{0.0f};
        };
        std::vector<std::shared_ptr<AsyncTask>> m_async_tasks;

        std::atomic<uint32_t> m_cache_hits{0};
        std::atomic<uint32_t> m_total_loads{0};

        std::string m_asset_root;
    };

}  // namespace Coconut

