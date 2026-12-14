//
// ResourceManager 实现
//

#include "asset_manager.h"

#include <chrono>
#include <filesystem>

#include "runtime/core/base/asset_path.h"
#include "runtime/core/base/macro.h"
#include "runtime/resource/asset_manager/asset_serializer.h"
#include "runtime/resource/asset_manager/gltf_importer.h"

namespace Coconut {

    namespace {
        // 单个资源的加载结果 (异步任务返回)
        struct LoadResult {
            std::shared_ptr<SceneData> scene;
            std::string                error;
            bool                       from_binary{false};
            float                      time_ms{0.0f};
        };
    }  // namespace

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

    std::string ResourceManager::deriveAssetPath(const std::string& source_path) {
        std::filesystem::path p(source_path);
        p.replace_extension(".casset");
        return p.string();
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

    bool ResourceManager::needsReimport(const std::string& source_path,
                                     const std::string& asset_path) const {
        std::error_code ec;

        // .casset 不存在 -> 需要导入
        if (!std::filesystem::exists(asset_path, ec)) {
            return true;
        }

        // 源文件比 .casset 新 -> 需要重新导入
        const auto source_time = std::filesystem::last_write_time(source_path, ec);
        if (ec) {
            return false;
        }
        const auto asset_time = std::filesystem::last_write_time(asset_path, ec);
        if (ec) {
            return true;
        }

        if (source_time > asset_time) {
            return true;
        }

        // 版本校验: 旧版本或损坏的 .casset 需要重建
        AssetHeader header{};
        std::string error;
        if (!AssetSerializer::probe(asset_path, header, &error)) {
            LOG_INFO("existing .casset invalid ({}), will reimport: {}", error, asset_path);
            return true;
        }

        return false;
    }

    bool ResourceManager::importAsset(const std::string& source_path,
                                   const std::string& asset_path,
                                   bool force) {
        const std::string resolved_source = resolvePath(source_path);
        const std::string resolved_asset =
            asset_path.empty() ? deriveAssetPath(resolved_source) : resolvePath(asset_path);

        if (!force && !needsReimport(resolved_source, resolved_asset)) {
            LOG_INFO("importAsset: '{}' is up to date, skip", resolved_asset);
            return true;
        }

        // 1. 解析源文件
        SceneData   scene;
        std::string error;
        if (!GltfImporter::import(resolved_source, scene, &error)) {
            LOG_ERROR("importAsset: failed to import '{}': {}", source_path, error);
            return false;
        }

        // 2. 计算源文件哈希 (热重载比对)
        const uint64_t source_hash = AssetSerializer::hashFile(resolved_source);

        // 3. 写二进制
        if (!AssetSerializer::write(scene, resolved_asset, resolved_source, source_hash)) {
            LOG_ERROR("importAsset: failed to write '{}'", resolved_asset);
            return false;
        }

        LOG_INFO("importAsset: '{}' -> '{}' ({} meshes, {} materials, {} textures, "
                 "{} animations, {} skins)",
                 source_path, resolved_asset, scene.meshes.size(), scene.materials.size(),
                 scene.textures.size(), scene.animations.size(), scene.skins.size());

        return true;
    }

    std::shared_ptr<SceneData> ResourceManager::loadInternal(const std::string& source_path,
                                                          std::string& out_error,
                                                          bool& out_from_binary,
                                                          float& out_time_ms) {
        const auto  start = std::chrono::steady_clock::now();
        const std::string resolved_source = resolvePath(source_path);
        const std::string asset_path      = deriveAssetPath(resolved_source);

        // 1. 优先尝试二进制
        std::shared_ptr<SceneData> scene;

        if (!needsReimport(resolved_source, asset_path)) {
            auto loaded = std::make_shared<SceneData>();
            std::string read_error;

            if (AssetSerializer::read(asset_path, *loaded, &read_error)) {
                scene           = loaded;
                out_from_binary = true;
                LOG_INFO("loadInternal: '{}' from .casset ({} ms so far)", source_path,
                         std::chrono::duration<float, std::milli>(
                             std::chrono::steady_clock::now() - start)
                             .count());
            } else {
                LOG_WARN("loadInternal: .casset read failed ({}), falling back to source: {}",
                         read_error, asset_path);
            }
        }

        // 2. 回退: 从源文件导入
        if (!scene) {
            auto imported = std::make_shared<SceneData>();
            std::string import_error;

            if (!GltfImporter::import(resolved_source, *imported, &import_error)) {
                out_error = import_error;
                return nullptr;
            }

            scene           = imported;
            out_from_binary = false;

            // 顺手生成 .casset, 下次就能走快路径
            const uint64_t source_hash = AssetSerializer::hashFile(resolved_source);
            if (AssetSerializer::write(*scene, asset_path, resolved_source, source_hash)) {
                LOG_INFO("loadInternal: generated '{}' for next load", asset_path);
            }
        }

        out_time_ms = std::chrono::duration<float, std::milli>(
                          std::chrono::steady_clock::now() - start)
                          .count();

        return scene;
    }

    std::shared_ptr<SceneData> ResourceManager::loadSync(const std::string& source_path,
                                                      std::string* out_error) {
        // 1. 缓存命中
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            auto it = m_records.find(source_path);
            if (it != m_records.end() && it->second.state == AssetLoadState::Ready &&
                it->second.scene) {
                ++m_cache_hits;
                ++it->second.ref_count;
                return it->second.scene;
            }
        }

        // 2. 实际加载 (不持锁, 避免阻塞其他资源)
        std::string error;
        bool        from_binary = false;
        float       time_ms     = 0.0f;

        auto scene = loadInternal(source_path, error, from_binary, time_ms);

        ++m_total_loads;

        // 3. 写入缓存
        {
            std::lock_guard<std::mutex> lock(m_mutex);

            AssetRecord& record = m_records[source_path];
            record.source_path      = source_path;
            record.asset_path       = deriveAssetPath(resolvePath(source_path));
            record.loaded_from_binary = from_binary;
            record.load_time_ms     = time_ms;
            record.source_mtime     = fileMtime(resolvePath(source_path));
            record.source_hash      = AssetSerializer::hashFile(resolvePath(source_path));

            if (scene) {
                record.scene = scene;
                record.state = AssetLoadState::Ready;
                record.error.clear();
                ++record.ref_count;
            } else {
                record.scene = nullptr;
                record.state = AssetLoadState::Failed;
                record.error = error;
            }
        }

        if (!scene && out_error) {
            *out_error = error;
        }

        LOG_INFO("ResourceManager: loaded '{}' in {:.2f} ms (from {})", source_path, time_ms,
                 from_binary ? "casset" : "source");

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
            bool        from_binary = false;
            float       time_ms     = 0.0f;

            auto scene = loadInternal(source_path, error, from_binary, time_ms);

            task->error       = error;
            task->from_binary = from_binary;
            task->time_ms     = time_ms;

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
            record.asset_path       = deriveAssetPath(resolvePath(task->source_path));
            record.loaded_from_binary = task->from_binary;
            record.load_time_ms     = task->time_ms;
            record.source_mtime     = fileMtime(resolvePath(task->source_path));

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

        // 强制重新导入 (源文件可能已改)
        const std::string resolved_source = resolvePath(source_path);
        if (!importAsset(resolved_source, {}, true)) {
            return false;
        }

        // 重新加载并替换缓存
        std::string error;
        bool        from_binary = false;
        float       time_ms     = 0.0f;

        auto scene = loadInternal(source_path, error, from_binary, time_ms);

        std::lock_guard<std::mutex> lock(m_mutex);

        AssetRecord& record = m_records[source_path];
        record.loaded_from_binary = from_binary;
        record.load_time_ms       = time_ms;
        record.source_mtime       = fileMtime(resolved_source);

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



