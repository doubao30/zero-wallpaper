#pragma once

#include <windows.h>
#include "updater.h"

namespace zw {

// 打开更新提示窗口（非阻塞模态），下载完成后启动安装程序并通知主窗口退出。
void showUpdateDialog(HWND owner, const UpdateInfo& info);

} // namespace zw
