#include "core.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace hyprpin {

std::string lower(std::string str) {
    std::ranges::transform(str, str.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return str;
}

std::string fieldName(MatchField field) {
    switch (field) {
        case MatchField::INITIAL_CLASS: return "initialClass";
        case MatchField::CLASS: return "class";
        case MatchField::INITIAL_TITLE: return "initialTitle";
        case MatchField::TITLE: return "title";
    }

    return "unknown";
}

std::optional<MatchField> parseConcreteField(const std::string& raw, std::string& error) {
    const auto field = lower(raw);

    if (field == "initialclass" || field == "initial-class" || field == "initial_class")
        return MatchField::INITIAL_CLASS;
    if (field == "class")
        return MatchField::CLASS;
    if (field == "initialtitle" || field == "initial-title" || field == "initial_title")
        return MatchField::INITIAL_TITLE;
    if (field == "title")
        return MatchField::TITLE;

    error = "match must be one of: auto, window, initialClass, class, initialTitle, title, or field+field";
    return std::nullopt;
}

SMatchSpec parseMatchSpec(const std::string& raw, std::string& error) {
    const auto spec = lower(raw);

    if (spec.empty() || spec == "auto")
        return {};

    if (spec == "window" || spec == "exact" || spec == "specific")
        return {.type = MatchSpecType::WINDOW};

    SMatchSpec out{.type = MatchSpecType::FIELDS};
    std::stringstream stream(raw);
    std::string       part;

    while (std::getline(stream, part, '+')) {
        const auto field = parseConcreteField(part, error);
        if (!field)
            return {};

        if (std::ranges::find(out.fields, *field) == out.fields.end())
            out.fields.push_back(*field);
    }

    if (out.fields.empty()) {
        error = "empty match spec";
        return {};
    }

    return out;
}

std::string matchSpecName(const SMatchSpec& spec) {
    if (spec.type == MatchSpecType::AUTO)
        return "auto";
    if (spec.type == MatchSpecType::WINDOW)
        return "window";

    std::string out;
    for (const auto field : spec.fields) {
        if (!out.empty())
            out += "+";
        out += fieldName(field);
    }
    return out;
}

bool conditionsEqual(const std::vector<SCondition>& lhs, const std::vector<SCondition>& rhs) {
    if (lhs.size() != rhs.size())
        return false;

    for (size_t i = 0; i < lhs.size(); ++i) {
        if (lhs[i].field != rhs[i].field || lhs[i].value != rhs[i].value)
            return false;
    }

    return true;
}

} // namespace hyprpin
