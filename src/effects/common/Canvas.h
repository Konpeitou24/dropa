#pragma once
// Direct2D(GPU)で描くための小道具。Windows 専用
#include <windows.h>

#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <vector>

namespace dropa::fx {

using Microsoft::WRL::ComPtr;

struct Color {
    unsigned rgb;
    float alpha = 1.0f;
};

enum class Align { Left, Center, Right };

class Canvas {
public:
    Canvas(ID2D1Factory* factory, IDWriteFactory* write, ID2D1RenderTarget* target);

    void clear(Color color);
    // 自分で塗った画像(乗算済みの BGRA、上の行から)を r に貼る
    void image(const std::vector<unsigned>& pixels, int width, int height, const D2D1_RECT_F& r);
    void fill(const D2D1_RECT_F& r, Color color, float radius = 0.0f);
    void gradient(const D2D1_RECT_F& r, Color top, Color bottom, float radius = 0.0f);
    void stroke(const D2D1_RECT_F& r, Color color, float width, float radius = 0.0f);
    void line(float x1, float y1, float x2, float y2, Color color, float width);
    void circle(float x, float y, float radius, Color color);
    // 角度は度。0 が右で、時計回り
    void arc(float x, float y, float radius, float from, float to, Color color, float width);
    // points をつないだ線。fillTo を指定すると、その高さまで塗る
    void curve(const std::vector<D2D1_POINT_2F>& points, Color color, float width);
    void area(const std::vector<D2D1_POINT_2F>& points, float fillTo, Color color);
    // area を濃淡で塗る。線が fillTo から一番離れた所が from、fillTo が to
    void shade(const std::vector<D2D1_POINT_2F>& points, float fillTo, Color from, Color to);
    void text(const wchar_t* value, const D2D1_RECT_F& r, float size, Color color, Align align = Align::Center, bool bold = false);

private:
    ID2D1SolidColorBrush* brush(Color color);
    ComPtr<ID2D1PathGeometry> path(const std::vector<D2D1_POINT_2F>& points, bool closed);

    ID2D1Factory* factory_;
    IDWriteFactory* write_;
    ID2D1RenderTarget* target_;
    ComPtr<ID2D1SolidColorBrush> brush_;
    ComPtr<ID2D1StrokeStyle> round_;
};

}  // namespace dropa::fx
