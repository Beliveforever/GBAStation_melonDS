#pragma once
#include "woplay/menus/core_menu.hpp"
namespace Core11 {
std::function<std::optional<gbastation::menus::CoreSubpage>()> wirelessMenu(
    gbastation::menus::CoreActions&, const gbastation::resources::Fonts&, std::string, std::function<void()> resume);
}
