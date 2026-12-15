//
// ResourceManager 实现
//

#include "asset_manager.h"

#include <chrono>
#include <filesystem>

#include "runtime/core/base/asset_path.h"
#include "runtime/core/base/macro.h"
#include "runtime/resource/asset_manager/gltf_importer.h"

namespace Coconut {

    ResourceManager::ResourceManager() = default;

    ResourceManager::~ResourceManager() {
        // 等待所有异步任务结束, 避免线程在对象销毁后写成员
        for (auto& task : m_async_tasks) {
            if (task && task->future.valid()) {
                task->future.wait();
            }
        }
        m_async_tasks.clear();
    }

    std::string ResourceManager::resolvePath(const std::string& path) const {
        std::filesystem::path p(path);

        // 已经是绝对路径, 直接返回
        if (p.is_absolute()) {
            return p.string();
        }

        // 相对路径: 交给项目既有的 asset 解析逻辑
        return resolveAssetPath(path);
    }

    uint64_t ResourceManager::fileMtime(const std::string& path) const {
        std::error_code ec;
        const auto      time = std::filesystem::last_write_time(path, ec);
        if (ec) {
            return 0;
        }
        return static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::seconds>(time.time_since_epoch()).count());
    }

    std::shared_ptr<SceneData> ResourceManager::loadInternal(const std::string& source_path,
                                                          std::string& out_error,
                                                          float& out_time_ms) {
        const auto        start           = std::chrono::steady_clock::now();
        const std::string resolved_source = resolvePath(source_path);

        auto        scene = std::make_shared<SceneData>();
        std::string import_error;
        if (!GltfImporter::import(resolved_source, *scene, &import_error)) {
            out_error = import_error;
            return nullptr;
        }

        out_time_ms = std::chrono::duration<float, std::milli>(
                          std::chrono::steady_clock::now() - start)
                          .count();

        return scene;
    }

    std::shared_ptr<SceneData> ResourceManager::loadSync(const std::string& source_path,
                                                      std::string* out_error) {
        // 每次都直接从源文件加载 glTF/GLB, 不复用内存缓存。
        std::string error;
        float       time_ms = 0.0f;

        auto scene = loadInternal(source_path, error, time_ms);

        ++m_total_loads;

        // 记录最近一次加载结果, 供 UI 面板/热重载状态查询。
        {
            std::lock_guard<std::mutex> lock(m_mutex);

            AssetRecord& record = m_records[source_path];
            record.source_path  = source_path;
            record.load_time_ms = time_ms;
            record.source_mtime = fileMtime(resolvePath(source_path));

            if (scene) {
                record.scene     = scene;
                record.state     = AssetLoadState::Ready;
                record.error.clear();
                record.ref_count = 1;
            } else {
                record.scene     = nullptr;
                record.state     = AssetLoadState::Failed;
                record.error     = error;
                record.ref_count = 0;
            }
        }

        if (!scene && out_error) {
            *out_error = error;
        }

        LOG_INFO("ResourceManager: loaded '{}' in {:.2f} ms", source_path, time_ms);

        return scene;
    }

    void ResourceManager::loadAsync(const std::string& source_path) {
        // 已在缓存或正在加载 -> 不重复提交
        {
            std::lock_guard<std::mutex> lock(m_mutex);

            auto it = m_records.find(source_path);
            if (it != m_records.end()) {
                if (it->second.state == AssetLoadState::Ready ||
                    it->second.state == AssetLoadState::Loading) {
                    return;
                }
            }

            m_records[source_path].source_path = source_path;
            m_records[source_path].state       = AssetLoadState::Loading;
        }

        auto task = std::make_shared<AsyncTask>();
        task->source_path = source_path;

        // 用 shared_ptr 捕获 this 有风险 (ResourceManager 可能先销毁),
        // 但析构函数会 wait() 所有 future, 保证不越过对象生命周期。
        task->future = std::async(std::launch::async, [this, source_path, task]() {
            std::string error;
            float       time_ms = 0.0f;

            auto scene = loadInternal(source_path, error, time_ms);

            task->error   = error;
            task->time_ms = time_ms;

            return scene;
        });

        std::lock_guard<std::mutex> lock(m_mutex);
        m_async_tasks.push_back(task);

        LOG_INFO("ResourceManager: async load queued '{}'", source_path);
    }

    void ResourceManager::pollAsyncLoads() {
        std::vector<std::shared_ptr<AsyncTask>> finished;

        // 1. 收集已完成的任务
        {
            std::lock_guard<std::mutex> lock(m_mutex);

            auto it = m_async_tasks.begin();
            while (it != m_async_tasks.end()) {
                auto& task = *it;

                if (task->future.valid() &&
                    task->future.wait_for(std::chrono::seconds(0)) ==
                        std::future_status::ready) {
                    finished.push_back(task);
                    it = m_async_tasks.erase(it);
                } else {
                    ++it;
                }
            }
        }

        // 2. 处理结果 (在锁外, 避免 future.get() 阻塞其他线程)
        for (auto& task : finished) {
            auto scene = task->future.get();

            std::lock_guard<std::mutex> lock(m_mutex);

            AssetRecord& record = m_records[task->source_path];
            record.load_time_ms = task->time_ms;
            record.source_mtime = fileMtime(resolvePath(task->source_path));

            if (scene) {
                record.scene = scene;
                record.state = AssetLoadState::Ready;
                record.error.clear();
            } else {
                record.scene = nullptr;
                record.state = AssetLoadState::Failed;
                record.error = task->error;
            }

            LOG_INFO("ResourceManager: async load finished '{}' in {:.2f} ms", task->source_path,
                     task->time_ms);
        }
    }

    bool ResourceManager::reload(const std::string& source_path) {
        LOG_INFO("ResourceManager: reloading '{}'", source_path);

        // 直接从源文件重新解析并替换缓存
        const std::string resolved_source = resolvePath(source_path);
        std::string       error;
        float             time_ms = 0.0f;

        auto scene = loadInternal(source_path, error, time_ms);

        std::lock_guard<std::mutex> lock(m_mutex);

        AssetRecord& record = m_records[source_path];
        record.load_time_ms = time_ms;
        record.source_mtime = fileMtime(resolved_source);

        if (scene) {
            record.scene = scene;
            record.state = AssetLoadState::Ready;
            record.error.clear();
            return true;
        }

        record.state = AssetLoadState::Failed;
        record.error = error;
        return false;
    }

    std::vector<std::string> ResourceManager::checkHotReload() {
        std::vector<std::string> reloaded;

        // 1. 找出源文件已变的资源
        std::vector<std::string> changed;
        {
            std::lock_guard<std::mutex> lock(m_mutex);

            for (const auto& [path, record] : m_records) {
                if (record.state != AssetLoadState::Ready) {
                    continue;
                }

                const uint64_t current_mtime = fileMtime(resolvePath(path));
                if (current_mtime != 0 && current_mtime > record.source_mtime) {
                    changed.push_back(path);
                }
            }
        }

        // 2. 逐个重载 (锁外执行, 避免长时间持锁)
        for (const std::string& path : changed) {
            if (reload(path)) {
                reloaded.push_back(path);
                LOG_INFO("ResourceManager: hot-reloaded '{}'", path);
            } else {
                LOG_ERROR("ResourceManager: hot-reload failed '{}'", path);
            }
        }

        return reloaded;
    }

    AssetLoadState ResourceManager::getState(const std::string& source_path) const {
        std::lock_guard<std::mutex> lock(m_mutex);

        auto it = m_records.find(source_path);
        if (it == m_records.end()) {
            return AssetLoadState::NotLoaded;
        }
        return it->second.state;
    }

    const AssetRecord* ResourceManager::getRecord(const std::string& source_path) const {
        std::lock_guard<std::mutex> lock(m_mutex);

        auto it = m_records.find(source_path);
        if (it == m_records.end()) {
            return nullptr;
        }
        return &it->second;
    }

    std::vector<const AssetRecord*> ResourceManager::getAllRecords() const {
        std::lock_guard<std::mutex> lock(m_mutex);

        std::vector<const AssetRecord*> records;
        records.reserve(m_records.size());
        for (const auto& [path, record] : m_records) {
            records.push_back(&record);
        }
        return records;
    }

}  // namespace Coconut
