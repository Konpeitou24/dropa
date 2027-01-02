#pragma once
#include <memory>

#include "../common/Panel.h"

namespace dropa::fx::oneknob {

std::unique_ptr<Panel> makePanel(Effect& effect);

}  // namespace dropa::fx::oneknob
