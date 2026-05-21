#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hyprpin {

enum class MatchField : uint8_t {
    INITIAL_CLASS,
    CLASS,
    INITIAL_TITLE,
    TITLE,
};

struct SCondition {
    MatchField  field = MatchField::INITIAL_CLASS;
    std::string value;
};

struct SRule {
    std::vector<SCondition> conditions;
    std::string             workspace;
};

enum class MatchSpecType : uint8_t {
    AUTO,
    WINDOW,
    FIELDS,
};

struct SMatchSpec {
    MatchSpecType           type = MatchSpecType::AUTO;
    std::vector<MatchField> fields;
};

std::string lower(std::string str);
std::string fieldName(MatchField field);
std::optional<MatchField> parseConcreteField(const std::string& raw, std::string& error);
SMatchSpec parseMatchSpec(const std::string& raw, std::string& error);
std::string matchSpecName(const SMatchSpec& spec);
bool conditionsEqual(const std::vector<SCondition>& lhs, const std::vector<SCondition>& rhs);

std::filesystem::path statePath();
std::string escapeField(const std::string& input);
std::string unescapeField(std::string_view input);
void loadRules(std::vector<SRule>& rules);
bool saveRules(const std::vector<SRule>& rules, std::string& error);

} // namespace hyprpin
