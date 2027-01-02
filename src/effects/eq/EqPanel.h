#pragma once
#include <memory>

#include "../common/Panel.h"

namespace dropa::fx::eq {

std::unique_ptr<Panel> makePanel(Effect& effect);

}  // namespace dropa::fx::eq
