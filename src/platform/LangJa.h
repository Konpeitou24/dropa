#pragma once

// 画面(HTML)を出せない場面で使う、Windows 側の文言。画面の文言は ui/lang.ja.js にある。
namespace dropa::lang {

constexpr const wchar_t* kAppName = L"Dropa";
constexpr const wchar_t* kConfirmDiscard = L"保存できませんでした。変更を捨てて閉じますか？";
constexpr const wchar_t* kWebViewMissing = L"WebView2 ランタイムが見つかりません。";
constexpr const wchar_t* kWebViewStartFailed = L"WebView2 を開始できませんでした。";
constexpr const wchar_t* kWebViewCreateFailed = L"画面を作成できませんでした。";
constexpr const wchar_t* kWebViewOutdated = L"WebView2 ランタイムを更新してください。";

}  // namespace dropa::lang
