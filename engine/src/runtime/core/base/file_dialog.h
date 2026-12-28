// 系统文件对话框封装 (用于"打开文件"按钮)
//
// ImGui 核心库不含文件对话框 (刻意保持精简)。这里直接调用系统原生对话框:
//   - Windows: comdlg32 的 GetOpenFileNameW / GetSaveFileNameW
//   - 其它平台: 返回空 (可用 ImGuiFileDialog 等替代)
//
// 零第三方依赖; comdlg32.lib 已在默认链接库中。
#pragma once

#include <string>
#include <vector>

namespace Coconut {

    // 打开文件对话框。
    //   title       : 对话框标题
    //   filter      : 过滤器, 形如 "模型文件\0*.gltf;*.glb\0所有文件\0*.*\0"
    //                 (注意: 用 '\0' 分隔, 结尾再一个 '\0'; 传 nullptr 用默认)
    //   default_ext : 默认扩展名 (可空)
    // 返回选中路径; 用户取消返回空字符串。
    std::string openFileDialog(const char* title,
                               const char* filter = nullptr,
                               const char* default_ext = nullptr);

    // 保存文件对话框 (同理)
    std::string saveFileDialog(const char* title,
                               const char* filter = nullptr,
                               const char* default_ext = nullptr);

    // 常用过滤器 (已处理好 \0 分隔与结尾)
    namespace FileFilters {
        // 模型: gltf / glb
        inline const char* Model() {
            return "3D Models (*.gltf;*.glb)\0*.gltf;*.glb\0"
                   "glTF (*.gltf)\0*.gltf\0"
                   "glTF Binary (*.glb)\0*.glb\0"
                   "All Files (*.*)\0*.*\0\0";
        }
        // 图片: png / jpg / exr / hdr
        inline const char* Image() {
            return "Images (*.png;*.jpg;*.jpeg;*.tga;*.bmp)\0*.png;*.jpg;*.jpeg;*.tga;*.bmp\0"
                   "HDR / EXR (*.exr;*.hdr)\0*.exr;*.hdr\0"
                   "All Files (*.*)\0*.*\0\0";
        }
        // 任意图片 (含 HDR)
        inline const char* ImageOrHdr() {
            return "All Images (*.png;*.jpg;*.jpeg;*.tga;*.bmp;*.exr;*.hdr)\0"
                   "*.png;*.jpg;*.jpeg;*.tga;*.bmp;*.exr;*.hdr\0"
                   "All Files (*.*)\0*.*\0\0";
        }
        // 场景: cscene
        inline const char* Scene() {
            return "Coconut Scene (*.cscene)\0*.cscene\0"
                   "All Files (*.*)\0*.*\0\0";
        }
        // Lua 脚本
        inline const char* Lua() {
            return "Lua Scripts (*.lua)\0*.lua\0"
                   "All Files (*.*)\0*.*\0\0";
        }
    }  // namespace FileFilters

}  // namespace Coconut
