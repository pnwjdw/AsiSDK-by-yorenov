#include <asi/sdk.hpp>

#include <string>

namespace {

asi::json::Value defaults() {
    auto config = asi::json::Value::object();
    config["general"]["greeting"] = "Привет из INI";
    config["general"]["volume"] = 0.8;
    config["general"]["enabled"] = true;
    config["samp"]["client"] = "samp.dll";
    return config;
}

std::filesystem::path statePath() { return asi::moduleDirectory() / L"ConfigAndUnicode" / L"state.json"; }

const char* yesNo(bool value) { return value ? "да" : "нет"; }

void printClientStatus() {
    auto status = asi::samp::status();
    asi::print("клиент SA-MP: модуль {} загружен: {}, профиль распознан: {} ({}), объекты готовы: {}, подключён: {}, заспавнен: {}",
               asi::text::narrow(status.moduleName), yesNo(status.moduleLoaded), yesNo(status.profileRecognized), status.profileName,
               yesNo(status.objectsReady), yesNo(status.connected), yesNo(status.spawned));
}

void demonstrateText(const std::string& greeting) {
    std::string game = asi::text::toGame(greeting);
    std::string back = asi::text::fromGame(game);
    asi::print("UTF-8 {} байт -> CP{} {} байт -> обратно совпадает: {}", greeting.size(), asi::text::gameCodePage(), game.size(), yesNo(back == greeting));
    asi::print("верхний регистр: {}, нижний: {}", asi::text::upper(greeting), asi::text::lower(greeting));
    std::u8string literal = u8"Строка char8_t";
    asi::print("u8-литерал через asi::Text: {}", asi::Text(literal).utf8());
}

}

ASI_PLUGIN("ConfigAndUnicode", "1.0") {
    asi::script_description(u8"INI и JSON рядом с плагином, UTF-8 и CP1251, своё имя клиентской DLL SA-MP");

    auto config = asi::inicfg::load(defaults(), L"ConfigAndUnicode");
    if (!config) {
        asi::log::error("конфигурация не прочитана: " + config.error().message);
        return;
    }
    auto saved = asi::inicfg::save(*config, L"ConfigAndUnicode");
    if (!saved) asi::log::warn("конфигурация не сохранена: " + saved.error().message);

    std::string client = (*config)["samp"]["client"].asString("samp.dll");
    auto selected = asi::samp::setClientModule(asi::text::widen(client));
    if (!selected) asi::log::warn("имя клиентской DLL отклонено: " + selected.error().message);

    std::string greeting = (*config)["general"]["greeting"].asString();
    demonstrateText(greeting);

    auto state = asi::json::load(statePath().wstring());
    asi::json::Value data = state ? *state : asi::json::Value::object();
    int launches = static_cast<int>(data["launches"].asInteger()) + 1;
    data["launches"] = launches;
    data["lastGreeting"] = greeting;
    auto created = asi::createDirectory(statePath().parent_path());
    if (!created) asi::log::warn(created.error().message);
    auto written = asi::json::save(statePath().wstring(), data);
    if (!written) asi::log::warn("state.json не записан: " + written.error().message);
    asi::print("запуск номер {}, конфигурация: {}", launches, asi::text::narrow(asi::inicfg::resolve(L"ConfigAndUnicode").wstring()));

    asi::lua_thread::create([greeting]() -> asi::Task {
        printClientStatus();
        co_await asi::sampReady();
        printClientStatus();
        co_await asi::sampConnected();
        printClientStatus();
        auto shown = asi::sampAddChatMessage(greeting, 0xFF99FF99);
        if (!shown) asi::log::warn(shown.error().message);
        co_await asi::playerSpawned();
        printClientStatus();
    });
}
