#pragma once
// エフェクトの画面の中身。窓とは分けてあるので、テストでは画像に描いて確かめられる
#include <memory>

#include "Canvas.h"
#include "pluginterfaces/gui/iplugview.h"

namespace dropa::fx {

class Effect;

class Panel {
public:
    virtual ~Panel() = default;
    virtual void draw(Canvas& canvas, float width, float height) = 0;
    virtual void press(float x, float y, float width, float height) = 0;
    virtual void drag(float x, float y, float width, float height, bool fine) = 0;
    virtual void release() = 0;
    virtual void hover(float, float, float, float) {}  // 押さずに動かした
    virtual void menu(float, float, float, float) {}  // 右クリック
    virtual void doubleClick(float x, float y, float width, float height) = 0;
    virtual void wheel(float x, float y, float width, float height, float steps, bool fine) = 0;
    virtual LPCWSTR cursor(float x, float y, float width, float height) const = 0;
    virtual void type(wchar_t) {}  // 文字を打つ欄がある画面だけが受ける
};

// プラグインの画面を作る(窓は共通、中身は Panel)
Steinberg::IPlugView* makeEditor(Effect& effect, std::unique_ptr<Panel> panel, int width, int height);

}  // namespace dropa::fx
