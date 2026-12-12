#pragma once
#include "woplay/menus/core_menu.hpp"

namespace Core11 {
std::function<std::optional<gbastation::menus::CoreSubpage>()> castMenu(
    gbastation::menus::CoreActions& actions, const gbastation::resources::Fonts& fonts,
    std::function<void()> resume);
}
