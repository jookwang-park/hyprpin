#include "../src/core.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

using namespace hyprpin;

void test_parse_match_spec_deduplicates_fields() {
    std::string error;
    const auto  spec = parseMatchSpec("initialClass+title+title", error);

    assert(error.empty());
    assert(spec.type == MatchSpecType::FIELDS);
    assert(spec.fields.size() == 2);
    assert(spec.fields[0] == MatchField::INITIAL_CLASS);
    assert(spec.fields[1] == MatchField::TITLE);
}

void test_escape_roundtrip_preserves_special_characters() {
    const std::string value = "a\\b\tc\nd";
    assert(unescapeField(escapeField(value)) == value);
}

void test_conditions_equal_requires_same_order_and_values() {
    const std::vector<SCondition> lhs{{MatchField::CLASS, "firefox"}, {MatchField::TITLE, "Docs"}};
    const std::vector<SCondition> rhs{{MatchField::CLASS, "firefox"}, {MatchField::TITLE, "Docs"}};
    const std::vector<SCondition> reordered{{MatchField::TITLE, "Docs"}, {MatchField::CLASS, "firefox"}};

    assert(conditionsEqual(lhs, rhs));
    assert(!conditionsEqual(lhs, reordered));
}

void test_state_path_uses_env_override() {
    const std::filesystem::path path = ".test-state/env/hyprpin.tsv";
    setenv("HYPRPIN_STATE_PATH", path.c_str(), 1);

    assert(statePath() == path);

    unsetenv("HYPRPIN_STATE_PATH");
}

void test_save_rules_accepts_env_override_without_parent_directory() {
    const std::filesystem::path path = "hyprpin-test.tsv";
    std::filesystem::remove(path);
    setenv("HYPRPIN_STATE_PATH", path.c_str(), 1);

    std::string error;
    assert(saveRules({}, error));
    assert(error.empty());
    assert(std::filesystem::exists(path));

    unsetenv("HYPRPIN_STATE_PATH");
    std::filesystem::remove(path);
}

void test_save_and_load_rules_roundtrip_with_env_override() {
    const std::filesystem::path path = ".test-state/roundtrip/hyprpin.tsv";
    std::filesystem::remove_all(path.parent_path());
    setenv("HYPRPIN_STATE_PATH", path.c_str(), 1);

    const std::vector<SRule> rules{{
        {{MatchField::INITIAL_CLASS, "app\\class"}, {MatchField::TITLE, "A\tB\nC"}},
        "name:work",
    }};

    std::string error;
    assert(saveRules(rules, error));
    assert(error.empty());
    assert(std::filesystem::exists(path));
    assert(!std::filesystem::exists(path.string() + ".tmp"));

    std::vector<SRule> loaded;
    loadRules(loaded);

    assert(loaded.size() == 1);
    assert(loaded[0].workspace == "name:work");
    assert(conditionsEqual(loaded[0].conditions, rules[0].conditions));

    unsetenv("HYPRPIN_STATE_PATH");
    std::filesystem::remove_all(".test-state");
}

int main() {
    test_parse_match_spec_deduplicates_fields();
    test_escape_roundtrip_preserves_special_characters();
    test_conditions_equal_requires_same_order_and_values();
    test_state_path_uses_env_override();
    test_save_rules_accepts_env_override_without_parent_directory();
    test_save_and_load_rules_roundtrip_with_env_override();

    std::cout << "tests passed\n";
    return 0;
}
