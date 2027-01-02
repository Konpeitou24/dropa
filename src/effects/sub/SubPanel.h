#pragma once
#include <memory>

#include "../common/Panel.h"

namespace dropa::fx::sub {

std::unique_ptr<Panel> makePanel(Effect& effect);

}  // namespace dropa::fx::sub
