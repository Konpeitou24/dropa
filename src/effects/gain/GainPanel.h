#pragma once
#include <memory>

#include "../common/Panel.h"

namespace dropa::fx::gain {

constexpr int kViewWidth = 300, kViewHeight = 380;

std::unique_ptr<Panel> makePanel(Effect& effect);

}  // namespace dropa::fx::gain
