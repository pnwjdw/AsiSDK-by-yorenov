#include "mrender.hpp"

#include <algorithm>
#include <string_view>

namespace mrender {
namespace {

const asi::json::Value& find(const asi::json::Value& object, std::string_view key) {
    static const asi::json::Value empty;
    const auto* value = object.isObject() ? object.find(key) : nullptr;
    return value ? *value : empty;
}

asi::json::Value& section(asi::json::Value& object, std::string_view key) {
    auto& value = object[key];
    if (!value.isObject()) value = asi::json::Value::object();
    return value;
}

void assign(std::array<char, 256>& field, std::string_view text) {
    field.fill(0);
    std::copy_n(text.begin(), std::min(field.size() - 1, text.size()), field.begin());
}

}

Config::Config() {
    for (auto& field : customText) assign(field, "Object name");
    assign(command, "mrender");
}

bool Config::enabled(Resource resource) const {
    return resources[static_cast<std::size_t>(resource)];
}

asi::json::Value Config::encode() const {
    auto result = loaded_;
    auto& render = section(result, "render");
    auto& ghetto = section(result, "ghetto");
    ghetto["rpaint"] = repaint;
    for (std::size_t index = 0; index < resources.size(); ++index) render[resourceToggles[index].key] = resources[index];
    for (std::size_t index = 0; index < graffiti.size(); ++index) ghetto[gangs[index].key] = graffiti[index];
    for (std::size_t index = 0; index < customEnabled.size(); ++index) {
        render[customKeys[index]] = customEnabled[index];
        render[customNames[index]] = customText[index].data();
    }

    auto& settings = section(result, "settings");
    settings["scriptName"] = command.data();
    settings["clue"] = hideHints;
    settings["distanceoff"] = hideDistance;
    settings["create_object_text"] = originalExtraObjects;
    if (savedExpandedRows_) settings["create_object_text_3"] = *savedExpandedRows_;
    settings["selected_item"] = key;
    settings["combo"] = color;
    settings["combo1"] = width;
    return result;
}

void Config::load(const std::filesystem::path& path) {
    const auto loaded = asi::inicfg::load(encode(), path);
    if (!loaded || !loaded->isObject()) return;
    loaded_ = *loaded;
    const auto& render = find(*loaded, "render");
    const auto& ghetto = find(*loaded, "ghetto");
    const auto& settings = find(*loaded, "settings");
    for (std::size_t index = 0; index < resources.size(); ++index) resources[index] = find(render, resourceToggles[index].key).asBool();
    for (std::size_t index = 0; index < graffiti.size(); ++index) graffiti[index] = find(ghetto, gangs[index].key).asBool();
    for (std::size_t index = 0; index < customEnabled.size(); ++index) {
        customEnabled[index] = find(render, customKeys[index]).asBool();
        assign(customText[index], find(render, customNames[index]).asString("Object name"));
    }
    repaint = find(ghetto, "rpaint").asBool();
    assign(command, find(settings, "scriptName").asString("mrender"));
    hideHints = find(settings, "clue").asBool();
    hideDistance = find(settings, "distanceoff").asBool();
    originalExtraObjects = static_cast<int>(find(settings, "create_object_text").asInteger());
    extraObjects = originalExtraObjects;
    key = static_cast<int>(std::clamp(find(settings, "selected_item").asInteger(), 0LL, 2LL));
    color = static_cast<int>(std::clamp(find(settings, "combo").asInteger(3), 0LL, 4LL));
    width = static_cast<int>(std::clamp(find(settings, "combo1").asInteger(2), 0LL, 4LL));
}

asi::Result<void> Config::save(const std::filesystem::path& path, bool saveExpandedRows) {
    if (saveExpandedRows) savedExpandedRows_ = extraObjects;
    return asi::inicfg::save(encode(), path);
}

}
