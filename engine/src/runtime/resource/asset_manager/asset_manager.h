//
// ResourceManager: 资源系统
//
// 能力:
//   - 直接导入   : 用 tinygltf 直接解析 glTF/GLB 为 SceneData, 不生成中间缓存文件
//   - 状态记录   : 记录最近一次加载结果/耗时, 供 UI 面板展示
//   - 异步加载   : 后台线程加载, 主线程轮询状态
//   - 热重载     : 监听源文件 mtime, 变化后重新加载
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

#include "runtime/function/render/common/render_type.h"

namespace Coconut {

    enum class AssetLoadState : uint8_t {
        NotLoaded = 0,
        Loading,  // 异步加载中
        Ready,    // 可用
        Failed,   // 加载失败
    };

    struct AssetRecord {
        std::string source_path;  // 源文件 (.gltf/.glb)

        // 场景数据。异步加载时由后台线程写入, 主线程读取前需检查 state。
        std::shared_ptr<SceneData> scene;

        AssetLoadState state{AssetLoadState::NotLoaded};
        std::string    error;

        // 热重载: 上次加载时的源文件 mtime
        uint64_t source_mtime{0};

        // 引用计数 (统计用; 实际存活由 shared_ptr 决定)
        uint32_t ref_count{0};

        // 加载耗时 (毫秒)
        float load_time_ms{0.0f};
    };

    class ResourceManager {
    public:
        ResourceManager();
        ~ResourceManager();

        // ---------------------------------------------------------------------
        // 同步加载: 从源文件 (glTF/GLB) 直接解析。
        // 多次调用同一路径返回同一实例 (内存缓存)。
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
        // 热重载: 检查已加载资源的源文件 mtime, 变化则重新加载并替换。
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

        uint32_t totalLoads() const { return m_total_loads.load(); }

        // 资源根目录 (为空时用默认 engine/assert)
        void        setAssetRoot(const std::string& root) { m_asset_root = root; }
        const std::string& assetRoot() const { return m_asset_root; }

    private:
        // 实际加载 (可在后台线程运行)
        std::shared_ptr<SceneData> loadInternal(const std::string& source_path,
                                                std::string& out_error,
                                                float& out_time_ms);

        uint64_t fileMtime(const std::string& path) const;
        std::string resolvePath(const std::string& path) const;

    private:
        mutable std::mutex m_mutex;

        std::unordered_map<std::string, AssetRecord> m_records;

        struct AsyncTask {
            std::string                             source_path;
            std::future<std::shared_ptr<SceneData>> future;
            std::string                             error;
            float                                   time_ms{0.0f};
        };
        std::vector<std::shared_ptr<AsyncTask>> m_async_tasks;

        std::atomic<uint32_t> m_total_loads{0};

        std::string m_asset_root;
    };

}  // namespace Coconut
