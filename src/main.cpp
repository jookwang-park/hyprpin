#define WLR_USE_UNSTABLE

#include "hyprpin.hpp"

#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/desktop/state/FocusState.hpp>
#include <hyprland/src/desktop/view/Window.hpp>
#include <hyprland/src/desktop/rule/Engine.hpp>
#include <hyprland/src/desktop/rule/windowRule/WindowRule.hpp>
#include <hyprland/src/config/ConfigManager.hpp>
#include <hyprland/src/config/values/ConfigValues.hpp>
#include <hyprland/src/config/shared/actions/ConfigActions.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/helpers/MiscFunctions.hpp>
#include <hyprland/src/helpers/Monitor.hpp>

#include <algorithm>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

extern "C" {
#include <lua.h>
}

namespace {

using namespace hyprpin;

constexpr std::string_view PLUGIN_NAME      = "hyprpin";
constexpr std::string_view PIN_TAG          = "hyprpin";
constexpr std::string_view STYLE_RULE_NAME  = "hyprpin:default_border";
constexpr uint64_t         NOTIFY_MS        = 2500;

HANDLE               g_handle = nullptr;
CHyprSignalListener  g_windowOpen;
CHyprSignalListener  g_windowClass;
CHyprSignalListener  g_windowTitle;
CHyprSignalListener  g_configReloaded;
SP<SHyprCtlCommand>  g_hyprctlCommand;

SP<Config::Values::CBoolValue>   g_defaultBorderEnabled;
SP<Config::Values::CStringValue> g_defaultBorderColor;

std::vector<SRule> g_rules;

std::vector<std::string> splitArgs(const std::string& args) {
    std::istringstream       stream(args);
    std::vector<std::string> out;
    std::string              token;

    while (stream >> token)
        out.push_back(token);

    return out;
}

std::string shortValue(const std::string& value) {
    constexpr size_t MAX = 60;
    if (value.size() <= MAX)
        return value;
    return value.substr(0, MAX - 1) + "…";
}

void notify(const std::string& text, const CHyprColor& color = CHyprColor{0.2, 0.8, 1.0, 1.0}) {
    if (g_handle)
        HyprlandAPI::addNotification(g_handle, std::format("[{}] {}", PLUGIN_NAME, text), color, NOTIFY_MS);
}

std::string workspaceSelector(PHLWORKSPACE workspace) {
    if (!workspace)
        return "";

    if (workspace->m_isSpecialWorkspace)
        return workspace->m_name;

    if (workspace->m_id > 0)
        return std::to_string(workspace->m_id);

    if (!workspace->m_name.empty())
        return "name:" + workspace->m_name;

    return std::to_string(workspace->m_id);
}

PHLWORKSPACE resolveWorkspace(const std::string& selector) {
    if (selector.empty())
        return nullptr;

    if (auto workspace = g_pCompositor->getWorkspaceByString(selector); workspace)
        return workspace;

    const auto parsed = getWorkspaceIDNameFromString(selector);
    if (parsed.id == WORKSPACE_INVALID || parsed.id == WORKSPACE_NOT_CHANGED)
        return nullptr;

    auto monitor = Desktop::focusState()->monitor();
    if (!monitor && !g_pCompositor->m_monitors.empty())
        monitor = g_pCompositor->m_monitors.front();

    if (!monitor)
        return nullptr;

    return g_pCompositor->createNewWorkspace(parsed.id, monitor->m_id, parsed.name, false);
}

auto findExactRule(const std::vector<SCondition>& conditions) {
    return std::ranges::find_if(g_rules, [&](const auto& rule) { return conditionsEqual(rule.conditions, conditions); });
}

auto findMatchingRule(PHLWINDOW window) {
    return std::ranges::find_if(g_rules, [&](const auto& rule) { return ruleMatches(window, rule); });
}

bool applyRule(PHLWINDOW window, const SRule& rule) {
    if (!window || !window->m_isMapped)
        return false;

    auto workspace = resolveWorkspace(rule.workspace);
    if (!workspace)
        return false;

    if (window->m_workspace == workspace)
        return true;

    const auto result = Config::Actions::moveToWorkspace(workspace, true, window);
    return result.has_value();
}

bool hasPinnedTag(PHLWINDOW window) {
    return window && window->m_ruleApplicator->m_tagKeeper.isTagged(std::string{PIN_TAG});
}

void setPinnedTag(PHLWINDOW window, bool enabled) {
    if (!window)
        return;

    const auto tag = std::format("{}{}", enabled ? "+" : "-", PIN_TAG);
    static_cast<void>(Config::Actions::tag(tag, window));
}

void syncPinnedTag(PHLWINDOW window) {
    bool hasPin = false;
    for (const auto& rule : g_rules) {
        if (ruleMatches(window, rule)) {
            hasPin = true;
            break;
        }
    }

    if (hasPin != hasPinnedTag(window))
        setPinnedTag(window, hasPin);
}

void syncAllPinnedTags() {
    for (const auto& window : g_pCompositor->m_windows) {
        if (window->m_isMapped)
            syncPinnedTag(window);
    }
}

void refreshPinnedWindowStyles() {
    for (const auto& window : g_pCompositor->m_windows) {
        if (window && window->m_isMapped && hasPinnedTag(window))
            window->m_ruleApplicator->propertiesChanged(Desktop::Rule::RULE_PROP_TAG);
    }
}

void unregisterDefaultStyleRule(bool refresh = true) {
    Desktop::Rule::ruleEngine()->unregisterRule(std::string{STYLE_RULE_NAME});

    if (refresh)
        refreshPinnedWindowStyles();
}

void registerDefaultStyleRule() {
    unregisterDefaultStyleRule(false);

    if (!g_defaultBorderEnabled || !g_defaultBorderEnabled->value()) {
        refreshPinnedWindowStyles();
        return;
    }

    const auto color = g_defaultBorderColor ? g_defaultBorderColor->value() : std::string{};
    if (color.empty()) {
        refreshPinnedWindowStyles();
        return;
    }

    auto rule = makeShared<Desktop::Rule::CWindowRule>(std::string{STYLE_RULE_NAME});
    rule->registerMatch(Desktop::Rule::RULE_PROP_TAG, std::string{PIN_TAG});

    const auto result = rule->addEffect(Desktop::Rule::WINDOW_RULE_EFFECT_BORDER_COLOR, color);
    if (!result) {
        refreshPinnedWindowStyles();
        return;
    }

    Desktop::Rule::ruleEngine()->registerRule(rule);
    refreshPinnedWindowStyles();
}

void applyRules(PHLWINDOW window) {
    for (const auto& rule : g_rules) {
        if (ruleMatches(window, rule)) {
            applyRule(window, rule);
            return;
        }
    }
}

std::string conditionsText(const std::vector<SCondition>& conditions, bool shorten = false) {
    std::string out;
    for (const auto& condition : conditions) {
        if (!out.empty())
            out += ", ";
        out += fieldName(condition.field);
        out += "=";
        out += shorten ? shortValue(condition.value) : condition.value;
    }
    return out;
}

SDispatchResult persistRules() {
    std::string error;
    if (!saveRules(g_rules, error)) {
        notify(error, CHyprColor{1.0, 0.2, 0.2, 1.0});
        return {.success = false, .error = error};
    }

    return {};
}

SDispatchResult pinActive(const SMatchSpec& spec) {
    const auto window = Desktop::focusState()->window();
    if (!window || !window->m_isMapped)
        return {.success = false, .error = "no active window"};

    if (!window->m_workspace)
        return {.success = false, .error = "active window has no workspace"};

    std::string error;
    const auto  conditions = selectConditions(window, spec, error);
    if (!conditions)
        return {.success = false, .error = error};

    const auto workspace = workspaceSelector(window->m_workspace);
    if (workspace.empty())
        return {.success = false, .error = "could not resolve active workspace"};

    const auto previousRules = g_rules;
    const auto it            = findExactRule(*conditions);
    if (it == g_rules.end())
        g_rules.push_back(SRule{*conditions, workspace});
    else
        it->workspace = workspace;

    const auto result = persistRules();
    if (!result.success) {
        g_rules = previousRules;
        return result;
    }

    syncAllPinnedTags();
    return {};
}

SDispatchResult unpinActive(const SMatchSpec& spec) {
    const auto window = Desktop::focusState()->window();
    if (!window || !window->m_isMapped)
        return {.success = false, .error = "no active window"};

    auto it = g_rules.end();
    if (spec.type == MatchSpecType::AUTO) {
        it = findMatchingRule(window);
    } else {
        std::string error;
        const auto  conditions = selectConditions(window, spec, error);
        if (!conditions)
            return {.success = false, .error = error};
        it = findExactRule(*conditions);
    }

    if (it == g_rules.end())
        return {.success = false, .error = "active window is not pinned"};

    const auto previousRules = g_rules;
    g_rules.erase(it);

    const auto result = persistRules();
    if (!result.success) {
        g_rules = previousRules;
        return result;
    }

    syncAllPinnedTags();
    return {};
}

SDispatchResult toggleActive(const SMatchSpec& spec) {
    const auto window = Desktop::focusState()->window();
    if (!window || !window->m_isMapped)
        return {.success = false, .error = "no active window"};

    if (spec.type == MatchSpecType::AUTO) {
        if (findMatchingRule(window) != g_rules.end())
            return unpinActive(spec);
    } else {
        std::string error;
        const auto  conditions = selectConditions(window, spec, error);
        if (!conditions)
            return {.success = false, .error = error};
        if (findExactRule(*conditions) != g_rules.end())
            return unpinActive(spec);
    }

    return pinActive(spec);
}

SDispatchResult clearRules() {
    const auto previousRules = g_rules;
    g_rules.clear();

    const auto result = persistRules();
    if (!result.success) {
        g_rules = previousRules;
        return result;
    }

    syncAllPinnedTags();
    notify("cleared all pins", CHyprColor{1.0, 0.8, 0.2, 1.0});
    return {};
}

std::string rulesText() {
    if (g_rules.empty())
        return "no pins\n";

    std::string out;
    for (size_t i = 0; i < g_rules.size(); ++i) {
        const auto& rule = g_rules[i];
        out += std::format("{}: {} -> {}\n", i + 1, conditionsText(rule.conditions), rule.workspace);
    }
    return out;
}

std::string rulesJson() {
    std::string out = "[";
    for (size_t i = 0; i < g_rules.size(); ++i) {
        const auto& rule = g_rules[i];
        out += "{\"conditions\":[";
        for (size_t j = 0; j < rule.conditions.size(); ++j) {
            const auto& condition = rule.conditions[j];
            out += std::format(R"({{"match":"{}","value":"{}"}})", escapeJSONStrings(fieldName(condition.field)), escapeJSONStrings(condition.value));
            if (j + 1 < rule.conditions.size())
                out += ",";
        }
        out += std::format(R"(],"workspace":"{}"}})", escapeJSONStrings(rule.workspace));
        if (i + 1 < g_rules.size())
            out += ",";
    }
    out += "]";
    return out;
}

SDispatchResult dispatchHyprpin(const std::string& args) {
    const auto tokens = splitArgs(args);
    const auto action = tokens.empty() ? std::string{"toggle"} : lower(tokens[0]);

    std::string error;
    const auto  spec = parseMatchSpec(tokens.size() > 1 ? tokens[1] : "", error);
    if (!error.empty())
        return {.success = false, .error = error};

    if (action == "toggle")
        return toggleActive(spec);
    if (action == "pin")
        return pinActive(spec);
    if (action == "unpin" || action == "remove")
        return unpinActive(spec);
    if (action == "clear")
        return clearRules();
    if (action == "list" || action == "status") {
        notify(std::format("{} pin(s)", g_rules.size()));
        return {};
    }

    return {.success = false, .error = "usage: hyprpin [toggle|pin|unpin|list|clear] [auto|window|initialClass|class|initialTitle|title|field+field]"};
}

std::string hyprctlHyprpin(eHyprCtlOutputFormat format, std::string request) {
    const auto tokens = splitArgs(request);
    const auto action = tokens.size() > 1 ? lower(tokens[1]) : std::string{"list"};

    if (action == "list" || action == "status")
        return format == FORMAT_JSON ? rulesJson() : rulesText();

    std::string args;
    for (size_t i = 1; i < tokens.size(); ++i) {
        if (!args.empty())
            args += ' ';
        args += tokens[i];
    }

    const auto result = dispatchHyprpin(args);
    return result.success ? "ok" : result.error;
}

int pushLuaResult(lua_State* L, const SDispatchResult& result) {
    lua_newtable(L);
    lua_pushboolean(L, result.success);
    lua_setfield(L, -2, "ok");

    if (!result.success) {
        lua_pushstring(L, result.error.c_str());
        lua_setfield(L, -2, "error");
    }

    return 1;
}

SMatchSpec luaMatchSpec(lua_State* L, int idx, std::string& error) {
    if (lua_gettop(L) < idx || lua_isnil(L, idx))
        return {};

    if (!lua_isstring(L, idx)) {
        error = "match must be a string";
        return {};
    }

    return parseMatchSpec(lua_tostring(L, idx), error);
}

SMatchSpec luaMatchSpecUpvalue(lua_State* L, int idx, std::string& error) {
    const int upvalue = lua_upvalueindex(idx);
    if (lua_isnil(L, upvalue))
        return {};

    if (!lua_isstring(L, upvalue)) {
        error = "match must be a string";
        return {};
    }

    return parseMatchSpec(lua_tostring(L, upvalue), error);
}

int pushLuaError(lua_State* L, const std::string& error) {
    lua_pushstring(L, error.c_str());
    return lua_error(L);
}

int pushActionFactory(lua_State* L, lua_CFunction fn) {
    std::string error;
    const auto  spec = luaMatchSpec(L, 1, error);
    if (!error.empty())
        return pushLuaError(L, error);

    if (spec.type == MatchSpecType::AUTO)
        lua_pushnil(L);
    else
        lua_pushstring(L, matchSpecName(spec).c_str());

    lua_pushcclosure(L, fn, 1);
    return 1;
}

int luaToggleRun(lua_State* L) {
    std::string error;
    const auto  spec = luaMatchSpecUpvalue(L, 1, error);
    if (!error.empty())
        return pushLuaResult(L, {.success = false, .error = error});
    return pushLuaResult(L, toggleActive(spec));
}

int luaPinRun(lua_State* L) {
    std::string error;
    const auto  spec = luaMatchSpecUpvalue(L, 1, error);
    if (!error.empty())
        return pushLuaResult(L, {.success = false, .error = error});
    return pushLuaResult(L, pinActive(spec));
}

int luaUnpinRun(lua_State* L) {
    std::string error;
    const auto  spec = luaMatchSpecUpvalue(L, 1, error);
    if (!error.empty())
        return pushLuaResult(L, {.success = false, .error = error});
    return pushLuaResult(L, unpinActive(spec));
}

int luaClearRun(lua_State* L) {
    return pushLuaResult(L, clearRules());
}

int luaToggle(lua_State* L) {
    return pushActionFactory(L, luaToggleRun);
}

int luaPin(lua_State* L) {
    return pushActionFactory(L, luaPinRun);
}

int luaUnpin(lua_State* L) {
    return pushActionFactory(L, luaUnpinRun);
}

int luaClear(lua_State* L) {
    lua_pushcfunction(L, luaClearRun);
    return 1;
}

int luaList(lua_State* L) {
    lua_pushstring(L, rulesText().c_str());
    return 1;
}

void addLuaFunction(const std::string& name, PLUGIN_LUA_FN fn) {
    HyprlandAPI::addLuaFunction(g_handle, std::string{PLUGIN_NAME}, name, fn);
}

void removeLuaFunction(const std::string& name) {
    HyprlandAPI::removeLuaFunction(g_handle, std::string{PLUGIN_NAME}, name);
}

} // namespace

APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    g_handle = handle;

    const std::string serverHash = __hyprland_api_get_hash();
    const std::string clientHash = __hyprland_api_get_client_hash();

    if (serverHash != clientHash) {
        HyprlandAPI::addNotification(g_handle, "[hyprpin] header/runtime version mismatch", CHyprColor{1.0, 0.2, 0.2, 1.0}, 5000);
        throw std::runtime_error("hyprpin: header/runtime version mismatch");
    }

    loadRules(g_rules);

    g_defaultBorderEnabled = makeShared<Config::Values::CBoolValue>("plugin:hyprpin:default_border", "Apply the default border style to hyprpin-tagged windows", true);
    g_defaultBorderColor   = makeShared<Config::Values::CStringValue>("plugin:hyprpin:border_color", "Default border_color rule for hyprpin-tagged windows",
                                                                      std::string{"rgb(33ccff) rgb(33ccff)"});

    HyprlandAPI::addConfigValueV2(g_handle, g_defaultBorderEnabled);
    HyprlandAPI::addConfigValueV2(g_handle, g_defaultBorderColor);
    registerDefaultStyleRule();

    HyprlandAPI::addDispatcherV2(g_handle, std::string{PLUGIN_NAME}, [](std::string args) { return dispatchHyprpin(args); });

    g_hyprctlCommand = HyprlandAPI::registerHyprCtlCommand(g_handle, SHyprCtlCommand{.name = std::string{PLUGIN_NAME}, .exact = false, .fn = hyprctlHyprpin});

    addLuaFunction("toggle", luaToggle);
    addLuaFunction("pin", luaPin);
    addLuaFunction("unpin", luaUnpin);
    addLuaFunction("clear", luaClear);
    addLuaFunction("list", luaList);

    g_windowOpen  = Event::bus()->m_events.window.open.listen([](PHLWINDOW window) {
        applyRules(window);
        syncPinnedTag(window);
    });
    g_windowClass = Event::bus()->m_events.window.class_.listen([](PHLWINDOW window) {
        applyRules(window);
        syncPinnedTag(window);
    });
    g_windowTitle = Event::bus()->m_events.window.title.listen([](PHLWINDOW window) {
        applyRules(window);
        syncPinnedTag(window);
    });
    g_configReloaded = Event::bus()->m_events.config.reloaded.listen([] { registerDefaultStyleRule(); });

    for (const auto& window : g_pCompositor->m_windows) {
        if (window->m_isMapped) {
            applyRules(window);
            syncPinnedTag(window);
        }
    }
    notify(std::format("loaded with {} pin(s)", g_rules.size()), CHyprColor{0.2, 1.0, 0.2, 1.0});

    return {std::string{PLUGIN_NAME}, "Dynamically pin matching windows to workspaces", "jkpark", "0.0.1"};
}

APICALL EXPORT void PLUGIN_EXIT() {
    g_windowOpen.reset();
    g_windowClass.reset();
    g_windowTitle.reset();
    g_configReloaded.reset();

    removeLuaFunction("toggle");
    removeLuaFunction("pin");
    removeLuaFunction("unpin");
    removeLuaFunction("clear");
    removeLuaFunction("list");

    HyprlandAPI::removeDispatcher(g_handle, std::string{PLUGIN_NAME});

    if (g_hyprctlCommand) {
        HyprlandAPI::unregisterHyprCtlCommand(g_handle, g_hyprctlCommand);
        g_hyprctlCommand.reset();
    }

    unregisterDefaultStyleRule();

    for (const auto& window : g_pCompositor->m_windows)
        setPinnedTag(window, false);

    g_defaultBorderEnabled.reset();
    g_defaultBorderColor.reset();

    g_rules.clear();
    g_handle = nullptr;
}
