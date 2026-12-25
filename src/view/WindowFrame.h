#pragma once
#include <windows.h>

#include <string>

// 標準のタイトルバーを消し、画面側(HTML)のヘッダーを代わりに使うための処理
namespace dropa::frame {

void apply(HWND window);
LRESULT calcClientArea(HWND window, WPARAM wParam, LPARAM lParam);  // WM_NCCALCSIZE 用

// "window <操作>" の命令なら実行して true を返す
bool runCommand(HWND window, const std::string& command);

}  // namespace dropa::frame
