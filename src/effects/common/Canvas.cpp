#include <algorithm>
#include <cmath>
#include "Canvas.h"

#include <cmath>
#include <cwchar>

namespace dropa::fx {
namespace {

D2D1_COLOR_F toColor(Color c) {
    return D2D1::ColorF(c.rgb, c.alpha);
}

}  // namespace

Canvas::Canvas(ID2D1Factory* factory, IDWriteFactory* write, ID2D1RenderTarget* target)
    : factory_(factory), write_(write), target_(target) {
    target_->CreateSolidColorBrush(D2D1::ColorF(0), brush_.GetAddressOf());
    const D2D1_STROKE_STYLE_PROPERTIES round = D2D1::StrokeStyleProperties(
        D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);
    factory_->CreateStrokeStyle(round, nullptr, 0, round_.GetAddressOf());
}

ID2D1SolidColorBrush* Canvas::brush(Color color) {
    brush_->SetColor(toColor(color));
    return brush_.Get();
}

void Canvas::clear(Color color) { target_->Clear(toColor(color)); }

void Canvas::image(const std::vector<unsigned>& pixels, int width, int height, const D2D1_RECT_F& r) {
    if (width <= 0 || height <= 0 || pixels.size() < static_cast<std::size_t>(width) * height) return;
    ComPtr<ID2D1Bitmap> bitmap;
    const auto format = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    if (FAILED(target_->CreateBitmap(D2D1::SizeU(width, height), pixels.data(), width * 4, format, bitmap.GetAddressOf()))) return;
    target_->DrawBitmap(bitmap.Get(), r);
}

void Canvas::fill(const D2D1_RECT_F& r, Color color, float radius) {
    target_->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), brush(color));
}

void Canvas::gradient(const D2D1_RECT_F& r, Color top, Color bottom, float radius) {
    const D2D1_GRADIENT_STOP stops[2] = {{0.0f, toColor(top)}, {1.0f, toColor(bottom)}};
    ComPtr<ID2D1GradientStopCollection> collection;
    ComPtr<ID2D1LinearGradientBrush> paint;
    if (FAILED(target_->CreateGradientStopCollection(stops, 2, collection.GetAddressOf()))) return;
    const auto line = D2D1::LinearGradientBrushProperties(D2D1::Point2F(r.left, r.top), D2D1::Point2F(r.left, r.bottom));
    if (FAILED(target_->CreateLinearGradientBrush(line, collection.Get(), paint.GetAddressOf()))) return;
    target_->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), paint.Get());
}

void Canvas::stroke(const D2D1_RECT_F& r, Color color, float width, float radius) {
    target_->DrawRoundedRectangle(D2D1::RoundedRect(r, radius, radius), brush(color), width);
}

void Canvas::line(float x1, float y1, float x2, float y2, Color color, float width) {
    target_->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), brush(color), width, round_.Get());
}

void Canvas::circle(float x, float y, float radius, Color color) {
    target_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), radius, radius), brush(color));
}

void Canvas::arc(float x, float y, float radius, float from, float to, Color color, float width) {
    if (to - from < 0.5f) return;
    constexpr float toRadians = 3.14159265f / 180.0f;
    std::vector<D2D1_POINT_2F> points;
    const int steps = static_cast<int>((to - from) / 4.0f) + 1;
    for (int i = 0; i <= steps; ++i) {
        const float a = (from + (to - from) * static_cast<float>(i) / static_cast<float>(steps)) * toRadians;
        points.push_back(D2D1::Point2F(x + radius * std::cos(a), y + radius * std::sin(a)));
    }
    curve(points, color, width);
}

ComPtr<ID2D1PathGeometry> Canvas::path(const std::vector<D2D1_POINT_2F>& points, bool closed) {
    ComPtr<ID2D1PathGeometry> geometry;
    ComPtr<ID2D1GeometrySink> sink;
    if (points.size() < 2 || FAILED(factory_->CreatePathGeometry(geometry.GetAddressOf()))) return nullptr;
    if (FAILED(geometry->Open(sink.GetAddressOf()))) return nullptr;
    sink->BeginFigure(points[0], closed ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddLines(points.data() + 1, static_cast<UINT32>(points.size() - 1));
    sink->EndFigure(closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
    if (FAILED(sink->Close())) return nullptr;
    return geometry;
}

void Canvas::curve(const std::vector<D2D1_POINT_2F>& points, Color color, float width) {
    if (const auto geometry = path(points, false)) target_->DrawGeometry(geometry.Get(), brush(color), width, round_.Get());
}

void Canvas::area(const std::vector<D2D1_POINT_2F>& points, float fillTo, Color color) {
    if (points.size() < 2) return;
    std::vector<D2D1_POINT_2F> shape = points;
    shape.push_back(D2D1::Point2F(points.back().x, fillTo));
    shape.push_back(D2D1::Point2F(points.front().x, fillTo));
    if (const auto geometry = path(shape, true)) target_->FillGeometry(geometry.Get(), brush(color));
}

void Canvas::shade(const std::vector<D2D1_POINT_2F>& points, float fillTo, Color from, Color to) {
    if (points.size() < 2) return;
    float far_ = fillTo;
    for (const D2D1_POINT_2F& p : points)
        if (std::abs(p.y - fillTo) > std::abs(far_ - fillTo)) far_ = p.y;
    if (std::abs(far_ - fillTo) < 0.5f) return;
    std::vector<D2D1_POINT_2F> shape = points;
    shape.push_back(D2D1::Point2F(points.back().x, fillTo));
    shape.push_back(D2D1::Point2F(points.front().x, fillTo));
    const auto geometry = path(shape, true);
    if (!geometry) return;
    // 細い帯に区切って、少しずつ濃さを変えて塗る
    constexpr int kSlabs = 32;
    for (int i = 0; i < kSlabs; ++i) {
        const float t = (i + 0.5f) / kSlabs;
        const float y0 = far_ + (fillTo - far_) * i / kSlabs, y1 = far_ + (fillTo - far_) * (i + 1) / kSlabs;
        const Color color{from.rgb, from.alpha + (to.alpha - from.alpha) * t};
        target_->PushAxisAlignedClip(D2D1::RectF(points.front().x, (std::min)(y0, y1), points.back().x, (std::max)(y0, y1)),
                                     D2D1_ANTIALIAS_MODE_ALIASED);
        target_->FillGeometry(geometry.Get(), brush(color));
        target_->PopAxisAlignedClip();
    }
}

void Canvas::text(const wchar_t* value, const D2D1_RECT_F& r, float size, Color color, Align align, bool bold) {
    ComPtr<IDWriteTextFormat> format;
    if (FAILED(write_->CreateTextFormat(L"Segoe UI", nullptr, bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                                        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"", format.GetAddressOf())))
        return;
    format->SetTextAlignment(align == Align::Left    ? DWRITE_TEXT_ALIGNMENT_LEADING
                             : align == Align::Right ? DWRITE_TEXT_ALIGNMENT_TRAILING
                                                     : DWRITE_TEXT_ALIGNMENT_CENTER);
    format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    target_->DrawText(value, static_cast<UINT32>(std::wcslen(value)), format.Get(), r, brush(color));
}

}  // namespace dropa::fx
