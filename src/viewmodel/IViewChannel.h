#pragma once
#include <string>

namespace dropa {

// ViewModel から画面へ状態を送る窓口。テストでは偽物に差し替える。
class IViewChannel {
public:
    virtual ~IViewChannel() = default;
    virtual void send(const std::string& json) = 0;
};

}  // namespace dropa
