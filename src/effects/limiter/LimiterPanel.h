#pragma once
#include <memory>

#include "../common/Panel.h"

namespace dropa::fx::limiter {

std::unique_ptr<Panel> makePanel(Effect& effect);

}  // namespace dropa::fx::limiter
