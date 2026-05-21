#define WLR_USE_UNSTABLE

#include "hyprpin.hpp"

#include <algorithm>
#include <format>

namespace hyprpin {

std::string valueFor(PHLWINDOW window, MatchField field) {
    if (!window)
        return "";

    switch (field) {
        case MatchField::INITIAL_CLASS: return window->m_initialClass;
        case MatchField::CLASS: return window->m_class;
        case MatchField::INITIAL_TITLE: return window->m_initialTitle;
        case MatchField::TITLE: return window->m_title;
    }

    return "";
}

std::optional<std::vector<SCondition>> selectConditions(PHLWINDOW window, const SMatchSpec& spec, std::string& error) {
    if (!window) {
        error = "no active window";
        return std::nullopt;
    }

    std::vector<SCondition> conditions;

    if (spec.type == MatchSpecType::AUTO) {
        for (const auto field : {MatchField::INITIAL_CLASS, MatchField::CLASS, MatchField::INITIAL_TITLE, MatchField::TITLE}) {
            const auto value = valueFor(window, field);
            if (!value.empty())
                return std::vector<SCondition>{{field, value}};
        }

        error = "active window has no usable class/title";
        return std::nullopt;
    }

    if (spec.type == MatchSpecType::WINDOW) {
        const auto classField = !window->m_initialClass.empty() ? std::optional{MatchField::INITIAL_CLASS} :
                                !window->m_class.empty()        ? std::optional{MatchField::CLASS} :
                                                                  std::nullopt;
        const auto titleField = !window->m_initialTitle.empty() ? std::optional{MatchField::INITIAL_TITLE} :
                                !window->m_title.empty()        ? std::optional{MatchField::TITLE} :
                                                                  std::nullopt;

        if (classField)
            conditions.push_back({*classField, valueFor(window, *classField)});
        if (titleField)
            conditions.push_back({*titleField, valueFor(window, *titleField)});

        if (conditions.size() < 2) {
            error = "window match needs both class and title; use initialClass/class for app-wide pin";
            return std::nullopt;
        }

        return conditions;
    }

    for (const auto field : spec.fields) {
        const auto value = valueFor(window, field);
        if (value.empty()) {
            error = std::format("active window has empty {}", fieldName(field));
            return std::nullopt;
        }
        conditions.push_back({field, value});
    }

    return conditions;
}

bool ruleMatches(PHLWINDOW window, const SRule& rule) {
    return std::ranges::all_of(rule.conditions, [&](const auto& condition) { return valueFor(window, condition.field) == condition.value; });
}

} // namespace hyprpin
