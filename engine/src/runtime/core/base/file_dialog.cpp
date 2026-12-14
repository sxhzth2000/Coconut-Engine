// 系统文件对话框实现
#include "file_dialog.h"

#if defined(_WIN32)

// WIN32_LEAN_AND_MEAN 避免与其它头冲突; NOMINMAX 防止 min/max 宏污染
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <commdlg.h>

#include <string>

namespace Coconut {

    namespace {

        // 把 UTF-8 转为宽字符 (Win32 W 版 API 需要)
        std::wstring utf8ToWide(const std::string& s) {
            if (s.empty()) {
                return std::wstring{};
            }
            const int len = ::MultiByteToWideChar(CP_UTF8, 0, s.c_str(),
                                                  static_cast<int>(s.size()), nullptr, 0);
            if (len <= 0) {
                return std::wstring{};
            }
            std::wstring w(static_cast<size_t>(len), L'\0');
            ::MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()),
                                  w.data(), len);
            return w;
        }

        // 宽字符转 UTF-8
        std::string wideToUtf8(const wchar_t* w) {
            if (!w || w[0] == L'\0') {
                return std::string{};
            }
            const int len = ::WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
            if (len <= 0) {
                return std::string{};
            }
            std::string s(static_cast<size_t>(len - 1), '\0');
            ::WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), len, nullptr, nullptr);
            return s;
        }

        // 公共的对话框构造与调用
        std::string runDialog(bool save, const char* title, const char* filter,
                              const char* default_ext) {
            wchar_t file_buffer[MAX_PATH] = {0};

            const std::wstring w_title =
                title ? utf8ToWide(title) : std::wstring(L"Select File");

            // filter 是 UTF-8 且内含 '\0' 分隔, 需要精确按字节转宽字符
            std::wstring w_filter;
            if (filter) {
                // 计算 filter 的总长度 (双 '\0' 结尾)
                size_t total = 0;
                while (true) {
                    const char* p = filter + total;
                    if (*p == '\0') {
                        // 可能是结尾, 再确认下一个
                        if (*(p + 1) == '\0') {
                            total += 1;  // 包含最终 '\0'
                            break;
                        }
                    }
                    ++total;
                }
                // 逐段转换 (每个 '\0' 分隔的片段独立转码)
                const char* p = filter;
                while (p < filter + total) {
                    const std::string seg(p);
                    w_filter += utf8ToWide(seg);
                    w_filter += L'\0';
                    p += seg.size() + 1;
                }
                w_filter += L'\0';
            } else {
                w_filter = L"All Files (*.*)\0*.*\0\0";
            }

            const std::wstring w_default_ext =
                default_ext ? utf8ToWide(default_ext) : std::wstring{};

            OPENFILENAMEW ofn{};
            ofn.lStructSize = sizeof(ofn);
            ofn.hwndOwner   = ::GetActiveWindow();
            ofn.lpstrFilter = w_filter.c_str();
            ofn.lpstrFile   = file_buffer;
            ofn.nMaxFile    = MAX_PATH;
            ofn.lpstrTitle  = w_title.c_str();
            ofn.lpstrDefExt = w_default_ext.empty() ? nullptr : w_default_ext.c_str();

            if (save) {
                ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
                if (!::GetSaveFileNameW(&ofn)) {
                    return std::string{};
                }
            } else {
                ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
                if (!::GetOpenFileNameW(&ofn)) {
                    return std::string{};
                }
            }

            return wideToUtf8(file_buffer);
        }

    }  // namespace

    std::string openFileDialog(const char* title, const char* filter,
                               const char* default_ext) {
        return runDialog(false, title, filter, default_ext);
    }

    std::string saveFileDialog(const char* title, const char* filter,
                               const char* default_ext) {
        return runDialog(true, title, filter, default_ext);
    }

}  // namespace Coconut

#else  // 非 Windows: 桩实现

namespace Coconut {
    std::string openFileDialog(const char*, const char*, const char*) {
        return std::string{};
    }
    std::string saveFileDialog(const char*, const char*, const char*) {
        return std::string{};
    }
}  // namespace Coconut

#endif
