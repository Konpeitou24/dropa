#pragma once
#include <memory>

#include "../common/Panel.h"

namespace dropa::fx::comp76 {

std::unique_ptr<Panel> makePanel(Effect& effect);

}  // namespace dropa::fx::comp76
