#define WLR_USE_UNSTABLE

#include "core.hpp"

#ifndef HYPRPIN_TEST
#include <hyprland/src/config/ConfigManager.hpp>
#endif

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <system_error>

namespace hyprpin {

std::filesystem::path statePath() {
    if (const auto* state = std::getenv("HYPRPIN_STATE_PATH"); state && *state)
        return std::filesystem::path{state};

#ifndef HYPRPIN_TEST
    if (Config::mgr()) {
        const auto mainConfig = Config::mgr()->getMainConfigPath();
        if (!mainConfig.empty()) {
            const std::filesystem::path configPath{mainConfig};
            if (configPath.has_parent_path())
                return configPath.parent_path() / "hyprpin.tsv";
        }
    }
#endif

    if (const auto* xdgConfig = std::getenv("XDG_CONFIG_HOME"); xdgConfig && *xdgConfig)
        return std::filesystem::path{xdgConfig} / "hypr" / "hyprpin.tsv";

    if (const auto* home = std::getenv("HOME"); home && *home)
        return std::filesystem::path{home} / ".config" / "hypr" / "hyprpin.tsv";

    return std::filesystem::path{"."} / "hyprpin.tsv";
}

std::string escapeField(const std::string& input) {
    std::string out;
    out.reserve(input.size());

    for (const auto c : input) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '\t': out += "\\t"; break;
            case '\n': out += "\\n"; break;
            default: out += c; break;
        }
    }

    return out;
}

std::string unescapeField(std::string_view input) {
    std::string out;
    out.reserve(input.size());

    bool escaped = false;
    for (const auto c : input) {
        if (!escaped) {
            if (c == '\\') {
                escaped = true;
                continue;
            }
            out += c;
            continue;
        }

        switch (c) {
            case 't': out += '\t'; break;
            case 'n': out += '\n'; break;
            default: out += c; break;
        }
        escaped = false;
    }

    if (escaped)
        out += '\\';

    return out;
}

void loadRules(std::vector<SRule>& rules) {
    rules.clear();

    std::ifstream file(statePath());
    if (!file.good())
        return;

    std::string line;
    while (std::getline(file, line)) {
        std::vector<std::string> parts;
        std::stringstream        stream(line);
        std::string              part;

        while (std::getline(stream, part, '\t'))
            parts.push_back(part);

        if (parts.size() < 3 || parts.size() % 2 == 0)
            continue;

        std::vector<SCondition> conditions;
        for (size_t i = 0; i + 1 < parts.size() - 1; i += 2) {
            std::string error;
            const auto  field = parseConcreteField(unescapeField(parts[i]), error);
            auto        value = unescapeField(parts[i + 1]);

            if (!field || !error.empty() || value.empty()) {
                conditions.clear();
                break;
            }

            conditions.push_back({*field, std::move(value)});
        }

        auto workspace = unescapeField(parts.back());
        if (conditions.empty() || workspace.empty())
            continue;

        rules.push_back(SRule{std::move(conditions), std::move(workspace)});
    }
}

bool saveRules(const std::vector<SRule>& rules, std::string& error) {
    const auto path = statePath();
    const auto dir  = path.parent_path();

    std::error_code ec;
    if (!dir.empty()) {
        std::filesystem::create_directories(dir, ec);
        if (ec) {
            error = "failed to create state directory: " + ec.message();
            return false;
        }
    }

    const auto tmp = path.string() + ".tmp";
    {
        std::ofstream file(tmp, std::ios::trunc);
        if (!file.is_open()) {
            error = "failed to open temporary state file";
            return false;
        }

        for (const auto& rule : rules) {
            for (const auto& condition : rule.conditions)
                file << escapeField(fieldName(condition.field)) << '\t' << escapeField(condition.value) << '\t';
            file << escapeField(rule.workspace) << '\n';
        }

        file.flush();
        if (!file.good()) {
            error = "failed to write temporary state file";
            std::filesystem::remove(tmp, ec);
            return false;
        }
    }

    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        error = "failed to replace state file: " + ec.message();
        std::filesystem::remove(tmp, ec);
        return false;
    }

    return true;
}

} // namespace hyprpin
