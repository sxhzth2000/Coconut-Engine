
#include <runtime/engine.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

    int runEngine() {

        // 栈对象: 析构函数负责 shutdown, 异常路径也能正确释放 GPU 资源。
        // (原实现用 new 且从不 delete, 依赖进程退出来回收, 无法验证清理逻辑)
        Coconut::CoconutEngine engine;

        engine.init();
        engine.run();

        return 0;
    }

}  // namespace

#if defined(_WIN32) && defined(COCONUT_GUI_APP)
// Release 使用 GUI 子系统 (/SUBSYSTEM:WINDOWS), 入口点是 WinMain
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return runEngine();
}
#else
int main() {
    return runEngine();
}
#endif
