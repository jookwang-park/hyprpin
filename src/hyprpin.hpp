#pragma once

#include "core.hpp"

#include <hyprland/src/desktop/view/Window.hpp>

#include <optional>
#include <string>
#include <vector>

namespace hyprpin {

std::string valueFor(PHLWINDOW window, MatchField field);
std::optional<std::vector<SCondition>> selectConditions(PHLWINDOW window, const SMatchSpec& spec, std::string& error);
bool ruleMatches(PHLWINDOW window, const SRule& rule);

} // namespace hyprpin
