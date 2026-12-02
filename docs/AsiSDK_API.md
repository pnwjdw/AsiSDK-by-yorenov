# AsiSDK — API и руководство

AsiSDK — статическая библиотека для написания ASI-плагинов GTA San Andreas 1.0 US и SA-MP на C++20.
API повторяет имена MoonLoader (`sampAddChatMessage`, `createCar`, `lua_thread.create`, `wait`), но вместо Lua использует
типизированный C++: корутины вместо `lua_thread`, `Result<T>` вместо пар `result, value`, отдельные типы для хендлов,
моделей и ID SA-MP, RAII для ресурсов.

Весь код SDK, включая сторонние компоненты (MinHook, Dear ImGui, stb, miniaudio), находится внутри `AsiSDK.lib`.
Плагину не нужны внешние DLL: ни `lua51.dll`, ни CLEO, ни SAMPFUNCS, ни D3DX, ни BASS, ни LuaExecutor.

## Содержание

1. [Требования и состав](#1-требования-и-состав)
2. [Подключение к проекту](#2-подключение-к-проекту)
3. [Минимальный плагин](#3-минимальный-плагин)
4. [Загрузочный экран](#4-загрузочный-экран)
5. [Основные правила](#5-основные-правила)
6. [Плагин, метаданные, журнал, экспорт](#6-плагин-метаданные-журнал-экспорт)
7. [Задачи: lua_thread на корутинах](#7-задачи-lua_thread-на-корутинах)
8. [События](#8-события)
9. [Игра: функции MoonLoader и опкоды](#9-игра-функции-moonloader-и-опкоды)
10. [Ввод](#10-ввод)
11. [Рендер и спрайты](#11-рендер-и-спрайты)
12. [Интерфейс: Dear ImGui и DXUT](#12-интерфейс-dear-imgui-и-dxut)
13. [Звук](#13-звук)
14. [SA-MP](#14-sa-mp)
15. [Сеть: пакеты и RPC](#15-сеть-пакеты-и-rpc)
16. [SAMPFUNCS, SCM-потоки, CLEO](#16-sampfuncs-scm-потоки-cleo)
17. [Память и нативные вызовы](#17-память-и-нативные-вызовы)
18. [Файлы, GXT, буфер обмена, DLL, загрузка](#18-файлы-gxt-буфер-обмена-dll-загрузка)
19. [JSON и INI](#19-json-и-ini)
20. [Соответствие MoonLoader и AsiSDK](#20-соответствие-moonloader-и-asisdk)
21. [Ограничения](#21-ограничения)
22. [Сборка примеров из репозитория](#22-сборка-примеров-из-репозитория)
23. [Приложение: все объявления](#23-приложение-все-объявления)

---

## 1. Требования и состав

| Требование | Значение |
|---|---|
| Версия SDK | 1.1.0 (`asi::sdkVersion()` возвращает `10100`), протокол брокера 1.1 |
| Компилятор | MSVC из Visual Studio 2022 (v143) или новее, инструменты C++ x86 |
| Платформа | Windows x86 (Win32) |
| Стандарт | C++20 (`/std:c++20`) |
| CRT | статический Release CRT (`/MT`) |
| Конфигурация | только Release (без `_DEBUG`) |
| Игра | GTA San Andreas 1.0 US (`gta_sa.exe` HOODLUM / compact) |
| SA-MP | 0.3.7 R1, R2, R3, R4, R4-2, R5; имя DLL клиента настраивается |

Несовместимая настройка останавливает сборку понятной ошибкой:

| Ошибка в проекте | Сообщение |
|---|---|
| `/MD` | `AsiSDK.lib uses the static CRT: compile the plugin with /MT` |
| `/MTd` или `_DEBUG` | `AsiSDK.lib is a Release library: build the plugin in Release (/MT, no _DEBUG)` |
| ниже C++20 | `AsiSDK requires C++20 (/std:c++20)` |
| x64 | `AsiSDK targets Windows x86 with MSVC` |
| CMake, Debug | `AsiSDK.lib is a Release library with the static CRT (/MT): configure ... with -DCMAKE_BUILD_TYPE=Release` |
| CMake, не Win32 | `AsiSDK plugins are Windows x86 DLLs: configure with -A Win32` |

Состав папки SDK:

```
lib/AsiSDK.lib            статическая библиотека (вся реализация)
lib/AsiSDK_API.md         этот документ
include/asi/sdk.hpp       единая точка входа
include/asi/*.hpp         заголовки разделов
include/imgui/imgui.h     Dear ImGui (та же версия, что внутри библиотеки)
cmake/AsiSDK.cmake        цель AsiSDK::AsiSDK и функции настройки плагина
THIRD_PARTY_NOTICES.txt   лицензии сторонних компонентов
```

## 2. Подключение к проекту

### CMake

```cmake
cmake_minimum_required(VERSION 3.25)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type")
endif()
project(MyPlugin LANGUAGES C CXX)

include("${CMAKE_CURRENT_SOURCE_DIR}/sdk/cmake/AsiSDK.cmake")

asi_add_plugin(MyPlugin main.cpp)
asi_set_output_directory(MyPlugin "${CMAKE_CURRENT_SOURCE_DIR}/bin")
```

Release по умолчанию задаётся **до** `project()`: внутри `project()` CMake с MSVC сам выбирает Debug, и проверка после него
уже не срабатывает.

* `asi_add_plugin(target [LOADING_SCREEN OFF | image] sources...)` создаёт цель `MODULE` с расширением `.asi` и настраивает её;
  `LOADING_SCREEN` описан в разделе 4.
* `asi_set_loading_screen(target OFF | image)` отключает или заменяет заставку уже созданной цели.
* `asi_configure_target(target)` настраивает уже существующую цель: C++20, `/MT`, `/utf-8 /EHsc /permissive- /Zc:__cplusplus`,
  `NOMINMAX`, `WIN32_LEAN_AND_MEAN`, компоновка с `AsiSDK::AsiSDK`, `/DYNAMICBASE /NXCOMPAT /OPT:REF /OPT:ICF`.
* `asi_set_output_directory(target dir)` кладёт готовый `.asi` в указанную папку для любой конфигурации.
* `AsiSDK::AsiSDK` — импортированная цель: путь к библиотеке, папка `include` и системные библиотеки
  (`user32 gdi32 shell32 ole32 advapi32 winmm psapi version imm32 wininet urlmon dwmapi`).

Сборка из консоли (Ninja или NMake из Visual Studio):

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Для генератора Visual Studio нужна платформа Win32 и конфигурация Release:

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A Win32
cmake --build build --config Release
```

### Без CMake

Компилятор: `/std:c++20 /MT /O2 /EHsc /utf-8 /permissive- /Zc:__cplusplus /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I sdk\include`.
Компоновщик: `/DLL /OUT:MyPlugin.asi sdk\lib\AsiSDK.lib user32.lib gdi32.lib shell32.lib ole32.lib advapi32.lib winmm.lib psapi.lib version.lib imm32.lib wininet.lib urlmon.lib dwmapi.lib`.
Заставка без CMake настраивается строкой в `.rc`-файле (раздел 4).

### Примеры

Для сборки примеров из репозитория распакуйте [`AsiSDK-1.1.0.zip`](https://github.com/pnwjdw/AsiSDK-by-yorenov/releases/download/v1.1.0/AsiSDK-1.1.0.zip) в `sdk\` в корне репозитория
(раздел 22). `build.cmd` и `CMakeLists.txt` примера ищут SDK сначала в `sdk\` рядом с собой, затем в `sdk\` в корне.
Архив [`AsiSDK-1.1.0-examples.zip`](https://github.com/pnwjdw/AsiSDK-by-yorenov/releases/download/v1.1.0/AsiSDK-1.1.0-examples.zip) содержит 31 пример с исходниками и копиями SDK, а также 32 готовых `.asi` для x86.
`build.cmd` находит Visual Studio, CMake и Ninja, проверяет код выхода каждого шага и складывает результат в `bin\`.

| Пример | ASI | Что показывает | Управление |
|---|---|---|---|
| `01_minimal_chat_command` | `MinimalChatCommand.asi` | команда чата и сообщение | `/hello` |
| `02_tasks_and_timers` | `TasksAndTimers.asi` | задачи: ожидание, пауза, фон, перезапуск, ошибки | F2 |
| `03_network_hooks` | `NetworkHooks.asi` | перехват, блокировка и замена RPC и пакетов | `/netinfo` |
| `04_render_and_gui` | `RenderAndGui.asi` | текст и примитивы поверх игры, окно ImGui | F3 |
| `05_entities` | `Entities.asi` | машины и метки с RAII-владением, модели | F10, Shift+F10, Ctrl+F10, `/veh` |
| `06_audio` | `AudioPlayback.asi` | звук из памяти, 3D-источник, файл | F11, Shift+F11, Ctrl+F11 |
| `07_config_unicode_client` | `ConfigAndUnicode.asi` | INI и JSON, UTF-8 и CP1251, имя DLL клиента SA-MP | — |
| `08_events_and_session` | `EventsAndSession.asi` | события, данные в сохранениях, сообщения окна, хендлы | Insert |
| `09_two_plugins` | `PluginAlpha.asi`, `PluginBeta.asi` | два ASI: экспорт функций, общие команды, выгрузка | `/alpha`, `/beta` |
| `10_lovlya_simok` | `LovlyaSimok.asi` | перенос скрипта mimgui: стиль, свои кнопки и переключатель, CEF-пакет 215 | F4, `/lovlyasimok` |

Горячие клавиши примеров из таблицы выше не пересекаются со стандартными клавишами SA-MP и с F12 (меню LuaExecutor) и не срабатывают,
пока открыт ввод чата или консоль SAMPFUNCS. Исключение — F4 в примере 10: клавиша взята из исходного скрипта.

Ещё 21 проект описан в разделе [Переносы Lua-скриптов](../examples/README.md#переносы-lua-скриптов).

## 3. Минимальный плагин

```cpp
#include <asi/sdk.hpp>

#include <string>
#include <string_view>

ASI_PLUGIN("HelloPlugin", "1.0") {
    asi::script_author("Автор");
    asi::script_description(u8"Команда /hello");

    asi::lua_thread::create([]() -> asi::Task {
        co_await asi::sampReady();
        auto command = asi::sampRegisterChatCommand("hello", [](std::string_view arguments) {
            std::string name = arguments.empty() ? std::string("игрок") : std::string(arguments);
            auto sent = asi::sampAddChatMessage("Привет, " + name + "!", 0xFF33CCFF);
            if (!sent) asi::log::warn(sent.error().message);
        });
        if (!command) asi::log::error(command.error().message);
    });
}
```

`ASI_PLUGIN(имя, версия) { ... }` объявляет плагин и экспортирует `DllMain`. Тело выполняется **в игровом потоке на первом кадре**,
а не внутри `DllMain`. `ASI_PLUGIN_TASK` делает тело корутиной, и в нём сразу можно писать `co_await`:

```cpp
#include <asi/sdk.hpp>

ASI_PLUGIN_TASK("TaskPlugin", "1.0") {
    co_await asi::gameReady();
    asi::print("игра готова, игрок {}", asi::playerPed().raw());
}
```

Журнал плагина пишется в `<имя ASI>.log` рядом с ASI (UTF-8). Туда попадают `asi::print`, `asi::log::*` и сообщения SDK.

## 4. Загрузочный экран

Любой ASI на AsiSDK в папке игры показывает на экранах загрузки ту же картинку, что и LuaExecutor (встроенная
`zastavka.png`, 1920×1080). Ничего писать в коде не нужно. Картинка вписывается в экран с сохранением пропорций на чёрном
фоне и закрывает весь кадр, пока игра грузится: при запуске до главного меню, при начале новой игры и при загрузке
сохранения. После загрузки текстура освобождается.

Отключение или замена — одна строка в `CMakeLists.txt`:

```cmake
asi_add_plugin(MyPlugin main.cpp LOADING_SCREEN OFF)
```

```cmake
asi_add_plugin(MyPlugin main.cpp LOADING_SCREEN "art/loading.png")
```

Для уже созданной цели то же делает `asi_set_loading_screen(MyPlugin OFF)` или `asi_set_loading_screen(MyPlugin "art/loading.png")`.

| Значение | Результат |
|---|---|
| не указано, `DEFAULT`, `ON` | встроенная картинка |
| `OFF` | этот ASI не просит заставку |
| путь к `.png`, `.jpg`, `.jpeg`, `.bmp` или `.tga` | картинка встраивается в ASI ресурсом `ASI_LOADING_SCREEN`; относительный путь считается от папки `CMakeLists.txt`, кириллица в пути допустима |

Несуществующий файл, другой формат, `LOADING_SCREEN` без значения и повторная настройка той же цели останавливают
конфигурацию CMake понятной ошибкой. Изменение файла картинки пересобирает ASI. Если картинку не удаётся декодировать
в игре, в журнал пишется ошибка и показывается встроенная заставка. Размер картинки — не больше 4096×4096
(ограничение текстур видеокарты); лучше всего подходит PNG 16:9.

Без CMake добавьте в `.rc`-файл проекта одну строку — картинку:

```
ASI_LOADING_SCREEN RCDATA "art\\loading.png"
```

или отключение:

```
ASI_LOADING_SCREEN RCDATA { "off" }
```

Несколько ASI в игре:

* заставку рисует один модуль — владелец брокера (см. 5.6); остальные передают ему свою настройку при загрузке;
* заставка показывается, если хотя бы один модуль AsiSDK её не отключил;
* если свою картинку задали несколько модулей, берётся картинка модуля, загруженного раньше;
* если в игре есть оригинальный LuaExecutor, заставку рисует он (это та же картинка), и AsiSDK её не дублирует;
  настройки `LOADING_SCREEN` в этом случае не действуют;
* модули, собранные SDK 1.0, настройку не передают; если владельцем брокера оказался такой модуль, заставки AsiSDK нет,
  а модуль 1.1 пишет об этом предупреждение в журнал.

### Подпись SDK

Подключённая библиотека подписывается автором:

* в главном меню и в меню паузы в правом нижнем углу выводится «AsiSDK 1.1 by yorenov» (рисует только владелец брокера,
  поэтому подпись одна при любом числе ASI);
* CMake при подключении `AsiSDK.cmake` пишет `-- AsiSDK 1.1.0 by yorenov`;
* журнал каждого модуля начинается со строки `AsiSDK 1.1.0 by yorenov: module N attached`.

## 5. Основные правила

### 5.1. Игровой поток и кадры

* Почти все функции игры, SA-MP, рендера и звука вызываются **только из игрового потока**: из тела плагина, из задачи,
  из обработчика события или из функции, переданной в `asi::post_to_game_thread`. Вызов из чужого потока возвращает
  `Errc::wrong_thread`.
* Из любого потока можно вызывать: `asi::memory`, `asi::json`, `asi::inicfg`, `asi::text`, работу с файлами,
  глобальные переменные и консоль SAMPFUNCS (через брокер), `asi::log`, `asi::post_to_game_thread`, `asi::background`.
* SDK различает **игровые кадры** (мир обновляется) и **кадры паузы** (меню, пауза, свернутое окно).
  Обычные задачи выполняются только в игровых кадрах. Задачи с флагом работы в паузе — в любых.
* `asi::gameClock()` идёт только в игровых кадрах, `asi::localClock()` — всегда (секунды, `double`).

### 5.2. Ошибки: `Result<T>`

Функции, которые могут не выполниться, возвращают `asi::Result<T>` (`[[nodiscard]]`).

```cpp
#include <asi/sdk.hpp>

asi::Task example() {
    auto position = asi::getCharCoordinates(asi::playerPed());
    if (!position) {
        asi::log::warn(position.error().message);
        co_return;
    }
    asi::print("x = {}", position->positionX);

    float heading = asi::getCharHeading(asi::playerPed()).value_or(0.0f);
    asi::Vehicle car = asi::must(asi::createCar(411, position->positionX, position->positionY + 4.0f, position->positionZ));
    asi::print("heading {}, car {}", heading, car.raw());
}

ASI_PLUGIN("ResultExample", "1.0") {
    asi::lua_thread::create([]() -> asi::Task {
        co_await asi::gameReady();
        co_await example();
    });
}
```

* `ok()` или `explicit operator bool`, `*result`, `result->поле`, `value()`, `value_or(x)`, `error()`, `code()`.
* `asi::must(result)` возвращает значение или бросает `asi::Exception`. Внутри задачи исключение завершает задачу,
  а текст попадает в журнал и в `TaskHandle::failure()`.
* Если ошибку никто не проверил, при уничтожении `Result` SDK пишет предупреждение в журнал.
  Чтобы сознательно проигнорировать результат, напишите `(void)call().ok();`.

| `asi::Errc` | Когда |
|---|---|
| `invalid_argument` | неверный аргумент (диапазон, пустая строка, неизвестная модель) |
| `stale_handle` | хендл создан в прошлой игровой сессии |
| `not_ready` | объект ещё не создан (SA-MP не загружен, устройство D3D не готово) |
| `unsupported` | версия игры или клиента не поддерживается, нет нужного компонента (CLEO) |
| `game_exception` | игра бросила исключение внутри опкода или вызова (поймано SDK) |
| `native_failure` | ошибка нативного вызова или доступа к памяти |
| `not_found` | объект, файл, команда или экспорт не найдены |
| `already_exists` | имя уже занято (команда, экспорт) |
| `out_of_resources` | исчерпан пул игры или SA-MP |
| `cancelled` | операция отменена |
| `wrong_thread` | вызов не из игрового потока |
| `io_error` | ошибка чтения или записи файла |
| `parse_error` | неверный JSON или INI |
| `conflict` | ресурс принадлежит другому плагину |
| `plugin_stopped` | плагин уже останавливается |

### 5.3. Текст и кодировки

Все строки в API — **UTF-8**. Перед передачей в игру или SA-MP SDK переводит текст в кодовую страницу игры
(по умолчанию CP1251), а строки из игры возвращает в UTF-8.

* Параметры типа `asi::Text` принимают `const char*`, `std::string`, `std::string_view`, `u8"..."`, `std::u8string`.
* С флагом `/utf-8` (его ставит `asi_configure_target`) обычные литералы `"Привет"` тоже в UTF-8.
* `asi::gameBytes(bytes)` передаёт уже готовые байты в кодировке игры без преобразования.
* Неверный UTF-8 передаётся без изменений.
* `asi::text::setGameCodePage(1251)` задаёт кодовую страницу, `toGame`, `fromGame`, `convert`, `widen`, `narrow`,
  `lower`, `upper` (с поддержкой кириллицы), `format` (как `printf`).

### 5.4. Хендлы, модели, ID SA-MP и сессии

| Тип | Что это |
|---|---|
| `asi::Ped`, `asi::Vehicle`, `asi::Object`, `asi::Pickup`, `asi::Marker`, `asi::Checkpoint`, `asi::Searchlight`, `asi::Particle` | хендлы скриптов игры (`Handle<Tag>`) |
| `asi::Model` | номер модели (`Model model = 411;`) |
| `asi::Player` | номер игрока скриптов, `asi::PLAYER_HANDLE` |
| `asi::samp::PlayerId`, `VehicleId`, `ObjectId`, `PickupId`, `TextDrawId`, `TextLabelId`, `DialogId` | ID SA-MP |
| `asi::native::CPed*`, `CVehicle*`, ... | указатели на структуры игры (без владения) |

Типы не смешиваются: модель нельзя передать вместо хендла, ID SA-MP — вместо хендла педа.

Каждый хендл помнит **сессию** — новую игру или загрузку сохранения. После смены сессии старые хендлы перестают работать:
любая функция вернёт `Errc::stale_handle`, а не испортит чужую сущность с тем же номером.
`handle.isCurrentSession()` проверяет хендл, `asi::sessionId()` возвращает номер текущей сессии.

### 5.5. Владение и остановка плагина

При остановке плагина (выгрузка, перезагрузка, выход из игры) SDK автоматически:

* завершает его задачи; кадр корутины уничтожается ровно один раз, деструкторы локальных объектов вызываются;
* отменяет подписки на события и сетевые хуки, снимает чат- и консольные команды;
* освобождает шрифты, текстуры, аудиопотоки и записи GXT;
* удаляет SCM-потоки плагина и сущности, созданные его опкодами;
* снимает захват ввода и курсора этого плагина.

Для явного управления временем жизни сущностей есть `asi::Owned<T>`:

```cpp
#include <asi/sdk.hpp>

ASI_PLUGIN("OwnedExample", "1.0") {
    asi::lua_thread::create([]() -> asi::Task {
        co_await asi::gameReady();
        (void)asi::requestModel(411).ok();
        (void)asi::loadAllModelsNow().ok();
        auto place = asi::must(asi::getOffsetFromCharInWorldCoords(asi::playerPed(), 0.0f, 5.0f, 0.0f));
        {
            auto car = asi::own(asi::createCar(411, place.X, place.Y, place.Z));
            if (!car) co_return;
            asi::OwnedVehicle vehicle = std::move(*car);
            (void)asi::setCarHealth(vehicle, 2000).ok();
            co_await asi::wait(5000);
        }
        asi::print("машина удалена при выходе из блока");
    });
}
```

`Owned` удаляет сущность только если хендл ещё актуален. Деструктор вне игрового потока откладывает удаление
через `post_to_game_thread`. `release()` отдаёт хендл без удаления, `reset(other)` заменяет его.

### 5.6. Несколько ASI в одном процессе

Каждый ASI содержит свою копию SDK. Первый загруженный модуль становится **владельцем брокера** — разделяемого реестра
в памяти процесса (C ABI, версия протокола 1.1). Модули SDK 1.0 и 1.1 работают вместе: новые функции брокера
вызываются только если владелец их предоставляет. Все модули видят друг друга через брокер:

* хуки игры, D3D, окна и сети ставятся один раз, события раздаются всем модулям по приоритету;
* имена чат-команд, консольных команд и экспортов общие: занятое имя даёт `Errc::already_exists`;
* глобальные переменные SAMPFUNCS, общие переменные CLEO, список плагинов и захват ввода тоже общие;
* через границу модулей не передаются объекты STL — только C-типы, поэтому модули, собранные разными версиями
  компилятора, совместимы.

Модули закрепляются в памяти до конца процесса (не выгружаются `FreeLibrary`). SDK не вызывает глобальные
`MH_DisableHook(MH_ALL_HOOKS)` и `MH_Uninitialize` и совместим с оригинальным LuaExecutor.

## 6. Плагин, метаданные, журнал, экспорт

Заголовок `asi/plugin.hpp`.

```cpp
#include <asi/sdk.hpp>

int __cdecl add(int a, int b) { return a + b; }

ASI_PLUGIN("MetaExample", "2.1") {
    asi::script_description(u8"Пример метаданных");
    asi::script_authors({"Первый автор", "Второй автор"});
    asi::script_url("https://example.org");
    asi::script_version_number(21);
    asi::script_dependencies({"OtherPlugin"});

    asi::print("SDK {}, папка модуля {}", asi::sdkVersion(), asi::text::narrow(asi::moduleDirectory().wstring()));
    asi::log::info("информационное сообщение");

    for (const auto& plugin : asi::listPlugins()) asi::print("{} {} (свой модуль: {})", plugin.name, plugin.version, plugin.local);

    (void)asi::publishExport("meta.add", reinterpret_cast<void*>(&add)).ok();
    auto imported = asi::importFunction<int(__cdecl*)(int, int)>("meta.add");
    if (imported) asi::print("2 + 3 = {}", (*imported)(2, 3));

    auto self = asi::thisPlugin();
    if (auto info = self.info()) asi::print("я {} из {}", info->name, asi::text::narrow(info->path));
}
```

| Функция | Описание |
|---|---|
| `thisPlugin()`, `thisScript()` | текущий плагин (`asi::Plugin`) |
| `listPlugins()` | все плагины во всех модулях (`std::vector<PluginInfo>`) |
| `findPlugin(name)`, `getPlugin(id)` | поиск плагина |
| `Plugin::info()`, `name()`, `version()`, `path()`, `directory()`, `frozen()`, `dead()`, `isLocal()` | сведения |
| `Plugin::pause()`, `resume()`, `unload()`, `reload()` | управление; работает только для плагинов своего ASI, для чужих — `Errc::unsupported` |
| `script_name`, `script_description`, `script_version`, `script_version_number`, `script_url`, `script_author`, `script_authors`, `script_dependencies`, `script_properties` | метаданные |
| `script_moonloader(version)`, `getMoonloaderVersion()`, `sdkVersion()` | совместимость с API MoonLoader (26) и версия SDK (10000) |
| `moduleDirectory()`, `modulePath()`, `gameDirectory()`, `getWorkingDirectory()` | пути |
| `log::write/debug/info/warn/error`, `log::file()` | журнал |
| `print(text)`, `print("формат {}", значения...)` | вывод в журнал (`std::format`) |
| `publishExport(name, pointer)`, `importExport(name)`, `importFunction<Fn>(name)` | обмен указателями между плагинами |

Экспортируйте только функции с C-интерфейсом (`__cdecl`, `__stdcall`), без STL в параметрах.

## 7. Задачи: lua_thread на корутинах

Заголовок `asi/task.hpp`. Задача — корутина `asi::Task`; она выполняется в игровом потоке по кадрам.

```cpp
#include <asi/sdk.hpp>

#include <chrono>
#include <memory>
#include <string>
#include <thread>

using namespace std::chrono_literals;

asi::Task blink(std::string text, int times) {
    for (int i = 0; i < times; ++i) {
        (void)asi::printStringNow(text, 500).ok();
        co_await asi::wait(700ms);
    }
}

ASI_PLUGIN("TasksExample", "1.0") {
    auto counter = asi::lua_thread::create_suspended([](int step) -> asi::Task {
        for (int value = 0;; value += step) {
            asi::print("счётчик {}", value);
            co_await asi::wait(1000);
        }
    }, 5);

    asi::lua_thread::create_in_pause([]() -> asi::Task {
        while (true) {
            if (asi::isGamePaused()) asi::print("пауза");
            co_await asi::wait(2000);
        }
    });

    asi::lua_thread::create([counter](std::unique_ptr<std::string> title) mutable -> asi::Task {
        co_await asi::gameReady();
        co_await blink(*title, 3);
        auto started = counter.run();
        if (!started) asi::log::warn(started.error().message);

        int primes = co_await asi::background::run([] {
            int count = 0;
            for (int n = 2; n < 100000; ++n) {
                bool prime = true;
                for (int d = 2; d * d <= n; ++d) if (n % d == 0) { prime = false; break; }
                count += prime;
            }
            return count;
        });
        asi::print("простых чисел: {}", primes);

        std::thread([] { asi::post_to_game_thread([] { asi::print("из рабочего потока"); }); }).detach();

        co_await asi::waitUntil([] { return asi::isKeyDown(asi::Key::F2); });
        counter.terminate();
        asi::print("состояние счётчика: {}", counter.statusName());
    }, std::make_unique<std::string>("AsiSDK"));
}
```

### Создание

| Функция | Аналог MoonLoader | Описание |
|---|---|---|
| `lua_thread::create(fn, args...)` | `lua_thread.create` | создать и сразу выполнить до первого `co_await` |
| `lua_thread::create_suspended(fn, args...)` | `lua_thread.create_suspended` | создать, запустить потом через `run()` |
| `lua_thread::create_in_pause(fn, args...)` | `work_in_pause = true` | задача работает и в кадрах паузы |

`fn` — функция или лямбда, возвращающая `asi::Task` (корутина) или `void`. Аргументы копируются или перемещаются внутрь задачи.
Лямбда хранится внутри задачи всё время её жизни, поэтому её захваты живут, пока выполняется корутина.

### Ожидание

| Выражение | Описание |
|---|---|
| `co_await asi::wait(0)` | до следующего кадра |
| `co_await asi::wait(ms)`, `co_await asi::wait(250ms)` | задержка: игровое время для обычной задачи, реальное — для задачи в паузе |
| `co_await asi::waitForever()`, `wait(-1)` | бессрочное ожидание: задача жива (`statusName()` — `"yielded"`), её можно завершить |
| `co_await asi::yield()` | то же, что `wait(0)` |
| `co_await asi::waitUntil(predicate)` | до выполнения условия (проверяется каждый кадр) |
| `co_await asi::gameReady()`, `sampReady()`, `sampConnected()`, `playerSpawned()` | готовые условия |
| `co_await otherTask()` | дождаться дочерней корутины; её исключение пробрасывается в родителя |
| `co_await asi::background::run(fn)` | выполнить `fn` в фоновом потоке и вернуть результат в игровой поток |

Допустимая задержка — от `-1` до `asi::kMaxWaitMilliseconds` (100 лет). Другие значения бросают `asi::Exception` с `Errc::invalid_argument`.

### Управление: `asi::TaskHandle`

| Метод | Описание |
|---|---|
| `status()` | `TaskStatus::suspended`, `running`, `yielded`, `parked`, `dead` |
| `statusName()` | `"suspended"`, `"running"`, `"yielded"`, `"dead"` (как в MoonLoader; `parked` тоже даёт `"yielded"`) |
| `dead()`, `finished()` | задача завершена |
| `run()` | запустить созданную через `create_suspended` или перезапустить завершённую. С аргументами только для перемещения (`unique_ptr`) перезапуск невозможен: `Errc::unsupported` |
| `terminate()` | завершить; из самой задачи — после текущего шага |
| `workInPause()`, `setWorkInPause(bool)` | работа в паузе |
| `failure()` | текст исключения, если задача упала |
| `restartable()` | можно ли перезапустить |
| `asi::currentTask()` | текущая задача |

### Потоки

* `asi::post_to_game_thread(fn)` — выполнить функцию в игровом потоке на ближайшем кадре (из любого потока).
* `asi::background::post(fn)` — фоновая работа без результата. Пул из 2–4 потоков SDK.
* `asi::isGameThread()` — проверка текущего потока.

## 8. События

Заголовок `asi/events.hpp`. Каждая функция возвращает `asi::Subscription`. Вызовите `cancel()`, чтобы отписаться,
или оберните подписку в `ScopedSubscription` через `scoped()`. Приоритет: больше — раньше; при равных — по порядку подписки.

```cpp
#include <windows.h>

#include <asi/sdk.hpp>

#include <optional>

int g_saves = 0;

ASI_PLUGIN("EventsExample", "1.0") {
    asi::onStartNewGame([](int missionPack) { asi::print("новая игра, пакет {}", missionPack); });
    asi::onLoadGame([](const asi::json::Value& saved) {
        const asi::json::Value* saves = saved.find("saves");
        g_saves = saves ? static_cast<int>(saves->asInteger()) : 0;
    });
    asi::onSaveGame([](const asi::json::Value&) -> std::optional<asi::json::Value> {
        auto data = asi::json::Value::object();
        data["saves"] = ++g_saves;
        return data;
    });
    asi::onWindowMessage([](asi::WindowMessage& message) {
        bool f11 = (message.message == WM_KEYDOWN || message.message == WM_KEYUP) && message.wparam == VK_F11;
        if (f11) message.consume();
    }, 10);
    asi::onD3DPresent([] { (void)asi::renderDrawBox(10, 10, 100, 20, 0x80000000).ok(); });
    asi::onScriptTerminate([](const asi::PluginInfo& plugin, bool quitGame) { asi::print("{} остановлен ({})", plugin.name, quitGame); });
    asi::onQuitGame([] { asi::print("выход из игры"); });
    asi::addEventHandler(asi::event::onGameTick, [] {});
}
```

| Событие | Когда | Параметры |
|---|---|---|
| `onGameTick` | каждый кадр (игровой и кадр паузы) | — |
| `onD3DPresent` | перед показом кадра; здесь рисуют `render*` | — |
| `onD3DDeviceLost`, `onD3DDeviceReset` | потеря и восстановление устройства D3D9 | — |
| `onWindowMessage` | сообщение окна игры | `WindowMessage&` |
| `onStartNewGame` | начало новой игры | номер пакета миссий |
| `onLoadGame` | после загрузки сохранения | данные плагина из сохранения (`json::Value`) |
| `onSaveGame` | при сохранении | прошлые данные; верните `json::Value`, чтобы сохранить |
| `onQuitGame` | выход из игры | — |
| `onExitScript` | остановка этого плагина | `quitGame` |
| `onScriptLoad`, `onScriptTerminate` | загрузка и остановка любого плагина | `PluginInfo` |
| `onScriptMessage` | сообщение журнала плагинов | текст, источник |
| `onSystemMessage` | любое сообщение журнала (уровень, источник) | текст, `LogLevel`, источник |
| `onSystemInitialized` | после запуска всех плагинов | — |

* `WindowMessage`: `window`, `message`, `wparam`, `lparam` (со знаком — `GET_X_LPARAM` работает как есть),
  `consume(game = true, scripts = true)`. `consume(true, …)` не пропускает сообщение в игру,
  `consume(…, true)` не передаёт его обработчикам с меньшим приоритетом. `asi::consumeWindowMessage()` делает то же внутри обработчика.
* Данные `onSaveGame` хранятся в `GTA San Andreas User Files\AsiSDK\save<N>.json` отдельно для каждого плагина и возвращаются в `onLoadGame`.
  При удалении слота в меню игры файл тоже удаляется.
* `addEventHandler(asi::event::onX, handler, priority)` — та же подписка с именем события из MoonLoader.
* Сетевые события `onReceivePacket`, `onReceiveRpc`, `onSendPacket`, `onSendRpc` — в разделе 15.

## 9. Игра: функции MoonLoader и опкоды

Заголовки `asi/game.hpp`, `asi/game_opcodes.hpp`, `asi/scm.hpp`, `asi/owned.hpp`.

### Обёртки опкодов

Все 1448 опкодов из справочника MoonLoader доступны как функции C++ с тем же именем в `namespace asi`.
Перед вызовом аргументы проверяются (хендлы, сессия, модели, диапазоны), исключения игры перехватываются.

* Опкод без результата возвращает `Result<void>`.
* Условный опкод возвращает `Result<bool>`.
* Опкод с одним выходным значением возвращает `Result<T>`: `Result<Vehicle> createCar(Model, float, float, float)`.
* Опкод с несколькими значениями возвращает структуру `asi::result::<имя>`:
  `getCharCoordinates(ped)` → `positionX`, `positionY`, `positionZ`. Если опкод ещё и условный, в структуре есть `bool result`.

```cpp
#include <asi/sdk.hpp>

asi::Task spawnNearPlayer(asi::Model model) {
    if (!asi::isModelAvailable(model).value_or(false)) co_return;
    (void)asi::requestModel(model).ok();
    while (!asi::hasModelLoaded(model).value_or(false)) {
        (void)asi::loadAllModelsNow().ok();
        co_await asi::wait(0);
    }
    asi::Ped player = asi::playerPed();
    auto place = asi::must(asi::getOffsetFromCharInWorldCoords(player, 0.0f, 5.0f, 0.5f));
    auto car = asi::createCar(model, place.X, place.Y, place.Z);
    (void)asi::markModelAsNoLongerNeeded(model).ok();
    if (!car) {
        asi::log::warn(car.error().message);
        co_return;
    }
    (void)asi::setCarHeading(*car, asi::getCharHeading(player).value_or(0.0f)).ok();
    auto blip = asi::addBlipForCar(*car);
    asi::print("машина {}, метка {}", car->raw(), blip ? blip->raw() : -1);
}

ASI_PLUGIN("GameExample", "1.0") {
    asi::lua_thread::create([]() -> asi::Task {
        co_await asi::gameReady();
        co_await spawnNearPlayer(411);
    });
}
```

### Функции MoonLoader из `game.hpp`

| Функция | Описание |
|---|---|
| `playerPed()`, `PLAYER_PED()`, `PLAYER_HANDLE` | пед игрока текущей сессии, игрок 0 |
| `getCharPointer`, `getCarPointer`, `getObjectPointer` | хендл → указатель на структуру игры |
| `getCharPointerHandle`, `getVehiclePointerHandle`, `getObjectPointerHandle` | указатель → хендл |
| `getAllChars`, `getAllVehicles`, `getAllObjects` | все сущности пулов |
| `EntitySearch`, `findAllRandomCharsInSphere`, `findAllRandomVehiclesInSphere`, `findAllRandomObjectsInSphere` | поиск в сфере |
| `processLineOfSight(from, to, options)` | луч; `std::optional<CollisionPoint>` |
| `storeClosestEntities`, `getCharInCarPassengerSeat`, `getCharPlayerIsTargeting` | ближайшие сущности, пассажиры, цель |
| `switchCarEngine`, `isCarEngineOn`, `isCarSirenOn`, `getCarNumberOfGears`, `getCarCurrentGear` | транспорт |
| `getNameOfVehicleModel`, `testCheat`, `spawnVehicleByCheating` | модели и чит-коды |
| `getTargetBlipCoordinates`, `setTargetBlipCoordinates`, `placeWaypoint`, `removeWaypoint`, `setBlipCoordinates` | метки карты |
| `convert3DCoordsToScreen`, `convert3DCoordsToScreenEx`, `convertScreenCoordsToWorld3D`, `convertWindowScreenCoordsToGameScreenCoords`, `convertGameScreenCoordsToWindowScreenCoords` | координаты |
| `getCharQuaternion`, `setCharQuaternion`, `getVehicleQuaternion`, `setVehicleQuaternion`, `getObjectQuaternion`, `setObjectQuaternion`, `convertMatrixToQuaternion`, `convertQuaternionToMatrix` | повороты |
| `printString`, `printStringNow`, `printStyledString`, `printHelpString` | текст игры (UTF-8 → кодировка игры) |
| `getScreenResolution`, `isGamePaused`, `isPauseMenuActive`, `isGameWindowForeground`, `getTimeStepValue` | состояние игры |
| `getGameVersion`, `isGameVersionOriginal`, `isGameReady` | версия и готовность |
| `getGameGlobal`, `setGameGlobal`, `getGameGlobalFloat`, `setGameGlobalFloat`, `getGameGlobalPtr` | глобальные переменные SCM |
| `getD3DDevicePtr`, `setGameKeyState`, `representFloatAsInt`, `representIntAsFloat`, `localClock`, `gameClock` | прочее |

### Прямой вызов опкодов: `asi/scm.hpp`

```cpp
#include <asi/sdk.hpp>

ASI_PLUGIN("ScmExample", "1.0") {
    asi::lua_thread::create([]() -> asi::Task {
        co_await asi::gameReady();
        auto raw = asi::scm::callOpcode(0x00A0, {asi::playerPed()}, 3);
        if (raw) asi::print("x = {}", raw->outputFloat(0));
        auto named = asi::scm::callNamed("getCharCoordinates", {asi::playerPed()});
        if (named) asi::print("значений: {}", named->outputs.size());
        asi::print("известных опкодов: {}", asi::scm::opcodeCount());
    });
}
```

`asi::ScmArg` принимает целые, `float`, `bool`, строки (UTF-8, преобразуются для игры), хендлы и модели.
`outputCount` — число выходных локальных переменных. `ScmCallResult::condition` — результат условного опкода.

## 10. Ввод

Заголовок `asi/input.hpp`. Состояние клавиш считается по сообщениям окна игры отдельно для каждого модуля.

| Функция | Описание |
|---|---|
| `isKeyDown(key)` | клавиша нажата сейчас |
| `wasKeyPressed(key)`, `isKeyJustPressed(key)` | нажата в этом кадре |
| `wasKeyReleased(key)` | отпущена в этом кадре |
| `getMousewheelDelta()` | прокрутка колеса за кадр |
| `getCursorPos()` | позиция курсора в окне |
| `showCursor(show, lockControls)` | показать системный курсор (захват ввода этим плагином) |
| `lockPlayerControl(lock)`, `isPlayerControlLocked()` | блокировка управления игроком |
| `isCursorCaptured()` | кто-то из плагинов держит курсор |
| `setVirtualKeyDown(vk, down)`, `setCharKeyDown(ch, down)` | эмуляция нажатия для игры |
| `consumeWindowMessage(game, scripts)` | только внутри `onWindowMessage` |

`key` — код виртуальной клавиши (`VK_F5`) или `asi::Key::F5`. Отслеживание включается при первом обращении к функциям
ввода; если окно игры активно, клавиши, уже зажатые в этот момент, сразу считаются нажатыми.
Захват ввода у каждого плагина свой: управление разблокируется, когда его отпустят все плагины.

Горячие клавиши, о которых легко забыть:

* SA-MP занимает F1 (справка), F4 (выбор класса), F5 (статистика сети), F6 (чат), F7 (режим чата), F8 (скриншот),
  F9 (список убийств); LuaExecutor по умолчанию открывает меню на F12;
* проверяйте `!sampIsChatInputActive() && !isSampfuncsConsoleActive()`, чтобы клавиша не срабатывала при наборе текста;
* в `onWindowMessage` автоповтор приходит повторными `WM_KEYDOWN`: пропускайте сообщения с битом 30 в `lparam`
  (`lparam & (1 << 30)`); если клавиша перехвачена, перехватывайте и её `WM_KEYUP`.

## 11. Рендер и спрайты

Заголовок `asi/render.hpp`. Рисование выполняется в `onD3DPresent`. Вызовы вне Present ставятся в очередь до ближайшего кадра.
Шрифты и текстуры переживают сброс устройства (Reset): SDK восстанавливает их сам.

```cpp
#include <asi/sdk.hpp>

#include <string>

asi::DxFont g_font;

ASI_PLUGIN("RenderExample", "1.0") {
    asi::onD3DPresent([] {
        if (!g_font) {
            auto font = asi::renderCreateFont("Arial", 12, asi::FontBold | asi::FontBorder);
            if (!font) return;
            g_font = *font;
        }
        (void)asi::renderDrawBoxWithBorder(20, 300, 240, 40, 0xC0101010, 1, 0xFF3A7BD5).ok();
        (void)asi::renderFontDrawText(g_font, "{33CCFF}AsiSDK{FFFFFF} — рендер", 30, 310, 0xFFFFFFFF).ok();
        (void)asi::renderBegin(asi::PrimitiveType::triangleList).ok();
        (void)asi::renderColor(0xFFFF8800).ok();
        (void)asi::renderVertex(30, 360).ok();
        (void)asi::renderVertex(60, 360).ok();
        (void)asi::renderVertex(45, 335).ok();
        (void)asi::renderEnd().ok();
    });
}
```

| Функция | Описание |
|---|---|
| `renderCreateFont(face, height, flags, charset)` | шрифт `DxFont`; флаги `FontBold`, `FontItalic`, `FontBorder`, `FontShadow`, `FontUnderline`, `FontStrikeout`; кодировка по умолчанию — по кодовой странице игры |
| `renderFontDrawText(font, text, x, y, color, ignoreColorTags)` | текст; `{RRGGBB}` меняет цвет |
| `renderGetFontDrawTextLength`, `renderGetFontDrawHeight`, `renderGetFontCharIndexAt`, `renderGetFontCharWidth` | измерения |
| `renderLoadTextureFromFile(path)`, `renderLoadTextureFromFileInMemory(data, size)` | текстура `DxTexture` (PNG, JPG, BMP, TGA через stb_image) |
| `renderGetTextureSize`, `renderGetTextureStruct`, `renderGetTextureSprite` | сведения о текстуре |
| `renderDrawLine`, `renderDrawBox`, `renderDrawBoxWithBorder`, `renderDrawPolygon`, `renderDrawTexture` | примитивы |
| `renderBegin`, `renderColor`, `renderVertex`, `renderSetTexCoord`, `renderBindTexture`, `renderEnd`, `renderSetRenderState` | произвольная геометрия |
| `renderReleaseFont`, `renderReleaseTexture` | ранняя очистка; иначе ресурс освобождается с последней копией или при остановке плагина |
| `loadTextureDictionary(name[, file])`, `loadSprite(name)`, `freeTextures()`, `removeTextureDictionary()`, `useRenderCommands(bool)` | спрайты TXD игры (`drawSprite` и др. — опкоды) |

Цвета — `asi::Color` в формате ARGB (`0xAARRGGBB`); `Color::fromRgba`, `Color::fromArgb(a, r, g, b)`, `toRgba()`.

## 12. Интерфейс: Dear ImGui и DXUT

Заголовок `asi/gui.hpp` (подключает `imgui/imgui.h`). ImGui поднимается при первой подписке: системный шрифт
(Segoe UI, Tahoma или Arial) с кириллицей, `imgui.ini` не создаётся. Пока ни один плагин не использует интерфейс,
SDK ничего не меняет в отрисовке игры.

```cpp
#include <asi/sdk.hpp>

bool g_open = false;
float g_value = 0.5f;
char g_text[64] = "Привет";

ASI_PLUGIN("GuiExample", "1.0") {
    asi::gui::onInitialize([] {
        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        io.MouseDrawCursor = false;

        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowRounding = 10.0f;
        style.FrameRounding = 6.0f;
        style.Colors[ImGuiCol_WindowBg] = ImVec4(0.06f, 0.06f, 0.08f, 0.94f);
    });
    asi::gui::onFrame([] {
        if (g_open) {
            if (ImGui::Begin("Окно AsiSDK", &g_open)) {
                ImGui::SliderFloat("Значение", &g_value, 0.0f, 1.0f);
                ImGui::InputText("Текст", g_text, sizeof(g_text));
                if (ImGui::Button("В журнал")) asi::print("{} {}", g_text, g_value);
            }
            ImGui::End();
            if (!g_open) (void)asi::gui::setInputCapture(false).ok();
        }
        ImGui::GetIO().MouseDrawCursor = g_open && asi::isGameWindowForeground();
    });
    asi::lua_thread::create_in_pause([]() -> asi::Task {
        while (true) {
            co_await asi::wait(0);
            if (asi::wasKeyPressed(asi::Key::F3) && !asi::sampIsChatInputActive() && !asi::isSampfuncsConsoleActive()) {
                g_open = !g_open;
                (void)asi::gui::setInputCapture(g_open).ok();
            }
        }
    });
}
```

В `gui::onInitialize` установите `ImGuiConfigFlags_NoMouseCursorChange`, чтобы Win32-бэкенд ImGui оставлял
системный курсор под управлением игры и SDK. В конце `gui::onFrame` вычисляйте `MouseDrawCursor` заново,
включая кадры с закрытым окном. Программный курсор нужен, пока интерактивное меню открыто и игра на переднем плане.
Для захвата и освобождения ввода при открытии и закрытии меню используйте `gui::setInputCapture`.

| Функция | Описание |
|---|---|
| `gui::onInitialize(init)` | разовая настройка ImGui этого ASI — стиль, шрифты (аналог `imgui.OnInitialize` из mimgui); вызывается сразу после создания контекста, до первого кадра и до сборки атласа шрифтов; если контекст уже создан — перед следующим кадром, после чего атлас шрифтов пересобирается |
| `gui::onFrame(draw, priority)` | рисовать ImGui каждый кадр; кадр ImGui общий для всех плагинов модуля |
| `gui::setInputCapture(capture, lockControls)` | курсор и ввод для окна, блокировка управления игроком |
| `gui::inputCaptured()`, `gui::context()`, `gui::ready()` | состояние |
| `dxutCreateDialog`, `dxutAddButton`, `dxutAddCheckbox`, `dxutAddEditbox`, `dxutAddStatic`, `dxutAddListbox`, `dxutAddSlider`, `dxutPopEvent`, ... | совместимые с MoonLoader диалоги DXUT, отрисованные через ImGui; полный список — в приложении |

Перенос скрипта mimgui (полный пример — `examples\10_lovlya_simok`):

| mimgui (Lua) | AsiSDK (C++) |
|---|---|
| `imgui.OnInitialize(f)` | `asi::gui::onInitialize(f)` |
| `imgui.OnFrame(cond, draw)` | `asi::gui::onFrame(draw)` и `if (!cond) return;` в начале `draw` |
| курсор окна mimgui (`HideCursor = false`, `LockPlayer = false`) | `asi::gui::setInputCapture(true, false)` при открытии окна, `setInputCapture(false)` при закрытии |
| `imgui.new.bool(false)`, `imgui.new.char[512]("")`, `imgui.new.float[1](0.5)` | `bool`, `char[512]`, `float` |
| `u8("текст")` | не нужен: исходники в UTF-8 (`/utf-8`), ImGui принимает UTF-8 |
| `imgui.PushStyleVarFloat`, `imgui.PushStyleVarVec2` | `ImGui::PushStyleVar(ImGuiStyleVar_..., value)` со значением `float` или `ImVec2` |
| `imgui.BeginChild(id, size, true)` | `ImGui::BeginChild(id, size, ImGuiChildFlags_Borders)` |
| `imgui.WindowFlags.A + imgui.WindowFlags.B` | `ImGuiWindowFlags_A \| ImGuiWindowFlags_B` |
| `imgui.GetIO().IniFilename = nil` | уже сделано SDK |

Контекст ImGui, стиль и шрифты общие для всех плагинов одного ASI и отдельные у каждого ASI.

## 13. Звук

Заголовок `asi/audio.hpp`. Встроенный miniaudio: MP3, WAV, FLAC и OGG Vorbis без BASS.

```cpp
#include <asi/sdk.hpp>

asi::AudioStream g_music;

ASI_PLUGIN("AudioExample", "1.0") {
    asi::lua_thread::create([]() -> asi::Task {
        co_await asi::gameReady();
        auto file = asi::moduleDirectory() / L"AudioExample" / L"music.mp3";
        if (!asi::doesFileExist(file)) co_return;
        auto stream = asi::load3dAudioStream(file);
        if (!stream) {
            asi::log::warn(stream.error().message);
            co_return;
        }
        g_music = *stream;
        (void)asi::setAudioStreamLooped(g_music, true).ok();
        (void)asi::setAudioStreamVolume(g_music, 0.5f).ok();
        (void)asi::setPlay3dAudioStreamAtChar(g_music, asi::playerPed()).ok();
        (void)asi::setAudioStreamState(g_music, asi::AudioCommand::play).ok();
        auto length = asi::getAudioStreamLength(g_music);
        if (length) asi::print("длительность {:.1f} с", *length);
    });
}
```

| Функция | Описание |
|---|---|
| `loadAudioStream(path)`, `loadAudioStream(url)`, `loadAudioStreamFromMemory(data, size)` | 2D-поток (`AudioStream`, данные из памяти копируются) |
| `load3dAudioStream(...)`, `load3dAudioStreamFromMemory(...)` | 3D-поток |
| `setAudioStreamState(stream, AudioCommand::play/pause/resume/stop)`, `getAudioStreamState` | управление; `AudioState::playing/paused/stopped` |
| `getAudioStreamLength`, `getAudioStreamVolume`, `setAudioStreamVolume`, `setAudioStreamLooped` | свойства |
| `setPlay3dAudioStreamAtCoordinates`, `setPlay3dAudioStreamAtChar`, `setPlay3dAudioStreamAtCar`, `setPlay3dAudioStreamAtObject` | позиция 3D-потока |
| `releaseAudioStream(stream)` | освободить сразу; все копии `AudioStream` становятся недействительными |

## 14. SA-MP

Заголовок `asi/samp.hpp`. Профиль клиента определяется по сборке DLL: 0.3.7 R1, R2, R3, R4, R4-2, R5.

```cpp
#include <asi/sdk.hpp>

const char* yesNo(bool value) { return value ? "да" : "нет"; }

ASI_PLUGIN("SampExample", "1.0") {
    (void)asi::samp::setClientModule(L"samp.dll").ok();
    asi::lua_thread::create([]() -> asi::Task {
        auto status = asi::samp::status();
        asi::print("DLL загружена: {}, профиль: {} ({})", yesNo(status.moduleLoaded), status.profileName, yesNo(status.profileRecognized));
        co_await asi::sampReady();
        co_await asi::sampConnected();
        (void)asi::sampAddChatMessage(u8"Подключено к серверу", 0xFF99FF99).ok();
        auto name = asi::sampGetCurrentServerName();
        if (name) asi::print("сервер: {}", *name);
        co_await asi::playerSpawned();
        auto id = asi::sampGetPlayerIdByCharHandle(asi::playerPed());
        if (id) asi::print("мой ID: {}", id->value);
        auto dialog = asi::sampShowDialog(1000, "Заголовок", "Текст", "OK", "Отмена", asi::samp::DialogStyle::messageBox);
        if (!dialog) asi::log::warn(dialog.error().message);
    });
}
```

* `samp::status()` разделяет этапы: `moduleLoaded` (DLL в процессе), `profileRecognized`/`profile`/`profileName`
  (поддерживаемая сборка), `objectsReady` (созданы объекты клиента), `connected`, `spawned`.
* `samp::setClientModule(L"azmp.dll")` — для клиентов с другим именем DLL. Вызовите в начале плагина.
  Имя общее для всех модулей процесса; если другой плагин уже выбрал иное имя, возвращается `Errc::conflict`.
* `isSampLoaded()`, `isSampAvailable()`, `isSampConnected()`, `isLocalPlayerSpawned()`, `isSampfuncsLoaded()`, `sampGetBase()`.
* Чат: `sampAddChatMessage`, `sampSendChat`, `sampProcessChatInput`, `sampGetChatString`, `sampSetChatString`,
  `sampSetChatInputText`, `sampGetChatInputText`, `sampSetChatInputEnabled`, `sampIsChatInputActive`, `sampIsChatVisible`,
  `sampGetChatDisplayMode`, `sampSetChatDisplayMode`.
* Команды: `sampRegisterChatCommand(name, handler)` возвращает `Result<Subscription>` (отписка снимает команду),
  `sampUnregisterChatCommand`, `sampIsChatCommandDefined`, `sampSetClientCommandDescription`.
  Имена команд общие для всех ASI; аргументы приходят в UTF-8.
* Игроки, транспорт, объекты, пикапы: `sampGetCharHandleBySampPlayerId`, `sampGetPlayerIdByCharHandle`,
  `sampGetCarHandleBySampVehicleId`, `sampGetVehicleIdByCarHandle`, `sampGetObjectHandleBySampId`,
  `sampGetPickupHandleBySampId`, `sampGetPlayerNickname`, `sampGetPlayerColor`, `sampGetPlayerHealth`,
  `sampGetPlayerArmor`, `sampGetPlayerPing`, `sampGetPlayerScore`, `sampIsPlayerConnected`, `sampIsPlayerNpc`,
  `sampIsPlayerPaused`, `sampGetMaxPlayerId`, `sampGetPlayerCount`, `sampGetStreamedOutPlayerPos`.
* Диалоги: `sampShowDialog`, `sampHasDialogRespond`, `sampCloseCurrentDialogWithButton`, `sampIsDialogActive`,
  `sampGetCurrentDialogId`, `sampGetDialogText`, `sampGetDialogCaption`, `sampGetCurrentDialogListItem`,
  `sampSetCurrentDialogListItem`, `sampGetCurrentDialogEditboxText`, `sampSetCurrentDialogEditboxText`,
  `sampSetDialogClientside`, `sampGetListboxItemsCount`, `sampGetListboxItemText`.
* Текстдравы, 3D-тексты, курсор, табло, синхронизация (`sampStorePlayer*Data`, `sampSend*Data`, `sampForce*Sync`),
  отправка RPC-действий (`sampSend*`), указатели на структуры клиента (`sampGet*Ptr`) — полный список в приложении.

## 15. Сеть: пакеты и RPC

Заголовок `asi/net.hpp`. Обработчик получает `NetMessage&` и возвращает `HookDecision::pass` или `HookDecision::block`.
Обработчики всех ASI вызываются по приоритету (больше — раньше). `block` останавливает цепочку: пакет не доходит
ни до игры (входящий), ни до сервера (исходящий), ни до обработчиков с меньшим приоритетом.

```cpp
#include <asi/sdk.hpp>

#include <optional>
#include <string>

constexpr int kRpcClientMessage = 93;

asi::net::BitStream makeClientMessage(const std::string& text, std::uint32_t color) {
    asi::net::BitStream stream;
    std::string bytes = asi::Text(text).toGame();
    (void)stream.writeUInt32(color).ok();
    (void)stream.writeUInt32(static_cast<std::uint32_t>(bytes.size())).ok();
    (void)stream.writeString(bytes).ok();
    return stream;
}

ASI_PLUGIN("NetExample", "1.0") {
    asi::net::onReceiveRpc(kRpcClientMessage, [](asi::net::NetMessage& message) {
        auto view = message.payload();
        auto color = view.readUInt32();
        auto length = view.readUInt32();
        if (!color || !length || *length > 4096) return asi::HookDecision::pass;
        auto text = view.readText(*length);
        if (!text) return asi::HookDecision::pass;
        if (text->find("реклама") != std::string::npos) return asi::HookDecision::block;
        (void)message.replace(makeClientMessage("[сервер] " + *text, *color)).ok();
        return asi::HookDecision::pass;
    }, 100);

    asi::net::onSendPacket([](asi::net::NetMessage& message) {
        if (message.id() == 207) message.setPriority(static_cast<int>(asi::net::PacketPriority::high));
        return asi::HookDecision::pass;
    });

    asi::lua_thread::create([]() -> asi::Task {
        co_await asi::sampReady();
        (void)asi::raknetEmulRpcReceiveBitStream(kRpcClientMessage, makeClientMessage("локальное сообщение", 0xFFFFAA00)).ok();
    });
}
```

| API | Описание |
|---|---|
| `net::onReceivePacket/onReceiveRpc/onSendPacket/onSendRpc([id,] handler, priority)` | хуки; без `id` — все сообщения |
| `NetMessage::id()`, `setId()`, `payload()` | ID и данные только для чтения (`BitStreamView`, действительны только внутри обработчика) |
| `NetMessage::copy()` | копия данных (`BitStream`) для хранения после обработчика |
| `NetMessage::replace(stream)` | заменить данные; следующие обработчики и игра увидят новые |
| `priority`, `reliability`, `channel`, `shiftTimestamp` и сеттеры | параметры отправки |
| `net::insideNetworkHook()` | вызов происходит внутри сетевого обработчика |
| `BitStream`, `BitStreamView` | чтение и запись: `read<T>`, `readInt8..readFloat`, `readText` (кодировка игры → UTF-8), `readBytesAsString` (байты как есть), `decodeString`/`encodeString` (сжатие SA-MP), `write*`, `writeText`, смещения |
| `raknetSendRpc(Ex)`, `raknetSendBitStream(Ex)` | отправка на сервер; проходит через исходящие хуки всех плагинов |
| `raknetEmulRpcReceiveBitStream`, `raknetEmulPacketReceiveBitStream` | эмуляция входящего; проходит через входящие хуки всех плагинов |
| `raknetGetRpcName`, `raknetGetPacketName` | имена |
| `raknetNewBitStream`, `raknetBitStream*` | функции в стиле MoonLoader поверх `BitStream` |

Данные входящего пакета включают байт ID пакета; данные RPC — только параметры. Отправка или эмуляция изнутри
сетевого обработчика идёт мимо хуков, поэтому рекурсии не возникает.

## 16. SAMPFUNCS, SCM-потоки, CLEO

Заголовок `asi/sampfuncs.hpp`. Работает без SAMPFUNCS и без CLEO: консоль и переменные хранятся в брокере SDK.

```cpp
#include <asi/sdk.hpp>

#include <string>

ASI_PLUGIN("SampfuncsExample", "1.0") {
    auto command = asi::sampfuncsRegisterConsoleCommand("example.echo", [](std::string_view arguments) {
        asi::sampfuncsLog("echo: " + std::string(arguments));
    });
    if (!command) asi::log::warn(command.error().message);
    (void)asi::setSampfuncsConsoleCommandDescription("example.echo", "повторить текст").ok();
    (void)asi::runSampfuncsConsoleCommand("example.echo привет").ok();

    (void)asi::setSampfuncsGlobalVar("example.counter", 1).ok();
    auto counter = asi::getSampfuncsGlobalVar("example.counter");
    if (counter) asi::print("counter = {}", *counter);

    (void)asi::setCleoSharedVar(10, 42).ok();
    asi::print("shared[10] = {}", asi::getCleoSharedVar(10).value_or(-1));
}
```

| API | Описание |
|---|---|
| `sampfuncsRegisterConsoleCommand(name, handler)` | `Result<Subscription>`; имя без пробелов, регистр не важен |
| `runSampfuncsConsoleCommand(line)` | `имя аргументы`; обработчик вызывается в игровом потоке |
| `sampfuncsUnregisterConsoleCommand`, `isSampfuncsConsoleCommandDefined`, `setSampfuncsConsoleCommandDescription`, `listSampfuncsConsoleCommands` | управление |
| `isSampfuncsConsoleActive`, `setSampfuncsConsoleActive(bool)` | флаг «консоль открыта»; SDK консоль не рисует — флаг выставляет плагин-консоль |
| `setSampfuncsGlobalVar`, `getSampfuncsGlobalVar`, `isSampfuncsGlobalVarDefined`, `getSampfuncsGlobalVarAccessForThread` | общие для всех ASI целые переменные |
| `sampfuncsLog(text)` | запись в журнал плагина |
| `createScmThreadAtPointer(code, locals)` | SCM-поток на байт-коде в памяти (только при загруженном мире, иначе `Errc::not_ready`); отрицательные переходы — от начала кода; память с кодом должна жить, пока поток работает; поток удаляется при остановке плагина |
| `setScmThreadLocalVar`, `getScmThreadLocalVar`, `getScmThreadLocalFloat` | локальные переменные (для миссий — переменные миссии) |
| `pauseScmThread`, `resumeScmThread`, `restartScmThread`, `destroyScmThread`, `getScmThreadStructNamed` | управление потоками |
| `getCleoLibraryVersion()` | версия CLEO; `Errc::not_found`, если CLEO не загружен |
| `setCleoSharedVar`, `getCleoSharedVar` | с CLEO — опкоды 0AB3/0AB4, без CLEO — общий массив 1024 значений в брокере |
| `startNewCustomScript(path, args)`, `launchCustomMission(path, args)` | требуют CLEO 4+; без него `Errc::unsupported` |

`asi::ScmLocal` принимает `int`, `float`, `bool`, хендлы и модели.

## 17. Память и нативные вызовы

Заголовок `asi/memory.hpp`. Каждый доступ защищён SEH: неверный адрес даёт `Errc::native_failure`, а не падение игры.

```cpp
#include <asi/sdk.hpp>

int __cdecl add(int a, int b) { return a + b; }
float __cdecl half(int value) { return value / 2.0f; }

ASI_PLUGIN("MemoryExample", "1.0") {
    auto money = asi::memory::getint32(0xB7CE50);
    if (money) asi::print("деньги: {}", *money);
    auto bytes = asi::memory::tohex(0x53ECBD, 5);
    if (bytes) asi::print("код: {}", *bytes);

    auto block = asi::allocateMemory(16);
    if (block) {
        auto address = reinterpret_cast<std::uintptr_t>(*block);
        (void)asi::memory::setfloat(address, 1.5f).ok();
        asi::print("float: {}", asi::memory::getfloat(address).value_or(0));
        asi::freeMemory(*block);
    }

    auto sum = asi::callFunction(reinterpret_cast<std::uintptr_t>(&add), 2, 2, {2, 3});
    auto value = asi::callFunctionFloat(reinterpret_cast<std::uintptr_t>(&half), {9});
    auto native = asi::callNative(reinterpret_cast<std::uintptr_t>(&half), {asi::nativeArgument(7)});
    auto popped = asi::popFloat();
    asi::print("{} {} {} {}", sum.value_or(0), value.value_or(0), native ? native->eax : 0, popped.value_or(0));
}
```

| API | Описание |
|---|---|
| `memory::getint8..getdouble`, `setint8..setdouble`, `get<T>`, `set<T>` | чтение и запись типов; `unprotect = true` временно снимает защиту страницы |
| `memory::read(address, size)`, `write(address, value, size)` | 1–8 байт со знаковым расширением |
| `memory::copy`, `fill`, `compare`, `tostring`, `tohex`, `hex2bin` | блоки памяти |
| `memory::unprotect`, `protect`, `strptr` | защита страниц, адрес строки |
| `readMemory`, `writeMemory`, `getStructElement`, `setStructElement`, `getStructFloatElement`, `setStructFloatElement` | имена MoonLoader |
| `allocateMemory`, `freeMemory` | выделение памяти (обнулённой) |
| `callFunction(address, params, pop, args)`, `callMethod(address, this, params, pop, args)` | cdecl/stdcall и thiscall; `params` должно совпадать с числом аргументов |
| `callNative(address, args, convention, this)` | `NativeCallResult{eax, st0, hasFloat}` |
| `callFunctionFloat(...)` | функция, возвращающая `float`/`double` на стеке FPU |
| `popFloat()` | значение FPU, оставленное последним вызовом в этом потоке (`Errc::not_found`, если его нет) |
| `nativeArgument(value)` | упаковать `float`, указатель или целое в 32-битный аргумент |

## 18. Файлы, GXT, буфер обмена, DLL, загрузка

Заголовок `asi/system.hpp`. Пути — `std::filesystem::path` (Unicode).

```cpp
#include <asi/sdk.hpp>

ASI_PLUGIN("SystemExample", "1.0") {
    auto folder = asi::moduleDirectory() / L"SystemExample";
    (void)asi::createDirectory(folder).ok();
    if (auto search = asi::findFirstFile(folder / L"*.txt")) {
        asi::FileSearch files = std::move(*search);
        do asi::print("файл: {}", asi::text::narrow(files.current()));
        while (files.next());
    }

    auto key = asi::setFreeGxtEntry(u8"Мой текст");
    if (key) (void)asi::printStringNow(*key, 1000).ok();
    (void)asi::setGxtEntry("MYKEY", "Своя запись").ok();

    auto clipboard = asi::getClipboardText();
    if (clipboard) asi::print("буфер: {}", *clipboard);

    auto download = asi::downloadUrlToFile("https://example.org/file.txt", folder / L"file.txt", [](const asi::DownloadProgress& progress) {
        if (progress.status == asi::DownloadStatus::finished) asi::print("загружено");
        if (progress.status == asi::DownloadStatus::failed) asi::print("ошибка: {}", progress.error);
    });
    if (!download) asi::log::warn(download.error().message);
}
```

| API | Описание |
|---|---|
| `doesFileExist`, `doesDirectoryExist`, `createDirectory`, `getFolderPath(csidl)` | файловая система |
| `findFirstFile(mask)` → `FileSearch` (`current()`, `next()`, `close()`), `findNextFile`, `findClose` | перечисление файлов (RAII) |
| `setGxtEntry(key, text)`, `setFreeGxtEntry(text)` → ключ, `getFreeGxtKey()`, `getGxtText(key)`, `clearGxtEntry(key)` | свои строки GXT (ключ до 7 символов); записи плагина удаляются при его остановке |
| `setClipboardText`, `getClipboardText` | буфер обмена (Unicode) |
| `loadDynamicLibrary`, `freeDynamicLibrary`, `getDynamicLibraryProcedure`, `getModuleHandle`, `getModuleProcAddress` | DLL |
| `downloadUrlToFile(url, file, callback)` → ID, `cancelDownload(id)` | загрузка по HTTP(S) в фоне; колбэк прогресса вызывается в игровом потоке |
| `isCleoLoaded()`, `reloadScripts()` | прочее; `reloadScripts` перезапускает плагины своего модуля |

## 19. JSON и INI

Заголовки `asi/json.hpp`, `asi/ini.hpp`. Работают в любом потоке.

```cpp
#include <asi/sdk.hpp>

ASI_PLUGIN("DataExample", "1.0") {
    auto defaults = asi::json::Value::object();
    defaults["main"]["name"] = "Игрок";
    defaults["main"]["volume"] = 0.8;
    defaults["main"]["enabled"] = true;

    auto config = asi::inicfg::load(defaults, L"DataExample");
    if (!config) return;
    (*config)["main"]["launches"] = (*config)["main"]["launches"].asInteger() + 1;
    (void)asi::inicfg::save(*config, L"DataExample").ok();

    auto state = asi::json::Value::object();
    state["list"] = asi::json::Value::array({1, 2, "три"});
    state["nested"]["ok"] = true;
    std::string text = asi::json::encode(state, {true, 2, true});
    auto parsed = asi::json::decode(text);
    if (parsed && parsed->contains("list")) asi::print("элементов: {}", (*parsed)["list"].size());
    (void)asi::json::save((asi::moduleDirectory() / L"DataExample.json").wstring(), state).ok();
}
```

* `json::Value` — null, bool, число (`double`), строка (UTF-8), массив, объект. `operator[]` создаёт объект или поле
  по ключу; для константных значений используйте `find(key)`. `asBool`, `asNumber`, `asInteger`, `asString` принимают
  значение по умолчанию.
* `json::encode(value, {pretty, indent, sortKeys})`, `json::decode(text)` (`Errc::parse_error` с позицией),
  `json::load(path)`, `json::save(path, value, options)`. Запись атомарная (через временный файл).
* `inicfg::load(defaults, name)` читает `<папка модуля>\config\<name>.ini` (имя по умолчанию — имя плагина),
  добавляет недостающие значения из `defaults`. Файл может быть в UTF-8 или в кодировке игры.
* `inicfg::save(config, name, Encoding::utf8 | Encoding::gameCodePage)`, `inicfg::parse`, `inicfg::serialize`,
  `inicfg::resolve`, `inicfg::defaultPath`.

## 20. Соответствие MoonLoader и AsiSDK

| MoonLoader (Lua) | AsiSDK (C++) |
|---|---|
| `function main() ... end` | `ASI_PLUGIN("Имя", "1.0") { ... }` или `ASI_PLUGIN_TASK` |
| `wait(ms)` | `co_await asi::wait(ms)` внутри `asi::Task` |
| `lua_thread.create(f, ...)` | `asi::lua_thread::create(f, ...)` → `TaskHandle` |
| `thread:run()`, `thread:terminate()`, `thread:status()`, `thread.dead`, `thread.work_in_pause` | `run()`, `terminate()`, `statusName()`, `dead()`, `workInPause()/setWorkInPause()` |
| `local result, x, y, z = getCharCoordinates(ped)` | `auto pos = asi::getCharCoordinates(ped); if (pos) pos->positionX` |
| `result, car = ...` (условные функции) | `Result<bool>` или структура с `bool result` |
| `PLAYER_PED` | `asi::playerPed()` (всегда актуален для сессии) |
| `isSampAvailable()` / `isSampLoaded()` | те же имена |
| `sampRegisterChatCommand(name, f)` | то же имя; `Result<Subscription>` |
| `addEventHandler('onWindowMessage', f)` | `asi::onWindowMessage(f)` или `asi::addEventHandler(asi::event::onWindowMessage, f)` |
| `function onReceiveRpc(id, bs)` (SAMP.Lua) | `asi::net::onReceiveRpc(id, handler)` → `HookDecision` |
| `function onReceivePacket(id, bs)` | `asi::net::onReceivePacket(id, handler)`; `message.payload()` — копия для чтения, первый байт — ID пакета; сбрасывать указатель чтения не нужно |
| `raknetNewBitStream()` | `asi::net::BitStream` (RAII) |
| `inicfg.load(def, name)` | `asi::inicfg::load(def, name)` |
| `decodeJson`, `encodeJson` | `asi::json::decode`, `asi::json::encode` (или `decodeJson`, `encodeJson`) |
| `memory.getint32(addr)` | `asi::memory::getint32(addr)` |
| `script.this`, `thisScript()` | `asi::thisScript()` |
| `import`, `EXPORTS` | `asi::importExport`, `asi::importFunction<Fn>`, `asi::publishExport` |
| `encoding` (u8:decode) | `asi::text`, `asi::Text` (UTF-8 везде) |
| `imgui` (mimgui) | Dear ImGui напрямую (`ImGui::...`) через `asi::gui::onFrame` и `asi::gui::onInitialize` (раздел 12) |
| `ffi`, `bit`, `string`, `table`, `os`, `io` | стандартная библиотека C++ и прямой доступ к памяти |

Полная таблица соответствия всех 2233 записей каталога MoonLoader (функция, тип, реализация, владение, поток,
ограничения, статус) поставляется отдельно от SDK.

## 21. Ограничения

* Поддерживается только GTA SA 1.0 US. На других версиях функции игры возвращают `Errc::unsupported`, плагин при этом не падает.
* `startNewCustomScript` и `launchCustomMission` требуют загруженного CLEO 4 или новее.
* SDK не рисует консоль SAMPFUNCS; консольные команды можно вызывать программно или из своей консоли на ImGui.
* Модули SDK не выгружаются до конца процесса (защита от висячих хуков).
* Плагин в Debug-конфигурации собрать нельзя: библиотека поставляется только как Release `/MT`.
* Заставка AsiSDK не показывается вместе с оригинальным LuaExecutor: её рисует LuaExecutor (раздел 4).

## 22. Сборка примеров из репозитория

1. Скачайте `AsiSDK-1.1.0.zip` со страницы релиза и распакуйте его в папку `sdk\` в корне репозитория, рядом с
   `examples\`: должны получиться `sdk\include`, `sdk\lib\AsiSDK.lib` и `sdk\cmake\AsiSDK.cmake`.
2. Запустите `build.cmd` в папке нужного примера. Готовый ASI появится в `bin\` этого примера.

`build.cmd` находит Visual Studio через vswhere, настраивает окружение x86 и собирает пример через CMake и Ninja
(каталог сборки можно задать переменной `ASI_BUILD_ROOT`). Каждый шаг проверяется по коду выхода.

В [каталоге примеров](../examples/README.md) приведён полный список из 31 проекта, включая
[переносы Lua-скриптов](../examples/README.md#переносы-lua-скриптов).

## 23. Приложение: все объявления

Объявления сгенерированы из заголовков этой версии SDK (`include/asi`). Внутренние пространства имён `detail` опущены.

### Точка входа — `asi/sdk.hpp`

```cpp
#if !defined(_MSC_VER) || !defined(_M_IX86)
#error "AsiSDK targets Windows x86 with MSVC"
#endif
#if !defined(_MT) || defined(_DLL)
#error "AsiSDK.lib uses the static CRT: compile the plugin with /MT"
#endif
#if defined(_DEBUG)
#error "AsiSDK.lib is a Release library: build the plugin in Release (/MT, no _DEBUG)"
#endif
#if _MSVC_LANG < 202002L
#error "AsiSDK requires C++20 (/std:c++20)"
#endif

#pragma detect_mismatch("AsiSDK_ABI", "1.0-mt-release")
```

### Плагин, метаданные, журнал, экспорт — `asi/plugin.hpp`

```cpp
namespace asi {

;

int __stdcall dllMain(void* instance, unsigned long reason, void* reserved, const PluginDescriptor* descriptor) noexcept;

}

enum class PluginState { loading, running, frozen, stopping, stopped, failed };

struct PluginInfo {
    std::uint32_t id = 0;
    std::uint32_t moduleId = 0;
    std::string name;
    std::string version;
    std::string description;
    std::string url;
    std::vector<std::string> authors;
    std::vector<std::string> dependencies;
    std::vector<std::string> properties;
    int versionNumber = 0;
    std::wstring path;
    PluginState state = PluginState::loading;
    bool frozen = false;
    bool dead = false;
    bool local = false;

    std::wstring directory() const { return std::filesystem::path(path).parent_path().wstring(); }
    std::wstring filename() const { return std::filesystem::path(path).filename().wstring(); }
};

class Plugin {
public:
    Plugin() = default;
    explicit Plugin(std::uint32_t id) noexcept : id_(id) {}

    std::uint32_t id() const noexcept { return id_; }
    bool valid() const noexcept { return id_ != 0; }
    std::optional<PluginInfo> info() const;
    std::string name() const;
    std::string version() const;
    std::wstring path() const;
    std::wstring directory() const;
    bool frozen() const;
    bool dead() const;
    bool isLocal() const;

    Result<void> pause();
    Result<void> resume();
    Result<void> unload();
    Result<void> reload();
    bool operator==(const Plugin& other) const noexcept { return id_ == other.id_; }

private:
    std::uint32_t id_ = 0;
};

Plugin thisPlugin();
inline Plugin thisScript() { return thisPlugin(); }
std::vector<PluginInfo> listPlugins();
std::optional<Plugin> findPlugin(std::string_view name);
std::optional<Plugin> getPlugin(std::uint32_t id);

void script_name(Text name);
void script_description(Text description);
void script_version(Text version);
void script_version_number(int version);
void script_url(Text url);
void script_author(Text author);
void script_authors(std::initializer_list<Text> authors);
void script_dependencies(std::initializer_list<Text> names);
void script_properties(std::initializer_list<Text> properties);
Result<void> script_moonloader(int requiredVersion);
int getMoonloaderVersion() noexcept;
int sdkVersion() noexcept;

std::filesystem::path moduleDirectory();
std::filesystem::path modulePath();
std::filesystem::path gameDirectory();
std::filesystem::path getWorkingDirectory();
inline std::filesystem::path getGameDirectory() { return gameDirectory(); }

enum class LogLevel { debug = 1, info = 2, warning = 3, error = 4, script = 5, system = 6 };

namespace log {
void write(LogLevel level, std::string_view message);
inline void debug(std::string_view message) { write(LogLevel::debug, message); }
inline void info(std::string_view message) { write(LogLevel::info, message); }
inline void warn(std::string_view message) { write(LogLevel::warning, message); }
inline void error(std::string_view message) { write(LogLevel::error, message); }
std::filesystem::path file();
}

inline void print(std::string_view message) { log::write(LogLevel::script, message); }
inline void print(const char8_t* message) { log::write(LogLevel::script, Text(message).view()); }
template <typename... Args>
void print(std::format_string<Args...> pattern, Args&&... args) {
    log::write(LogLevel::script, std::format(pattern, std::forward<Args>(args)...));
}

Result<void> publishExport(std::string_view name, void* pointer);
Result<void*> importExport(std::string_view name);
template <typename Fn>
Result<Fn> importFunction(std::string_view name) {
    auto pointer = importExport(name);
    if (!pointer) return pointer.error();
    return reinterpret_cast<Fn>(*pointer);
}

}

#define ASI_PLUGIN(NAME, VERSION)                                                                                      \
    static void asiPluginEntryPoint();                                                                                 \
    static const ::asi::detail::PluginDescriptor asiPluginDescriptor{NAME, VERSION, &asiPluginEntryPoint, nullptr};    \
    extern "C" int __stdcall DllMain(void* instance, unsigned long reason, void* reserved) {                           \
        return ::asi::detail::dllMain(instance, reason, reserved, &asiPluginDescriptor);                               \
    }                                                                                                                  \
    static void asiPluginEntryPoint()

#define ASI_PLUGIN_TASK(NAME, VERSION)                                                                                 \
    static ::asi::Task asiPluginTaskEntryPoint();                                                                      \
    static const ::asi::detail::PluginDescriptor asiPluginDescriptor{NAME, VERSION, nullptr, &asiPluginTaskEntryPoint}; \
    extern "C" int __stdcall DllMain(void* instance, unsigned long reason, void* reserved) {                           \
        return ::asi::detail::dllMain(instance, reason, reserved, &asiPluginDescriptor);                               \
    }                                                                                                                  \
    static ::asi::Task asiPluginTaskEntryPoint()
```

### Задачи и потоки — `asi/task.hpp`

```cpp
namespace asi {

class Task;

;

}

class [[nodiscard]] Task {
public:
    struct promise_type {
        detail::TaskState* state = nullptr;
        std::coroutine_handle<> continuation;
        std::exception_ptr error;

        Task get_return_object() noexcept { return Task(std::coroutine_handle<promise_type>::from_promise(*this)); }
        std::suspend_always initial_suspend() noexcept { return {}; }
        struct FinalAwaiter {
            bool await_ready() const noexcept { return false; }
            std::coroutine_handle<> await_suspend(std::coroutine_handle<promise_type> handle) noexcept {
                auto& promise = handle.promise();
                if (promise.continuation) {
                    detail::bindCurrent(promise.state, promise.continuation);
                    return promise.continuation;
                }
                return std::noop_coroutine();
            }
            void await_resume() const noexcept {}
        };
        FinalAwaiter final_suspend() noexcept { return {}; }
        void return_void() noexcept {}
        void unhandled_exception() noexcept { error = std::current_exception(); }
    };

    using Handle = std::coroutine_handle<promise_type>;

    Task() = default;
    Task(const Task&) = delete;
    Task& operator=(const Task&) = delete;
    Task(Task&& other) noexcept : handle_(std::exchange(other.handle_, {})) {}
    Task& operator=(Task&& other) noexcept {
        if (this != &other) {
            reset();
            handle_ = std::exchange(other.handle_, {});
        }
        return *this;
    }
    ~Task() { reset(); }

    bool valid() const noexcept { return static_cast<bool>(handle_); }
    Handle release() noexcept { return std::exchange(handle_, {}); }

    struct Awaiter {
        Handle child;
        bool await_ready() const noexcept { return !child || child.done(); }
        template <typename Promise>
        std::coroutine_handle<> await_suspend(std::coroutine_handle<Promise> parent) noexcept {
            static_assert(std::is_same_v<Promise, promise_type>, "asi::Task can only be awaited from another asi::Task");
            child.promise().state = parent.promise().state;
            child.promise().continuation = parent;
            detail::bindCurrent(parent.promise().state, child);
            return child;
        }
        void await_resume() const {
            if (child && child.promise().error) std::rethrow_exception(child.promise().error);
        }
    };

    Awaiter operator co_await() & noexcept { return Awaiter{handle_}; }
    Awaiter operator co_await() && noexcept { return Awaiter{handle_}; }

private:
    explicit Task(Handle handle) noexcept : handle_(handle) {}
    void reset() noexcept {
        if (handle_) {
            handle_.destroy();
            handle_ = {};
        }
    }
    Handle handle_;
};

enum class TaskStatus { suspended, running, yielded, parked, dead };

class TaskHandle {
public:
    TaskHandle() = default;
    explicit TaskHandle(std::shared_ptr<detail::TaskState> state) noexcept : state_(std::move(state)) {}

    bool valid() const noexcept { return static_cast<bool>(state_); }
    explicit operator bool() const noexcept { return valid(); }
    std::uint64_t id() const noexcept;
    TaskStatus status() const noexcept;
    const char* statusName() const noexcept;
    bool dead() const noexcept;
    bool finished() const noexcept;
    Result<void> run();
    void terminate() noexcept;
    bool workInPause() const noexcept;
    void setWorkInPause(bool enabled) noexcept;
    std::optional<std::string> failure() const;
    bool restartable() const noexcept;
    bool operator==(const TaskHandle& other) const noexcept { return state_ == other.state_; }

private:
    std::shared_ptr<detail::TaskState> state_;
};

;

template <typename F, typename... A>
std::unique_ptr<TaskBody> makeBody(F&& fn, A&&... args) {
    using Body = TaskBodyImpl<std::decay_t<F>, std::tuple<std::decay_t<A>...>>;
    return std::make_unique<Body>(std::forward<F>(fn), std::forward<A>(args)...);
}

}

namespace lua_thread {

template <typename F, typename... A>
TaskHandle create(F&& fn, A&&... args) {
    return detail::spawn(detail::makeBody(std::forward<F>(fn), std::forward<A>(args)...), true, false);
}

template <typename F, typename... A>
TaskHandle create_suspended(F&& fn, A&&... args) {
    return detail::spawn(detail::makeBody(std::forward<F>(fn), std::forward<A>(args)...), false, false);
}

template <typename F, typename... A>
TaskHandle create_in_pause(F&& fn, A&&... args) {
    return detail::spawn(detail::makeBody(std::forward<F>(fn), std::forward<A>(args)...), true, true);
}

}

TaskHandle currentTask() noexcept;
bool isGameThread() noexcept;

inline constexpr std::int64_t kWaitForever = -1;
inline constexpr std::int64_t kMaxWaitMilliseconds = 1000ll * 60 * 60 * 24 * 365 * 100;

class WaitAwaiter {
public:
    explicit WaitAwaiter(std::int64_t milliseconds) noexcept : milliseconds_(milliseconds) {}
    bool await_ready() const noexcept { return invalid(); }
    template <typename Promise>
    void await_suspend(std::coroutine_handle<Promise> handle) noexcept {
        static_assert(std::is_same_v<Promise, Task::promise_type>, "asi::wait can only be awaited inside an asi::Task coroutine");
        detail::suspendForWait(handle.promise().state, handle, milliseconds_);
    }
    void await_resume() const {
        if (invalid()) throw Exception(makeError(Errc::invalid_argument, "wait duration must be -1 (forever) or 0.." + std::to_string(kMaxWaitMilliseconds) + " milliseconds"));
    }

private:
    bool invalid() const noexcept { return milliseconds_ < -1 || milliseconds_ > kMaxWaitMilliseconds; }
    std::int64_t milliseconds_;
};

inline WaitAwaiter wait(std::chrono::milliseconds duration) noexcept { return WaitAwaiter(duration.count()); }
inline WaitAwaiter wait(int milliseconds) noexcept { return WaitAwaiter(milliseconds); }
inline WaitAwaiter wait(long long milliseconds) noexcept { return WaitAwaiter(milliseconds); }
inline WaitAwaiter waitForever() noexcept { return WaitAwaiter(kWaitForever); }
inline WaitAwaiter yield() noexcept { return WaitAwaiter(0); }

class WaitUntilAwaiter {
public:
    explicit WaitUntilAwaiter(std::function<bool()> predicate) : predicate_(std::move(predicate)) {}
    bool await_ready() { return predicate_ && predicate_(); }
    template <typename Promise>
    void await_suspend(std::coroutine_handle<Promise> handle) {
        static_assert(std::is_same_v<Promise, Task::promise_type>, "asi::waitUntil can only be awaited inside an asi::Task coroutine");
        detail::suspendUntil(handle.promise().state, handle, std::move(predicate_));
    }
    void await_resume() const noexcept {}

private:
    std::function<bool()> predicate_;
};

inline WaitUntilAwaiter waitUntil(std::function<bool()> predicate) { return WaitUntilAwaiter(std::move(predicate)); }

bool isSampAvailable() noexcept;
bool isGameReady() noexcept;
bool isSampConnected() noexcept;
bool isLocalPlayerSpawned() noexcept;

inline WaitUntilAwaiter gameReady() { return waitUntil([] { return isGameReady(); }); }
inline WaitUntilAwaiter sampReady() { return waitUntil([] { return isSampAvailable(); }); }
inline WaitUntilAwaiter sampConnected() { return waitUntil([] { return isSampConnected(); }); }
inline WaitUntilAwaiter playerSpawned() { return waitUntil([] { return isLocalPlayerSpawned(); }); }

void post_to_game_thread(MoveFunction<void()> action);

namespace background {

;
    std::optional<T> value;
    std::exception_ptr error;
};

template <>
struct JobState<void> {
    std::atomic<bool> done{false};
    std::exception_ptr error;
};

template <typename T>
class JobAwaiter {
public:
    explicit JobAwaiter(std::shared_ptr<JobState<T>> job) : job_(std::move(job)) {}
    bool await_ready() const noexcept { return job_->done.load(std::memory_order_acquire); }
    template <typename Promise>
    void await_suspend(std::coroutine_handle<Promise> handle) {
        static_assert(std::is_same_v<Promise, Task::promise_type>, "background jobs can only be awaited inside an asi::Task coroutine");
        auto job = job_;
        ::asi::detail::suspendUntil(handle.promise().state, handle, [job] { return job->done.load(std::memory_order_acquire); });
    }
    T await_resume() {
        if (job_->error) std::rethrow_exception(job_->error);
        if constexpr (!std::is_void_v<T>) return std::move(*job_->value);
    }

private:
    std::shared_ptr<JobState<T>> job_;
};

template <typename F>
auto run(F&& fn) -> JobAwaiter<std::invoke_result_t<std::decay_t<F>&>> {
    using T = std::invoke_result_t<std::decay_t<F>&>;
    auto job = std::make_shared<JobState<T>>();
    detail::enqueue([job, fn = std::decay_t<F>(std::forward<F>(fn))]() mutable {
        try {
            if constexpr (std::is_void_v<T>) fn();
            else job->value.emplace(fn());
        } catch (...) {
            job->error = std::current_exception();
        }
        job->done.store(true, std::memory_order_release);
    });
    return JobAwaiter<T>(std::move(job));
}

template <typename F>
void post(F&& fn) {
    detail::enqueue(MoveFunction<void()>(std::forward<F>(fn)));
}

}

}
```

### События и подписки — `asi/events.hpp`

```cpp
namespace asi {

class ScopedSubscription;

class Subscription {
public:
    Subscription() = default;
    explicit Subscription(std::uint64_t id) noexcept : id_(id) {}

    std::uint64_t id() const noexcept { return id_; }
    bool active() const noexcept;
    explicit operator bool() const noexcept { return active(); }
    void cancel() noexcept;
    ScopedSubscription scoped() const noexcept;

private:
    std::uint64_t id_ = 0;
};

class ScopedSubscription {
public:
    ScopedSubscription() = default;
    explicit ScopedSubscription(Subscription subscription) noexcept : subscription_(subscription) {}
    ScopedSubscription(const ScopedSubscription&) = delete;
    ScopedSubscription& operator=(const ScopedSubscription&) = delete;
    ScopedSubscription(ScopedSubscription&& other) noexcept : subscription_(std::exchange(other.subscription_, Subscription())) {}
    ScopedSubscription& operator=(ScopedSubscription&& other) noexcept {
        if (this != &other) {
            subscription_.cancel();
            subscription_ = std::exchange(other.subscription_, Subscription());
        }
        return *this;
    }
    ~ScopedSubscription() { subscription_.cancel(); }

    Subscription get() const noexcept { return subscription_; }
    Subscription release() noexcept { return std::exchange(subscription_, Subscription()); }
    bool active() const noexcept { return subscription_.active(); }
    void cancel() noexcept { subscription_.cancel(); }

private:
    Subscription subscription_;
};

inline ScopedSubscription Subscription::scoped() const noexcept { return ScopedSubscription(*this); }

inline constexpr int kDefaultPriority = 0;

struct WindowMessage {
    void* window = nullptr;
    std::uint32_t message = 0;
    std::uintptr_t wparam = 0;
    std::intptr_t lparam = 0;
    bool consumedForGame = false;
    bool consumedForScripts = false;

    void consume(bool game = true, bool scripts = true) noexcept {
        consumedForGame = consumedForGame || game;
        consumedForScripts = consumedForScripts || scripts;
    }
};

Subscription onD3DPresent(std::function<void()> handler, int priority = kDefaultPriority);
Subscription onD3DDeviceLost(std::function<void()> handler, int priority = kDefaultPriority);
Subscription onD3DDeviceReset(std::function<void()> handler, int priority = kDefaultPriority);
Subscription onWindowMessage(std::function<void(WindowMessage&)> handler, int priority = kDefaultPriority);
Subscription onStartNewGame(std::function<void(int missionPack)> handler, int priority = kDefaultPriority);
Subscription onLoadGame(std::function<void(const json::Value& saveData)> handler, int priority = kDefaultPriority);
Subscription onSaveGame(std::function<std::optional<json::Value>(const json::Value& previousData)> handler, int priority = kDefaultPriority);
Subscription onQuitGame(std::function<void()> handler, int priority = kDefaultPriority);
Subscription onExitScript(std::function<void(bool quitGame)> handler, int priority = kDefaultPriority);
Subscription onScriptLoad(std::function<void(const PluginInfo& plugin)> handler, int priority = kDefaultPriority);
Subscription onScriptTerminate(std::function<void(const PluginInfo& plugin, bool quitGame)> handler, int priority = kDefaultPriority);
Subscription onScriptMessage(std::function<void(std::string_view message, const PluginInfo* source)> handler, int priority = kDefaultPriority);
Subscription onSystemMessage(std::function<void(std::string_view message, LogLevel level, const PluginInfo* source)> handler, int priority = kDefaultPriority);
Subscription onSystemInitialized(std::function<void()> handler, int priority = kDefaultPriority);
Subscription onGameTick(std::function<void()> handler, int priority = kDefaultPriority);

std::uint32_t sessionId() noexcept;

namespace event {

template <auto Subscribe>
struct EventTag {
    template <typename Handler>
    static Subscription add(Handler&& handler, int priority) {
        return Subscribe(std::forward<Handler>(handler), priority);
    }
};

inline constexpr EventTag<&::asi::onD3DPresent> onD3DPresent{};
inline constexpr EventTag<&::asi::onD3DDeviceLost> onD3DDeviceLost{};
inline constexpr EventTag<&::asi::onD3DDeviceReset> onD3DDeviceReset{};
inline constexpr EventTag<&::asi::onWindowMessage> onWindowMessage{};
inline constexpr EventTag<&::asi::onStartNewGame> onStartNewGame{};
inline constexpr EventTag<&::asi::onLoadGame> onLoadGame{};
inline constexpr EventTag<&::asi::onSaveGame> onSaveGame{};
inline constexpr EventTag<&::asi::onQuitGame> onQuitGame{};
inline constexpr EventTag<&::asi::onExitScript> onExitScript{};
inline constexpr EventTag<&::asi::onScriptLoad> onScriptLoad{};
inline constexpr EventTag<&::asi::onScriptTerminate> onScriptTerminate{};
inline constexpr EventTag<&::asi::onScriptMessage> onScriptMessage{};
inline constexpr EventTag<&::asi::onSystemMessage> onSystemMessage{};
inline constexpr EventTag<&::asi::onSystemInitialized> onSystemInitialized{};
inline constexpr EventTag<&::asi::onGameTick> onGameTick{};

}

template <auto Subscribe, typename Handler>
Subscription addEventHandler(event::EventTag<Subscribe>, Handler&& handler, int priority = kDefaultPriority) {
    return event::EventTag<Subscribe>::add(std::forward<Handler>(handler), priority);
}

}
```

### Ошибки — `asi/result.hpp`

```cpp
namespace asi {

enum class Errc : int {
    ok = 0,
    invalid_argument,
    stale_handle,
    not_ready,
    unsupported,
    game_exception,
    native_failure,
    not_found,
    already_exists,
    out_of_resources,
    cancelled,
    wrong_thread,
    io_error,
    parse_error,
    conflict,
    plugin_stopped,
};

const char* errcName(Errc code) noexcept;

struct Error {
    Errc code = Errc::ok;
    std::string message;
};

class Exception : public std::runtime_error {
public:
    explicit Exception(Error error);
    const Error& error() const noexcept { return error_; }
    Errc code() const noexcept { return error_.code; }

private:
    Error error_;
};

Error makeError(Errc code, std::string message);

    Result(T&& value) : storage_(std::in_place_index<0>, std::move(value)) {}
    Result(Error error) : storage_(std::in_place_index<1>, std::move(error)) {}
    template <typename U, typename = std::enable_if_t<std::is_constructible_v<T, U&&> && !std::is_same_v<std::decay_t<U>, T> && !std::is_same_v<std::decay_t<U>, Error> && !std::is_same_v<std::decay_t<U>, Result>>>
    Result(U&& value) : storage_(std::in_place_index<0>, T(std::forward<U>(value))) {}

    Result(const Result& other) : storage_(other.storage_), observed_(false) { other.observed_ = true; }
    Result(Result&& other) noexcept(std::is_nothrow_move_constructible_v<T>) : storage_(std::move(other.storage_)), observed_(other.observed_) { other.observed_ = true; }
    Result& operator=(const Result& other) {
        if (this != &other) {
            report();
            storage_ = other.storage_;
            observed_ = false;
            other.observed_ = true;
        }
        return *this;
    }
    Result& operator=(Result&& other) noexcept(std::is_nothrow_move_assignable_v<T>) {
        if (this != &other) {
            report();
            storage_ = std::move(other.storage_);
            observed_ = other.observed_;
            other.observed_ = true;
        }
        return *this;
    }
    ~Result() { report(); }

    bool ok() const noexcept {
        observed_ = true;
        return storage_.index() == 0;
    }
    explicit operator bool() const noexcept { return ok(); }

    const Error& error() const {
        observed_ = true;
        if (storage_.index() == 0) throw Exception(makeError(Errc::invalid_argument, "Result holds a value, not an error"));
        return std::get<1>(storage_);
    }
    Errc code() const noexcept {
        observed_ = true;
        return storage_.index() == 0 ? Errc::ok : std::get<1>(storage_).code;
    }

    T& value() & {
        observed_ = true;
        if (storage_.index() != 0) throw Exception(std::get<1>(storage_));
        return std::get<0>(storage_);
    }
    const T& value() const& {
        observed_ = true;
        if (storage_.index() != 0) throw Exception(std::get<1>(storage_));
        return std::get<0>(storage_);
    }
    T&& value() && {
        observed_ = true;
        if (storage_.index() != 0) throw Exception(std::get<1>(storage_));
        return std::move(std::get<0>(storage_));
    }
    template <typename U>
    T value_or(U&& fallback) const& {
        observed_ = true;
        return storage_.index() == 0 ? std::get<0>(storage_) : static_cast<T>(std::forward<U>(fallback));
    }

    T& operator*() & { return value(); }
    const T& operator*() const& { return value(); }
    T&& operator*() && { return std::move(*this).value(); }
    T* operator->() { return &value(); }
    const T* operator->() const { return &value(); }

private:
    void report() noexcept {
        if (!observed_ && storage_.index() == 1) detail::reportUnobserved(std::get<1>(storage_));
        observed_ = true;
    }

    std::variant<T, Error> storage_;
    mutable bool observed_ = false;
};

template <>
class Result<void> {
public:
    using value_type = void;

    Result() = default;
    Result(Error error) : error_(std::move(error)), failed_(error_.code != Errc::ok) {}
    Result(const Result& other) : error_(other.error_), failed_(other.failed_), observed_(false) { other.observed_ = true; }
    Result(Result&& other) noexcept : error_(std::move(other.error_)), failed_(other.failed_), observed_(other.observed_) { other.observed_ = true; }
    Result& operator=(const Result& other) {
        if (this != &other) {
            report();
            error_ = other.error_;
            failed_ = other.failed_;
            observed_ = false;
            other.observed_ = true;
        }
        return *this;
    }
    Result& operator=(Result&& other) noexcept {
        if (this != &other) {
            report();
            error_ = std::move(other.error_);
            failed_ = other.failed_;
            observed_ = other.observed_;
            other.observed_ = true;
        }
        return *this;
    }
    ~Result() { report(); }

    bool ok() const noexcept {
        observed_ = true;
        return !failed_;
    }
    explicit operator bool() const noexcept { return ok(); }
    const Error& error() const {
        observed_ = true;
        if (!failed_) throw Exception(makeError(Errc::invalid_argument, "Result holds success, not an error"));
        return error_;
    }
    Errc code() const noexcept {
        observed_ = true;
        return failed_ ? error_.code : Errc::ok;
    }
    void value() const {
        observed_ = true;
        if (failed_) throw Exception(error_);
    }

private:
    void report() noexcept {
        if (!observed_ && failed_) detail::reportUnobserved(error_);
        observed_ = true;
    }

    Error error_;
    bool failed_ = false;
    mutable bool observed_ = false;
};

inline Result<void> success() { return {}; }

template <typename T>
T must(Result<T>&& result) {
    return std::move(result).value();
}

inline void must(Result<void>&& result) { result.value(); }

}
```

### Текст и кодировки — `asi/text.hpp`

```cpp
namespace asi {

class Text {
public:
    Text() = default;
    Text(const char* text) : view_(text ? std::string_view(text) : std::string_view()) {}
    Text(std::string_view text) : view_(text) {}
    Text(const std::string& text) : view_(text) {}
    Text(const char8_t* text) : view_(text ? std::string_view(reinterpret_cast<const char*>(text)) : std::string_view()) {}
    Text(std::u8string_view text) : view_(reinterpret_cast<const char*>(text.data()), text.size()) {}
    Text(const std::u8string& text) : view_(reinterpret_cast<const char*>(text.data()), text.size()) {}

    static Text gameBytes(std::string_view bytes) {
        Text text(bytes);
        text.raw_ = true;
        return text;
    }

    std::string_view view() const noexcept { return view_; }
    bool isGameBytes() const noexcept { return raw_; }
    bool empty() const noexcept { return view_.empty(); }
    std::string toGame() const;
    std::string utf8() const;

private:
    std::string_view view_;
    bool raw_ = false;
};

inline Text gameBytes(std::string_view bytes) { return Text::gameBytes(bytes); }

namespace text {

void setGameCodePage(unsigned codePage);
unsigned gameCodePage();
bool isValidUtf8(std::string_view text);
std::string toGame(std::string_view utf8);
std::string fromGame(std::string_view bytes);
std::string convert(std::string_view text, unsigned fromCodePage, unsigned toCodePage);
std::wstring widen(std::string_view utf8);
std::string narrow(std::wstring_view wide);
std::string toUtf8(std::u8string_view text);
std::u8string toU8(std::string_view utf8);
std::string lower(std::string_view utf8);
std::string upper(std::string_view utf8);
std::string format(const char* pattern, ...);

}

}
```

### Базовые типы и хендлы — `asi/types.hpp`

```cpp
namespace asi {

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct Quaternion {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;
};

struct Color {
    std::uint32_t argb = 0xFFFFFFFFu;

    constexpr Color() = default;
    constexpr Color(std::uint32_t value) : argb(value) {}

    static constexpr Color fromArgb(std::uint8_t a, std::uint8_t r, std::uint8_t g, std::uint8_t b) { return Color((std::uint32_t(a) << 24) | (std::uint32_t(r) << 16) | (std::uint32_t(g) << 8) | b); }
    static constexpr Color fromRgba(std::uint32_t rgba) { return Color((rgba >> 8) | (rgba << 24)); }
    constexpr std::uint32_t toRgba() const { return (argb << 8) | (argb >> 24); }
    constexpr std::uint8_t alpha() const { return std::uint8_t(argb >> 24); }
    constexpr std::uint8_t red() const { return std::uint8_t(argb >> 16); }
    constexpr std::uint8_t green() const { return std::uint8_t(argb >> 8); }
    constexpr std::uint8_t blue() const { return std::uint8_t(argb); }
    constexpr bool operator==(const Color&) const = default;
};

struct Model {
    int id = -1;
    constexpr Model() = default;
    constexpr Model(int value) : id(value) {}
    constexpr bool operator==(const Model&) const = default;
};

struct Player {
    int index = 0;
    constexpr Player() = default;
    constexpr explicit Player(int value) : index(value) {}
    constexpr bool operator==(const Player&) const = default;
};

inline constexpr Player PLAYER_HANDLE{0};

struct ScmVar {
    std::uint16_t index = 0;
    constexpr ScmVar() = default;
    constexpr explicit ScmVar(std::uint16_t value) : index(value) {}
};

std::uint32_t currentSession() noexcept;

template <typename Tag>
class Handle {
public:
    constexpr Handle() = default;
    static Handle fromRaw(std::int32_t raw) { return Handle(raw, currentSession()); }
    static constexpr Handle fromRaw(std::int32_t raw, std::uint32_t session) { return Handle(raw, session); }
    static constexpr Handle none() { return Handle(); }

    constexpr std::int32_t raw() const noexcept { return raw_; }
    constexpr std::uint32_t session() const noexcept { return session_; }
    constexpr bool isNone() const noexcept { return raw_ == -1; }
    constexpr explicit operator bool() const noexcept { return raw_ != -1; }
    bool isCurrentSession() const noexcept { return raw_ != -1 && session_ == currentSession(); }
    constexpr bool operator==(const Handle& other) const noexcept { return raw_ == other.raw_ && session_ == other.session_; }

private:
    constexpr Handle(std::int32_t raw, std::uint32_t session) : raw_(raw), session_(session) {}
    std::int32_t raw_ = -1;
    std::uint32_t session_ = 0;
};

struct PedTag;
struct VehicleTag;
struct ObjectTag;
struct PickupTag;
struct MarkerTag;
struct CheckpointTag;
struct SearchlightTag;
struct ParticleTag;

using Ped = Handle<PedTag>;
using Vehicle = Handle<VehicleTag>;
using Object = Handle<ObjectTag>;
using Pickup = Handle<PickupTag>;
using Marker = Handle<MarkerTag>;
using Checkpoint = Handle<CheckpointTag>;
using Searchlight = Handle<SearchlightTag>;
using Particle = Handle<ParticleTag>;
using Char = Ped;
using Car = Vehicle;

namespace native {
struct CPed;
struct CVehicle;
struct CObject;
struct CEntity;
struct CRunningScript;
struct IDirect3DDevice9;
struct IDirect3DTexture9;
}

}

template <typename Tag>
struct std::hash<asi::Handle<Tag>> {
    std::size_t operator()(const asi::Handle<Tag>& handle) const noexcept { return std::hash<std::uint64_t>()((std::uint64_t(handle.session()) << 32) | std::uint32_t(handle.raw())); }
};
```

### MoveFunction — `asi/function.hpp`

```cpp
namespace asi {

template <typename Signature>
class MoveFunction;

template <typename R, typename... A>
class MoveFunction<R(A...)> {
public:
    MoveFunction() = default;
    MoveFunction(std::nullptr_t) noexcept {}
    template <typename F, typename = std::enable_if_t<!std::is_same_v<std::decay_t<F>, MoveFunction> && std::is_invocable_r_v<R, std::decay_t<F>&, A...>>>
    MoveFunction(F&& fn) : impl_(std::make_unique<Impl<std::decay_t<F>>>(std::forward<F>(fn))) {}
    MoveFunction(MoveFunction&&) noexcept = default;
    MoveFunction& operator=(MoveFunction&&) noexcept = default;
    MoveFunction(const MoveFunction&) = delete;
    MoveFunction& operator=(const MoveFunction&) = delete;

    R operator()(A... args) { return impl_->call(std::forward<A>(args)...); }
    explicit operator bool() const noexcept { return static_cast<bool>(impl_); }

private:
    struct Base {
        virtual ~Base() = default;
        virtual R call(A... args) = 0;
    };
    template <typename F>
    struct Impl final : Base {
        template <typename G>
        explicit Impl(G&& fn) : fn(std::forward<G>(fn)) {}
        R call(A... args) override { return std::invoke(fn, std::forward<A>(args)...); }
        F fn;
    };
    std::unique_ptr<Base> impl_;
};

}
```

### Функции игры MoonLoader — `asi/game.hpp`

```cpp
namespace asi {

Ped playerPed();
inline Ped PLAYER_PED() { return playerPed(); }

Result<native::CPed*> getCharPointer(Ped ped);
Result<native::CVehicle*> getCarPointer(Vehicle car);
Result<native::CObject*> getObjectPointer(Object object);
Result<Ped> getCharPointerHandle(const void* pointer);
Result<Vehicle> getVehiclePointerHandle(const void* pointer);
Result<Object> getObjectPointerHandle(const void* pointer);
Result<Ped> getCharInCarPassengerSeat(Vehicle car, int seat);

struct ClosestEntities {
    std::optional<Vehicle> car;
    std::optional<Ped> ped;
};
Result<ClosestEntities> storeClosestEntities(Ped ped);
Result<void> switchCarEngine(Vehicle car, bool enabled);
Result<int> getCarNumberOfGears(Vehicle car);
Result<int> getCarCurrentGear(Vehicle car);
Result<bool> isCarSirenOn(Vehicle car);
Result<bool> isCarEngineOn(Vehicle car);
Result<std::optional<Ped>> getCharPlayerIsTargeting(Player player);
Result<std::string> getNameOfVehicleModel(Model model);
bool testCheat(Text cheat);
Result<bool> spawnVehicleByCheating(Model model);
std::optional<Vec3> getTargetBlipCoordinates();
Result<void> setBlipCoordinates(Marker blip, float x, float y, float z);
Result<void> setTargetBlipCoordinates(float x, float y, float z);
Result<bool> removeWaypoint();
Result<bool> placeWaypoint(float x, float y, float z);
float getTimeStepValue();
Result<void> setGameKeyState(int key, int state);

struct ScreenSize {
    int width = 0;
    int height = 0;
};
ScreenSize getScreenResolution();
bool isPauseMenuActive();
bool isGamePaused();
bool isGameWindowForeground();
Vec2 convertWindowScreenCoordsToGameScreenCoords(float x, float y);
Vec2 convertGameScreenCoordsToWindowScreenCoords(float x, float y);
Vec2 convert3DCoordsToScreen(float x, float y, float z);

struct ScreenProjection {
    bool visible = false;
    float x = 0, y = 0, z = 0, w = 0, h = 0;
};
ScreenProjection convert3DCoordsToScreenEx(float x, float y, float z, bool checkMin = false, bool checkMax = false);
Result<Vec3> convertScreenCoordsToWorld3D(float x, float y, float depth);
Quaternion convertMatrixToQuaternion(const std::array<float, 9>& matrix);
std::array<float, 9> convertQuaternionToMatrix(const Quaternion& rotation);
Result<Quaternion> getCharQuaternion(Ped ped);
Result<Quaternion> getVehicleQuaternion(Vehicle car);
Result<Quaternion> getObjectQuaternion(Object object);
Result<void> setCharQuaternion(Ped ped, const Quaternion& rotation);
Result<void> setVehicleQuaternion(Vehicle car, const Quaternion& rotation);
Result<void> setObjectQuaternion(Object object, const Quaternion& rotation);
std::vector<Ped> getAllChars();
std::vector<Vehicle> getAllVehicles();
std::vector<Object> getAllObjects();

class EntitySearch {
public:
    std::optional<Ped> nextChar(float x, float y, float z, float radius, bool skipDead = false);
    std::optional<Vehicle> nextVehicle(float x, float y, float z, float radius, bool skipWrecked = false);
    std::optional<Object> nextObject(float x, float y, float z, float radius);
    void reset() noexcept { chars_ = vehicles_ = objects_ = 0; }

private:
    int chars_ = 0;
    int vehicles_ = 0;
    int objects_ = 0;
};

std::optional<Ped> findAllRandomCharsInSphere(float x, float y, float z, float radius, bool findNext, bool skipDead = false);
std::optional<Vehicle> findAllRandomVehiclesInSphere(float x, float y, float z, float radius, bool findNext, bool skipWrecked = false);
std::optional<Object> findAllRandomObjectsInSphere(float x, float y, float z, float radius, bool findNext);

struct LineOfSightOptions {
    bool checkSolid = true;
    bool carCheck = false;
    bool pedCheck = false;
    bool objectCheck = false;
    bool particleCheck = false;
    bool seeThrough = false;
    bool ignoreSomeObjects = false;
    bool shootThrough = false;
};

struct CollisionPoint {
    Vec3 position;
    Vec3 normal;
    int surfaceType = 0;
    int pieceType = 0;
    float depth = 0;
    native::CEntity* entity = nullptr;
    int entityType = 0;
};
Result<std::optional<CollisionPoint>> processLineOfSight(const Vec3& origin, const Vec3& target, const LineOfSightOptions& options = {});

Result<void> printHelpString(Text text);
Result<void> printStyledString(Text text, int timeMs, int style);
Result<void> printString(Text text, int timeMs);
Result<void> printStringNow(Text text, int timeMs);
native::IDirect3DDevice9* getD3DDevicePtr();

struct GameVersion {
    int major = 0, minor = 0, majorRev = 0, minorRev = 0;
    char game = 'S';
    char region = 'U';
    bool steam = false;
    bool cracked = false;
    bool supported = false;
    std::string label;
};
GameVersion getGameVersion();
bool isGameVersionOriginal();
bool isGameReady() noexcept;

double localClock();
double gameClock();

Result<std::int32_t> getGameGlobal(int index);
Result<void> setGameGlobal(int index, std::int32_t value);
Result<float> getGameGlobalFloat(int index);
Result<void> setGameGlobalFloat(int index, float value);
Result<std::int32_t*> getGameGlobalPtr(int index);

std::int32_t representFloatAsInt(float value);
float representIntAsFloat(std::int32_t value);

}
```

### Владение сущностями — `asi/owned.hpp`

```cpp
namespace asi {

template <typename Tag>
struct OwnedTraits;

template <>
struct OwnedTraits<PedTag> {
    static void release(Ped handle) { (void)deleteChar(handle).ok(); }
};

template <>
struct OwnedTraits<VehicleTag> {
    static void release(Vehicle handle) { (void)deleteCar(handle).ok(); }
};

template <>
struct OwnedTraits<ObjectTag> {
    static void release(Object handle) { (void)deleteObject(handle).ok(); }
};

template <>
struct OwnedTraits<PickupTag> {
    static void release(Pickup handle) { (void)removePickup(handle).ok(); }
};

template <>
struct OwnedTraits<MarkerTag> {
    static void release(Marker handle) { (void)removeBlip(handle).ok(); }
};

template <>
struct OwnedTraits<CheckpointTag> {
    static void release(Checkpoint handle) { (void)deleteCheckpoint(handle).ok(); }
};

template <>
struct OwnedTraits<SearchlightTag> {
    static void release(Searchlight handle) { (void)deleteSearchlight(handle).ok(); }
};

template <>
struct OwnedTraits<ParticleTag> {
    static void release(Particle handle) { (void)killFxSystem(handle).ok(); }
};

template <typename HandleType>
class Owned;

template <typename Tag>
class Owned<Handle<Tag>> {
public:
    using handle_type = Handle<Tag>;

    Owned() = default;
    explicit Owned(handle_type handle) noexcept : handle_(handle) {}
    Owned(const Owned&) = delete;
    Owned& operator=(const Owned&) = delete;
    Owned(Owned&& other) noexcept : handle_(std::exchange(other.handle_, handle_type())) {}
    Owned& operator=(Owned&& other) noexcept {
        if (this != &other) {
            reset();
            handle_ = std::exchange(other.handle_, handle_type());
        }
        return *this;
    }
    ~Owned() { reset(); }

    handle_type get() const noexcept { return handle_; }
    operator handle_type() const noexcept { return handle_; }
    explicit operator bool() const noexcept { return handle_.isCurrentSession(); }
    handle_type release() noexcept { return std::exchange(handle_, handle_type()); }

    void reset(handle_type replacement = handle_type()) noexcept {
        handle_type old = std::exchange(handle_, replacement);
        if (!old.isCurrentSession()) return;
        try {
            if (isGameThread()) OwnedTraits<Tag>::release(old);
            else post_to_game_thread([old] {
                if (old.isCurrentSession()) OwnedTraits<Tag>::release(old);
            });
        } catch (...) {
        }
    }

private:
    handle_type handle_;
};

template <typename Tag>
Owned<Handle<Tag>> own(Handle<Tag> handle) noexcept {
    return Owned<Handle<Tag>>(handle);
}

template <typename Tag>
Result<Owned<Handle<Tag>>> own(Result<Handle<Tag>> handle) {
    if (!handle) return handle.error();
    return Owned<Handle<Tag>>(*handle);
}

using OwnedPed = Owned<Ped>;
using OwnedVehicle = Owned<Vehicle>;
using OwnedObject = Owned<Object>;
using OwnedPickup = Owned<Pickup>;
using OwnedMarker = Owned<Marker>;
using OwnedCheckpoint = Owned<Checkpoint>;
using OwnedSearchlight = Owned<Searchlight>;
using OwnedParticle = Owned<Particle>;

}
```

### Прямой вызов опкодов — `asi/scm.hpp`

```cpp
namespace asi {

struct ScmArg {
    std::variant<std::int32_t, float, bool, std::string> value;

    ScmArg(int number) : value(static_cast<std::int32_t>(number)) {}
    ScmArg(long number) : value(static_cast<std::int32_t>(number)) {}
    ScmArg(unsigned number) : value(static_cast<std::int32_t>(number)) {}
    ScmArg(float number) : value(number) {}
    ScmArg(double number) : value(static_cast<float>(number)) {}
    ScmArg(bool flag) : value(flag) {}
    ScmArg(const char* text) : value(Text(text).toGame()) {}
    ScmArg(const char8_t* text) : value(Text(text).toGame()) {}
    ScmArg(Text text) : value(text.toGame()) {}
    template <typename Tag>
    ScmArg(Handle<Tag> handle) : value(handle.raw()) {}
    ScmArg(Model model) : value(static_cast<std::int32_t>(model.id)) {}
    ScmArg(Player player) : value(static_cast<std::int32_t>(player.index)) {}
};

struct ScmCallResult {
    bool condition = false;
    std::vector<std::int32_t> outputs;
    float outputFloat(std::size_t index) const;
};

namespace scm {

Result<ScmCallResult> callOpcode(std::uint16_t opcode, std::initializer_list<ScmArg> arguments, int outputCount = 0);
Result<ScmCallResult> callOpcode(std::uint16_t opcode, const std::vector<ScmArg>& arguments, int outputCount = 0);
Result<ScmCallResult> callNamed(std::string_view name, const std::vector<ScmArg>& arguments);
bool isKnownOpcode(std::string_view name);
std::size_t opcodeCount();

}

inline bool isOpcodesAvailable() { return true; }

}
```

### Ввод — `asi/input.hpp`

```cpp
namespace asi {

enum class Key : int {
    LButton = 0x01, RButton = 0x02, MButton = 0x04, XButton1 = 0x05, XButton2 = 0x06,
    Back = 0x08, Tab = 0x09, Return = 0x0D, Shift = 0x10, Control = 0x11, Menu = 0x12, Pause = 0x13, Capital = 0x14, Escape = 0x1B, Space = 0x20,
    Prior = 0x21, Next = 0x22, End = 0x23, Home = 0x24, Left = 0x25, Up = 0x26, Right = 0x27, Down = 0x28, Insert = 0x2D, Delete = 0x2E,
    N0 = 0x30, N1, N2, N3, N4, N5, N6, N7, N8, N9,
    A = 0x41, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Numpad0 = 0x60, Numpad1, Numpad2, Numpad3, Numpad4, Numpad5, Numpad6, Numpad7, Numpad8, Numpad9,
    Multiply = 0x6A, Add = 0x6B, Subtract = 0x6D, Decimal = 0x6E, Divide = 0x6F,
    F1 = 0x70, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    LShift = 0xA0, RShift = 0xA1, LControl = 0xA2, RControl = 0xA3, LMenu = 0xA4, RMenu = 0xA5,
    Oem1 = 0xBA, OemPlus = 0xBB, OemComma = 0xBC, OemMinus = 0xBD, OemPeriod = 0xBE, Oem2 = 0xBF, Oem3 = 0xC0,
};

bool isKeyDown(int virtualKey);
bool wasKeyPressed(int virtualKey);
bool wasKeyReleased(int virtualKey);
inline bool isKeyJustPressed(int virtualKey) { return wasKeyPressed(virtualKey); }
inline bool isKeyDown(Key key) { return isKeyDown(static_cast<int>(key)); }
inline bool wasKeyPressed(Key key) { return wasKeyPressed(static_cast<int>(key)); }
inline bool wasKeyReleased(Key key) { return wasKeyReleased(static_cast<int>(key)); }
inline bool isKeyJustPressed(Key key) { return wasKeyPressed(static_cast<int>(key)); }
int getMousewheelDelta();
Result<void> consumeWindowMessage(bool game = true, bool scripts = true);
Result<void> setVirtualKeyDown(int virtualKey, bool down);
Result<void> setCharKeyDown(int character, bool down);

struct CursorPosition {
    int x = 0;
    int y = 0;
};
CursorPosition getCursorPos();
Result<void> showCursor(bool show, bool lockControls = false);
Result<void> lockPlayerControl(bool lock);
bool isPlayerControlLocked();
bool isCursorCaptured();

}
```

### Рендер и спрайты — `asi/render.hpp`

```cpp
namespace asi {

    bool valid() const noexcept;
    explicit operator bool() const noexcept { return valid(); }
    const std::shared_ptr<detail::FontResource>& resource() const noexcept { return resource_; }

private:
    std::shared_ptr<detail::FontResource> resource_;
};

class DxTexture {
public:
    DxTexture() = default;
    explicit DxTexture(std::shared_ptr<detail::TextureResource> resource) noexcept : resource_(std::move(resource)) {}
    bool valid() const noexcept;
    explicit operator bool() const noexcept { return valid(); }
    unsigned width() const noexcept;
    unsigned height() const noexcept;
    native::IDirect3DTexture9* native() const noexcept;
    const std::shared_ptr<detail::TextureResource>& resource() const noexcept { return resource_; }

private:
    std::shared_ptr<detail::TextureResource> resource_;
};

struct TextureSize {
    unsigned width = 0;
    unsigned height = 0;
};

Result<DxFont> renderCreateFont(Text face, int height, unsigned flags = FontNone, int charset = -1);
void renderReleaseFont(DxFont& font) noexcept;
Result<void> renderFontDrawText(const DxFont& font, Text text, float x, float y, Color color, bool ignoreColorTags = false);
Result<float> renderGetFontDrawTextLength(const DxFont& font, Text text, bool ignoreColorTags = false);
Result<float> renderGetFontDrawHeight(const DxFont& font);
Result<int> renderGetFontCharIndexAt(const DxFont& font, Text text, float x, bool ignoreColorTags = false);
Result<float> renderGetFontCharWidth(const DxFont& font, Text character);

Result<DxTexture> renderLoadTextureFromFile(const std::filesystem::path& path);
Result<DxTexture> renderLoadTextureFromFileInMemory(const void* data, std::size_t size);
void renderReleaseTexture(DxTexture& texture) noexcept;
Result<TextureSize> renderGetTextureSize(const DxTexture& texture);
Result<native::IDirect3DTexture9*> renderGetTextureStruct(const DxTexture& texture);
Result<void*> renderGetTextureSprite(const DxTexture& texture);

Result<void> renderDrawLine(float x1, float y1, float x2, float y2, float width, Color color);
Result<void> renderDrawBox(float x, float y, float width, float height, Color color);
Result<void> renderDrawBoxWithBorder(float x, float y, float width, float height, Color color, float borderSize, Color borderColor);
Result<void> renderDrawPolygon(float x, float y, float width, float height, int corners, float rotation, Color color);
Result<void> renderDrawTexture(const DxTexture& texture, float x, float y, float width, float height, float rotation, Color color);
Result<void> renderBegin(PrimitiveType type);
Result<void> renderEnd();
Result<void> renderColor(Color color);
Result<void> renderVertex(float x, float y);
Result<void> renderSetTexCoord(float u, float v);
Result<void> renderBindTexture(const DxTexture& texture);
Result<void> renderSetRenderState(unsigned state, unsigned value);

Result<void> loadTextureDictionary(Text name);
Result<void> loadTextureDictionary(Text name, const std::filesystem::path& file);
Result<int> loadSprite(Text name);
void freeTextures();
void removeTextureDictionary();
Result<void> useRenderCommands(bool enable);

}
```

### Dear ImGui и DXUT — `asi/gui.hpp`

```cpp
struct ImGuiContext;

namespace asi::gui {

Subscription onFrame(std::function<void()> draw, int priority = kDefaultPriority);
Subscription onInitialize(std::function<void()> init);
Result<void> setInputCapture(bool capture, bool lockControls = true);
bool inputCaptured() noexcept;
ImGuiContext* context() noexcept;
bool ready() noexcept;

}

namespace asi {

enum class DxutEventType : int {
    buttonClicked = 0x0101,
    checkboxChanged = 0x0401,
    sliderChanged = 0x0501,
    editboxString = 0x0601,
    editboxChange = 0x0602,
    listboxDoubleClick = 0x0701,
    listboxSelection = 0x0702,
};

class DxutDialog {
public:
    DxutDialog() = default;
    explicit DxutDialog(std::uint64_t id) noexcept : id_(id) {}
    std::uint64_t id() const noexcept { return id_; }
    bool operator==(const DxutDialog&) const = default;

private:
    std::uint64_t id_ = 0;
};

struct DxutEvent {
    DxutEventType type = DxutEventType::buttonClicked;
    int control = 0;
};

struct DxutRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

struct DxutListboxItem {
    std::string text;
    std::uint32_t data = 0;
};

struct DxutListboxSelection {
    int element = -1;
    int count = 0;
};

Result<DxutDialog> dxutCreateDialog(Text name);
void dxutDeleteDialog(DxutDialog& dialog) noexcept;
bool dxutIsDialogExists(const DxutDialog& dialog) noexcept;
std::optional<DxutEvent> dxutPopEvent(const DxutDialog& dialog);
Result<void> dxutAddButton(const DxutDialog& dialog, int id, Text text, int x, int y, int width, int height);
Result<void> dxutAddCheckbox(const DxutDialog& dialog, int id, Text text, int x, int y, int width, int height);
Result<void> dxutAddEditbox(const DxutDialog& dialog, int id, Text text, int x, int y, int width, int height);
Result<void> dxutAddStatic(const DxutDialog& dialog, int id, Text text, int x, int y, int width, int height);
Result<void> dxutAddListbox(const DxutDialog& dialog, int id, int x, int y, int width, int height);
Result<void> dxutAddSlider(const DxutDialog& dialog, int id, int x, int y, int width, int height, int maximum);
Result<void> dxutDeleteControl(const DxutDialog& dialog, int id);
Result<void> dxutSetDialogPos(const DxutDialog& dialog, int x, int y, int width, int height);
Result<DxutRect> dxutGetDialogPosAndSize(const DxutDialog& dialog);
Result<void> dxutSetDialogVisible(const DxutDialog& dialog, bool visible);
bool dxutIsDialogVisible(const DxutDialog& dialog);
Result<void> dxutSetDialogMinimized(const DxutDialog& dialog, bool minimized);
bool dxutIsDialogMinimized(const DxutDialog& dialog);
Result<void> dxutEnableDialogCaption(const DxutDialog& dialog, bool enable);
bool dxutIsDialogCaptionEnabled(const DxutDialog& dialog);
Result<void> dxutSetDialogBackgroundColor(const DxutDialog& dialog, Color color);
Result<std::string> dxutGetControlText(const DxutDialog& dialog, int id);
Result<void> dxutSetControlText(const DxutDialog& dialog, int id, Text text);
Result<void> dxutSetControlVisible(const DxutDialog& dialog, int id, bool visible);
bool dxutControlIsVisible(const DxutDialog& dialog, int id);
Result<void> dxutSetControlPos(const DxutDialog& dialog, int id, int x, int y);
Result<Vec2> dxutGetControlPos(const DxutDialog& dialog, int id);
Result<void> dxutSetControlSize(const DxutDialog& dialog, int id, int width, int height);
Result<Vec2> dxutGetControlSize(const DxutDialog& dialog, int id);
Result<void> dxutSetFocusOnControl(const DxutDialog& dialog, int id);
Result<void> dxutCheckboxSetChecked(const DxutDialog& dialog, int id, bool checked);
Result<bool> dxutIsCheckboxChecked(const DxutDialog& dialog, int id);
Result<void> dxutSetCheckboxColor(const DxutDialog& dialog, int id, Color color);
Result<void> dxutSetSliderValue(const DxutDialog& dialog, int id, int value);
Result<int> dxutGetSliderValue(const DxutDialog& dialog, int id);
Result<void> dxutListboxInsertItem(const DxutDialog& dialog, int id, Text text, std::uint32_t data, int after);
Result<void> dxutListboxDeleteItem(const DxutDialog& dialog, int id, int element);
Result<DxutListboxItem> dxutGetListboxItemTextAndData(const DxutDialog& dialog, int id, int element);
Result<DxutListboxSelection> dxutGetListboxSelectedItemAndCount(const DxutDialog& dialog, int id);

}
```

### Звук — `asi/audio.hpp`

```cpp
namespace asi {

    bool valid() const noexcept;
    explicit operator bool() const noexcept { return valid(); }
    const std::shared_ptr<detail::AudioResource>& resource() const noexcept { return resource_; }

private:
    std::shared_ptr<detail::AudioResource> resource_;
};

Result<AudioStream> loadAudioStream(const std::filesystem::path& file);
Result<AudioStream> load3dAudioStream(const std::filesystem::path& file);
Result<AudioStream> loadAudioStream(Text url);
Result<AudioStream> load3dAudioStream(Text url);
Result<AudioStream> loadAudioStreamFromMemory(const void* data, std::size_t size);
Result<AudioStream> load3dAudioStreamFromMemory(const void* data, std::size_t size);
void releaseAudioStream(AudioStream& stream) noexcept;
Result<void> setAudioStreamState(const AudioStream& stream, AudioCommand command);
AudioState getAudioStreamState(const AudioStream& stream);
Result<double> getAudioStreamLength(const AudioStream& stream);
Result<float> getAudioStreamVolume(const AudioStream& stream);
Result<void> setAudioStreamVolume(const AudioStream& stream, float volume);
Result<void> setAudioStreamLooped(const AudioStream& stream, bool looped);
Result<void> setPlay3dAudioStreamAtCoordinates(const AudioStream& stream, float x, float y, float z);
Result<void> setPlay3dAudioStreamAtObject(const AudioStream& stream, Object object);
Result<void> setPlay3dAudioStreamAtChar(const AudioStream& stream, Ped ped);
Result<void> setPlay3dAudioStreamAtCar(const AudioStream& stream, Vehicle car);

}
```

### SA-MP — `asi/samp.hpp`

```cpp
namespace asi::samp {

template <typename Tag>
struct Id {
    int value = -1;
    constexpr Id() = default;
    constexpr Id(int raw) : value(raw) {}
    constexpr bool valid() const noexcept { return value >= 0; }
    constexpr bool operator==(const Id&) const = default;
};

using PlayerId = Id<struct PlayerIdTag>;
using VehicleId = Id<struct VehicleIdTag>;
using ObjectId = Id<struct ObjectIdTag>;
using PickupId = Id<struct PickupIdTag>;
using TextDrawId = Id<struct TextDrawIdTag>;
using TextLabelId = Id<struct TextLabelIdTag>;
using DialogId = Id<struct DialogIdTag>;

enum class Profile { none, unknown, r1, r2, r3_1, r4, r4_2, r5 };

struct Status {
    std::wstring moduleName;
    bool moduleLoaded = false;
    bool profileRecognized = false;
    Profile profile = Profile::none;
    std::string profileName;
    std::string description;
    bool objectsReady = false;
    bool connected = false;
    bool spawned = false;
    std::uintptr_t base = 0;
};

Status status();
Result<void> setClientModule(std::wstring_view moduleName);
std::wstring clientModule();

enum class GameState { none = 0, waitConnect = 1, awaitJoin = 2, connected = 3, restarting = 4, connecting = 5, disconnected = 5 };
enum class SendrateType { onfoot = 1, incar = 2, firing = 3 };
enum class DialogStyle { messageBox = 0, input = 1, list = 2, password = 3, tablist = 4, tablistHeaders = 5 };

namespace native {
struct CNetGame;
struct CChat;
struct CInput;
struct CDialog;
struct CScoreboard;
struct CGame;
struct CDeathWindow;
struct CPools;
struct CPlayerPool;
struct CVehiclePool;
struct CObjectPool;
struct CPickupPool;
struct CLabelPool;
struct CTextDrawPool;
struct CGangZonePool;
struct CPlayerInfo;
struct ServerSettings;
struct RakClientInterface;
struct RakPeer;
}

struct OnfootData { std::array<std::uint8_t, 0x44> bytes{}; };
struct IncarData { std::array<std::uint8_t, 0x3F> bytes{}; };
struct PassengerData { std::array<std::uint8_t, 0x18> bytes{}; };
struct TrailerData { std::array<std::uint8_t, 0x36> bytes{}; };
struct AimData { std::array<std::uint8_t, 0x1F> bytes{}; };
struct BulletData { std::array<std::uint8_t, 0x28> bytes{}; };
struct UnoccupiedData { std::array<std::uint8_t, 0x43> bytes{}; };
struct SpectatorData { std::array<std::uint8_t, 0x12> bytes{}; };

struct DialogResponse {
    int button = -1;
    int listItem = -1;
    std::string input;
};

struct ChatLine {
    std::string text;
    std::string prefix;
    Color color = 0;
    Color prefixColor = 0;
};

struct TextLabelInfo {
    std::string text;
    Color color = 0;
    Vec3 position;
    float distance = 0;
    bool ignoreWalls = false;
    PlayerId player;
    VehicleId vehicle;
};

struct ServerAddress {
    std::string host;
    unsigned port = 0;
};

struct AnimationName {
    std::string name;
    std::string file;
};

struct TextDrawBox {
    bool enabled = false;
    Color color = 0;
    float width = 0;
    float height = 0;
};

struct TextDrawLetter {
    float width = 0;
    float height = 0;
    Color color = 0;
};

struct TextDrawModel {
    Model model;
    Vec3 rotation;
    float zoom = 1;
    int color1 = 0;
    int color2 = 0;
};

struct TextDrawShade {
    int size = 0;
    Color color = 0;
};

}

namespace asi {

bool isSampLoaded();
bool isSampAvailable() noexcept;
bool isSampfuncsLoaded();
bool isSampConnected() noexcept;
bool isLocalPlayerSpawned() noexcept;
std::uintptr_t sampGetBase();

Result<void> sampAddChatMessage(Text text, Color color);
Result<void> sampSendChat(Text text);
Result<void> sampProcessChatInput(Text text);
Result<Subscription> sampRegisterChatCommand(Text name, std::function<void(std::string_view arguments)> handler);
Result<void> sampUnregisterChatCommand(Text name);
bool sampIsChatCommandDefined(Text name);
Result<void> sampSetClientCommandDescription(Text name, Text description);

Result<void> sampSpawnPlayer();
Result<void> sampRequestClass(int classId);
Result<void> sampSendScmEvent(int event, int id, int param1, int param2);
Result<void> sampSetSpecialAction(int action);
Result<void> sampSendDeathByPlayer(samp::PlayerId killer, int reason);
Result<Vehicle> sampGetCarHandleBySampVehicleId(samp::VehicleId id);
Result<Ped> sampGetCharHandleBySampPlayerId(samp::PlayerId id);
Result<samp::PlayerId> sampGetPlayerIdByCharHandle(Ped ped);
Result<samp::VehicleId> sampGetVehicleIdByCarHandle(Vehicle car);
bool sampIsChatInputActive();
Result<void> sampSetSendrate(samp::SendrateType type, int rate);
bool sampIsPlayerConnected(samp::PlayerId id);
Result<samp::native::CPlayerInfo*> sampGetPlayerStructPtr(samp::PlayerId id);
Result<int> sampGetPlayerHealth(samp::PlayerId id);
Result<int> sampGetPlayerArmor(samp::PlayerId id);
Result<void> sampSetGamestate(samp::GameState state);
samp::GameState sampGetGamestate();
Result<void> sampDisconnectWithReason(bool timeout);
Result<void> sampSetLocalPlayerName(Text name);
Result<int> sampGetPlayerPing(samp::PlayerId id);
Result<int> sampGetPlayerScore(samp::PlayerId id);
Result<Vec3> sampGetStreamedOutPlayerPos(samp::PlayerId id);
Result<std::string> sampGetPlayerNickname(samp::PlayerId id);
Result<Color> sampGetPlayerColor(samp::PlayerId id);
Result<void> sampConnectToServer(Text host, unsigned port);
Result<samp::ServerAddress> sampGetCurrentServerAddress();
Result<std::string> sampGetCurrentServerName();

Result<void> sampShowDialog(samp::DialogId id, Text caption, Text text, Text button1, Text button2, samp::DialogStyle style);
std::optional<samp::DialogResponse> sampHasDialogRespond(samp::DialogId id);
Result<void> sampCloseCurrentDialogWithButton(int button);
int sampGetCurrentDialogListItem();
Result<void> sampSetCurrentDialogListItem(int item);
std::string sampGetCurrentDialogEditboxText();
Result<void> sampSetCurrentDialogEditboxText(Text text);
bool sampIsDialogActive(samp::DialogId id = samp::DialogId());
int sampGetCurrentDialogType();
samp::DialogId sampGetCurrentDialogId();
std::string sampGetDialogText();
std::string sampGetDialogCaption();
Result<void> sampSetDialogClientside(bool clientside);
bool sampIsDialogClientside();
int sampGetListboxItemsCount();
Result<std::string> sampGetListboxItemText(int item);

Result<samp::TextLabelId> sampCreate3dText(Text text, Color color, float x, float y, float z, float distance, bool ignoreWalls, samp::PlayerId player, samp::VehicleId vehicle);
Result<void> sampCreate3dTextEx(samp::TextLabelId id, Text text, Color color, float x, float y, float z, float distance, bool ignoreWalls, samp::PlayerId player, samp::VehicleId vehicle);
Result<void> sampDestroy3dText(samp::TextLabelId id);
bool sampIs3dTextDefined(samp::TextLabelId id);
Result<samp::TextLabelInfo> sampGet3dTextInfoById(samp::TextLabelId id);
Result<void> sampSet3dTextString(samp::TextLabelId id, Text text);

Result<Object> sampGetObjectHandleBySampId(samp::ObjectId id);
Result<samp::ObjectId> sampGetObjectSampIdByHandle(Object object);
Result<Pickup> sampGetPickupHandleBySampId(samp::PickupId id);
Result<samp::PickupId> sampGetPickupSampIdByHandle(Pickup pickup);
Result<int> sampGetPlayerAnimationId(samp::PlayerId id);
Result<samp::AnimationName> sampGetAnimationNameAndFile(int animationId);
Result<int> sampFindAnimationIdByNameAndFile(Text name, Text file);
bool sampIsPlayerPaused(samp::PlayerId id);
Result<void> sampToggleCursor(bool show);
Result<void> sampSetCursorMode(int mode);
bool sampIsCursorActive();
int sampGetCursorMode();
bool sampIsLocalPlayerSpawned();
Result<int> sampGetPlayerSpecialAction(samp::PlayerId id);
bool sampIsPlayerNpc(samp::PlayerId id);

Result<void> sampSetChatString(int line, Text text, Text prefix, Color color, Color prefixColor);
Result<samp::ChatLine> sampGetChatString(int line);
Result<void> sampSetChatInputText(Text text);
std::string sampGetChatInputText();
Result<void> sampSetChatInputEnabled(bool enabled);
bool sampIsChatVisible();
int sampGetChatDisplayMode();
Result<void> sampSetChatDisplayMode(int mode);
bool sampIsScoreboardOpen();
Result<void> sampToggleScoreboard(bool show);

Result<samp::native::RakClientInterface*> sampGetRakclientInterface();
Result<samp::native::RakPeer*> sampGetRakpeer();
Result<std::uintptr_t> sampGetRakclientFuncAddressByIndex(int index);
Result<std::uintptr_t> sampGetRpcCallbackByRpcId(int rpc);
Result<std::uintptr_t> sampGetRpcNodeByRpcId(int rpc);
Result<samp::native::CNetGame*> sampGetSampInfoPtr();
Result<samp::native::ServerSettings*> sampGetServerSettingsPtr();
Result<samp::native::CPools*> sampGetSampPoolsPtr();
Result<samp::native::CChat*> sampGetChatInfoPtr();
Result<samp::native::CInput*> sampGetInputInfoPtr();
Result<samp::native::CDialog*> sampGetDialogInfoPtr();
Result<samp::native::CDeathWindow*> sampGetKillInfoPtr();
Result<samp::native::CGame*> sampGetMiscInfoPtr();
Result<samp::native::CTextDrawPool*> sampGetTextdrawPoolPtr();
Result<samp::native::CObjectPool*> sampGetObjectPoolPtr();
Result<samp::native::CGangZonePool*> sampGetGangzonePoolPtr();
Result<samp::native::CLabelPool*> sampGetTextlabelPoolPtr();
Result<samp::native::CPlayerPool*> sampGetPlayerPoolPtr();
Result<samp::native::CVehiclePool*> sampGetVehiclePoolPtr();
Result<samp::native::CPickupPool*> sampGetPickupPoolPtr();

Result<samp::OnfootData> sampStorePlayerOnfootData(samp::PlayerId id);
Result<samp::IncarData> sampStorePlayerIncarData(samp::PlayerId id);
Result<samp::PassengerData> sampStorePlayerPassengerData(samp::PlayerId id);
Result<samp::TrailerData> sampStorePlayerTrailerData(samp::PlayerId id);
Result<samp::AimData> sampStorePlayerAimData(samp::PlayerId id);
Result<void> sampSendOnfootData(const samp::OnfootData& data);
Result<void> sampSendIncarData(const samp::IncarData& data);
Result<void> sampSendPassengerData(const samp::PassengerData& data);
Result<void> sampSendAimData(const samp::AimData& data);
Result<void> sampSendBulletData(const samp::BulletData& data);
Result<void> sampSendTrailerData(const samp::TrailerData& data);
Result<void> sampSendUnoccupiedData(const samp::UnoccupiedData& data);
Result<void> sampSendSpectatorData(const samp::SpectatorData& data);

Result<void> sampSendRconCommand(Text command);
Result<void> sampSendClickPlayer(samp::PlayerId id, int source);
Result<void> sampSendDialogResponse(samp::DialogId id, int button, int listItem, Text input);
Result<void> sampSendClickTextdraw(samp::TextDrawId id);
Result<void> sampSendGiveDamage(samp::PlayerId id, float damage, int weapon, int bodypart);
Result<void> sampSendTakeDamage(samp::PlayerId id, float damage, int weapon, int bodypart);
Result<void> sampSendEditObject(bool playerObject, samp::ObjectId id, int response, float x, float y, float z, float rx, float ry, float rz);
Result<void> sampSendEditAttachedObject(int response, int index, Model model, int bone, float ox, float oy, float oz, float rx, float ry, float rz, float sx, float sy, float sz);
Result<void> sampSendInteriorChange(int interior);
Result<void> sampSendRequestSpawn();
Result<void> sampSendPickedUpPickup(samp::PickupId id);
Result<void> sampSendMenuSelectRow(int row);
Result<void> sampSendMenuQuit();
Result<void> sampSendVehicleDestroyed(samp::VehicleId id);
Result<void> sampSendEnterVehicle(samp::VehicleId id, bool passenger);
Result<void> sampSendExitVehicle(samp::VehicleId id);
Result<void> sampSendSpawn();
Result<void> sampSendDamageVehicle(samp::VehicleId id, int panels, int doors, int lights, int tires);

Result<void> sampTextdrawCreate(samp::TextDrawId id, Text text, float x, float y);
Result<void> sampTextdrawSetBoxColorAndSize(samp::TextDrawId id, bool box, Color color, float width, float height);
Result<void> sampTextdrawSetAlign(samp::TextDrawId id, int align);
Result<void> sampTextdrawSetProportional(samp::TextDrawId id, bool proportional);
Result<void> sampTextdrawSetStyle(samp::TextDrawId id, int style);
Result<void> sampTextdrawSetShadow(samp::TextDrawId id, int shadow, Color color);
Result<void> sampTextdrawSetOutlineColor(samp::TextDrawId id, int outline, Color color);
Result<void> sampTextdrawSetModelRotationZoomVehColor(samp::TextDrawId id, Model model, float rx, float ry, float rz, float zoom, int color1, int color2);
Result<void> sampTextdrawSetString(samp::TextDrawId id, Text text);
Result<void> sampTextdrawSetPos(samp::TextDrawId id, float x, float y);
Result<void> sampTextdrawSetLetterSizeAndColor(samp::TextDrawId id, float width, float height, Color color);
Result<samp::TextDrawBox> sampTextdrawGetBoxEnabledColorAndSize(samp::TextDrawId id);
Result<int> sampTextdrawGetAlign(samp::TextDrawId id);
Result<bool> sampTextdrawGetProportional(samp::TextDrawId id);
Result<int> sampTextdrawGetStyle(samp::TextDrawId id);
Result<samp::TextDrawShade> sampTextdrawGetShadowColor(samp::TextDrawId id);
Result<samp::TextDrawShade> sampTextdrawGetOutlineColor(samp::TextDrawId id);
Result<samp::TextDrawModel> sampTextdrawGetModelRotationZoomVehColor(samp::TextDrawId id);
Result<std::string> sampTextdrawGetString(samp::TextDrawId id);
Result<Vec2> sampTextdrawGetPos(samp::TextDrawId id);
Result<samp::TextDrawLetter> sampTextdrawGetLetterSizeAndColor(samp::TextDrawId id);
bool sampTextdrawIsExists(samp::TextDrawId id);
Result<void> sampTextdrawDelete(samp::TextDrawId id);

Result<void> sampForceVehicleSync(samp::VehicleId id);
Result<void> sampForceUnoccupiedSyncSeatId(samp::VehicleId id, int seat);
Result<void> sampForceOnfootSync();
Result<void> sampForceAimSync();
Result<void> sampForceTrailerSync(samp::VehicleId id);
Result<void> sampForcePassengerSyncSeatId(samp::VehicleId id, int seat);
Result<void> sampForceStatsSync();
Result<void> sampForceWeaponsSync();
int sampGetMaxPlayerId(bool streamed);
int sampGetPlayerCount(bool streamed);

}
```

### Сеть — `asi/net.hpp`

```cpp
;

class BitStream {
public:
    BitStream();
    BitStream(const void* data, std::size_t bytes);
    BitStream(const void* data, std::uint32_t bits, bool exactBits);
    BitStream(const BitStream& other);
    BitStream(BitStream&& other) noexcept;
    BitStream& operator=(const BitStream& other);
    BitStream& operator=(BitStream&& other) noexcept;
    ~BitStream();

    std::span<const std::uint8_t> data() const noexcept;
    const std::uint8_t* dataPointer() const noexcept;
    std::uint32_t bitsUsed() const noexcept;
    std::uint32_t bytesUsed() const noexcept { return (bitsUsed() + 7) / 8; }
    std::uint32_t readOffset() const noexcept;
    std::uint32_t writeOffset() const noexcept { return bitsUsed(); }
    std::uint32_t unreadBits() const noexcept;
    Result<void> setReadOffset(std::uint32_t bits);
    Result<void> setWriteOffset(std::uint32_t bits);
    Result<void> ignoreBits(std::uint32_t bits);
    void resetReadPointer() noexcept;
    void resetWritePointer() noexcept;
    void reset() noexcept;
    BitStreamView view() const noexcept { return BitStreamView(dataPointer(), bitsUsed()); }

    Result<void> writeBits(const std::uint8_t* input, std::uint32_t bits, bool rightAligned = true);
    Result<void> writeBool(bool value);
    Result<void> writeBytes(const void* input, std::size_t size);
    template <typename T>
    Result<void> write(const T& value) {
        static_assert(std::is_trivially_copyable_v<T>, "BitStream::write requires a trivially copyable type");
        return writeBytes(&value, sizeof(T));
    }
    Result<void> writeInt8(std::int8_t value) { return write(value); }
    Result<void> writeUInt8(std::uint8_t value) { return write(value); }
    Result<void> writeInt16(std::int16_t value) { return write(value); }
    Result<void> writeUInt16(std::uint16_t value) { return write(value); }
    Result<void> writeInt32(std::int32_t value) { return write(value); }
    Result<void> writeUInt32(std::uint32_t value) { return write(value); }
    Result<void> writeFloat(float value) { return write(value); }
    Result<void> writeString(std::string_view bytes) { return writeBytes(bytes.data(), bytes.size()); }
    Result<void> writeText(Text text);
    Result<void> writeBitStream(const BitStream& other);
    Result<void> writeBitStream(BitStreamView other);
    Result<void> encodeString(Text text);

    Result<bool> readBool();
    Result<void> readBytes(void* output, std::size_t size);
    template <typename T>
    Result<T> read() {
        static_assert(std::is_trivially_copyable_v<T>, "BitStream::read requires a trivially copyable type");
        T value{};
        auto status = readBytes(&value, sizeof(T));
        if (!status) return status.error();
        return value;
    }
    Result<std::int8_t> readInt8() { return read<std::int8_t>(); }
    Result<std::uint8_t> readUInt8() { return read<std::uint8_t>(); }
    Result<std::int16_t> readInt16() { return read<std::int16_t>(); }
    Result<std::uint16_t> readUInt16() { return read<std::uint16_t>(); }
    Result<std::int32_t> readInt32() { return read<std::int32_t>(); }
    Result<std::uint32_t> readUInt32() { return read<std::uint32_t>(); }
    Result<float> readFloat() { return read<float>(); }
    Result<std::string> readBytesAsString(std::size_t size);
    Result<std::string> readText(std::size_t size);
    Result<std::string> decodeString(int maxCharacters);

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

enum class HookDecision { pass, block };
enum class Direction { incoming, outgoing };
enum class MessageKind { packet, rpc };

class NetMessage {
public:
    NetMessage(detail::abi::NetPayload* payload, Direction direction, MessageKind kind) noexcept : payload_(payload), direction_(direction), kind_(kind) {}

    Direction direction() const noexcept { return direction_; }
    MessageKind kind() const noexcept { return kind_; }
    int id() const noexcept;
    void setId(int id) noexcept;
    BitStreamView payload() const noexcept;
    BitStream copy() const;
    Result<void> replace(const BitStream& data);
    Result<void> replace(BitStreamView data);
    int priority() const noexcept;
    void setPriority(int value) noexcept;
    int reliability() const noexcept;
    void setReliability(int value) noexcept;
    int channel() const noexcept;
    void setChannel(int value) noexcept;
    bool shiftTimestamp() const noexcept;
    void setShiftTimestamp(bool value) noexcept;
    bool modified() const noexcept;

private:
    detail::abi::NetPayload* payload_;
    Direction direction_;
    MessageKind kind_;
};

using NetHandler = std::function<HookDecision(NetMessage& message)>;

Subscription onReceivePacket(NetHandler handler, int priority = kDefaultPriority);
Subscription onReceiveRpc(NetHandler handler, int priority = kDefaultPriority);
Subscription onSendPacket(NetHandler handler, int priority = kDefaultPriority);
Subscription onSendRpc(NetHandler handler, int priority = kDefaultPriority);
Subscription onReceivePacket(int id, NetHandler handler, int priority = kDefaultPriority);
Subscription onReceiveRpc(int id, NetHandler handler, int priority = kDefaultPriority);
Subscription onSendPacket(int id, NetHandler handler, int priority = kDefaultPriority);
Subscription onSendRpc(int id, NetHandler handler, int priority = kDefaultPriority);
bool insideNetworkHook() noexcept;

enum class PacketPriority { system = 0, high = 1, medium = 2, low = 3 };
enum class PacketReliability { unreliable = 6, unreliableSequenced = 7, reliable = 8, reliableOrdered = 9, reliableSequenced = 10 };

}

namespace asi {

using BitStream = net::BitStream;
using net::HookDecision;

inline net::BitStream raknetNewBitStream() { return net::BitStream(); }
inline void raknetResetBitStream(net::BitStream& bs) noexcept { bs.reset(); }
inline void raknetDeleteBitStream(net::BitStream& bs) noexcept { bs = net::BitStream(); }
inline Result<void> raknetBitStreamWriteBool(net::BitStream& bs, bool value) { return bs.writeBool(value); }
inline Result<void> raknetBitStreamWriteInt8(net::BitStream& bs, int value) { return bs.writeInt8(static_cast<std::int8_t>(value)); }
inline Result<void> raknetBitStreamWriteInt16(net::BitStream& bs, int value) { return bs.writeInt16(static_cast<std::int16_t>(value)); }
inline Result<void> raknetBitStreamWriteInt32(net::BitStream& bs, int value) { return bs.writeInt32(value); }
inline Result<void> raknetBitStreamWriteFloat(net::BitStream& bs, float value) { return bs.writeFloat(value); }
inline Result<void> raknetBitStreamWriteBuffer(net::BitStream& bs, const void* data, std::size_t size) { return bs.writeBytes(data, size); }
inline Result<void> raknetBitStreamWriteBitStream(net::BitStream& bs, const net::BitStream& other) { return bs.writeBitStream(other); }
inline Result<void> raknetBitStreamWriteString(net::BitStream& bs, Text text) { return bs.writeText(text); }
inline Result<bool> raknetBitStreamReadBool(net::BitStream& bs) { return bs.readBool(); }
inline Result<std::uint8_t> raknetBitStreamReadInt8(net::BitStream& bs) { return bs.readUInt8(); }
inline Result<std::uint16_t> raknetBitStreamReadInt16(net::BitStream& bs) { return bs.readUInt16(); }
inline Result<std::int32_t> raknetBitStreamReadInt32(net::BitStream& bs) { return bs.readInt32(); }
inline Result<float> raknetBitStreamReadFloat(net::BitStream& bs) { return bs.readFloat(); }
inline Result<void> raknetBitStreamReadBuffer(net::BitStream& bs, void* output, std::size_t size) { return bs.readBytes(output, size); }
inline Result<std::string> raknetBitStreamReadString(net::BitStream& bs, std::size_t size) { return bs.readText(size); }
inline void raknetBitStreamResetReadPointer(net::BitStream& bs) noexcept { bs.resetReadPointer(); }
inline void raknetBitStreamResetWritePointer(net::BitStream& bs) noexcept { bs.resetWritePointer(); }
inline Result<void> raknetBitStreamIgnoreBits(net::BitStream& bs, std::uint32_t bits) { return bs.ignoreBits(bits); }
inline Result<void> raknetBitStreamSetWriteOffset(net::BitStream& bs, std::uint32_t bits) { return bs.setWriteOffset(bits); }
inline Result<void> raknetBitStreamSetReadOffset(net::BitStream& bs, std::uint32_t bits) { return bs.setReadOffset(bits); }
inline std::uint32_t raknetBitStreamGetNumberOfBitsUsed(const net::BitStream& bs) noexcept { return bs.bitsUsed(); }
inline std::uint32_t raknetBitStreamGetNumberOfBytesUsed(const net::BitStream& bs) noexcept { return bs.bytesUsed(); }
inline std::uint32_t raknetBitStreamGetNumberOfUnreadBits(const net::BitStream& bs) noexcept { return bs.unreadBits(); }
inline std::uint32_t raknetBitStreamGetWriteOffset(const net::BitStream& bs) noexcept { return bs.writeOffset(); }
inline std::uint32_t raknetBitStreamGetReadOffset(const net::BitStream& bs) noexcept { return bs.readOffset(); }
inline const std::uint8_t* raknetBitStreamGetDataPtr(const net::BitStream& bs) noexcept { return bs.dataPointer(); }
inline Result<std::string> raknetBitStreamDecodeString(net::BitStream& bs, int maxCharacters) { return bs.decodeString(maxCharacters); }
inline Result<void> raknetBitStreamEncodeString(net::BitStream& bs, Text text) { return bs.encodeString(text); }

Result<void> raknetSendRpc(int rpc, const net::BitStream& bs);
Result<void> raknetSendRpcEx(int rpc, const net::BitStream& bs, int priority, int reliability, int channel, bool timestamp);
Result<void> raknetSendBitStream(const net::BitStream& bs);
Result<void> raknetSendBitStreamEx(const net::BitStream& bs, int priority, int reliability, int channel);
Result<void> raknetEmulRpcReceiveBitStream(int rpc, const net::BitStream& bs);
Result<void> raknetEmulPacketReceiveBitStream(int packet, const net::BitStream& bs);
std::string_view raknetGetRpcName(int rpc);
std::string_view raknetGetPacketName(int packet);

}
```

### SAMPFUNCS, SCM-потоки, CLEO — `asi/sampfuncs.hpp`

```cpp
namespace asi {

using ScmThread = native::CRunningScript*;

struct ScmLocal {
    std::int32_t raw = 0;
    bool isFloat = false;

    ScmLocal(int value) : raw(value) {}
    ScmLocal(long value) : raw(static_cast<std::int32_t>(value)) {}
    ScmLocal(unsigned value) : raw(static_cast<std::int32_t>(value)) {}
    ScmLocal(bool value) : raw(value ? 1 : 0) {}
    ScmLocal(float value) : raw(std::bit_cast<std::int32_t>(value)), isFloat(true) {}
    ScmLocal(double value) : ScmLocal(static_cast<float>(value)) {}
    template <typename Tag>
    ScmLocal(Handle<Tag> handle) : raw(handle.raw()) {}
    ScmLocal(Model model) : raw(static_cast<std::int32_t>(model.id)) {}
};

struct ConsoleCommandInfo {
    std::string name;
    std::string description;
    std::uint32_t pluginId = 0;
};

void sampfuncsLog(Text text);
bool isSampfuncsConsoleActive();
void setSampfuncsConsoleActive(bool active);
Result<Subscription> sampfuncsRegisterConsoleCommand(Text name, std::function<void(std::string_view)> handler);
Result<void> sampfuncsUnregisterConsoleCommand(Text name);
bool isSampfuncsConsoleCommandDefined(Text name);
Result<void> setSampfuncsConsoleCommandDescription(Text name, Text description);
Result<void> runSampfuncsConsoleCommand(Text line);
std::vector<ConsoleCommandInfo> listSampfuncsConsoleCommands();

Result<void> setSampfuncsGlobalVar(Text name, std::int32_t value);
Result<std::int32_t> getSampfuncsGlobalVar(Text name);
bool isSampfuncsGlobalVarDefined(Text name);
Result<bool> getSampfuncsGlobalVarAccessForThread(Text name, ScmThread thread = nullptr);

Result<ScmThread> createScmThreadAtPointer(std::uintptr_t code, std::initializer_list<ScmLocal> locals = {});
Result<ScmThread> createScmThreadAtPointer(std::uintptr_t code, const std::vector<ScmLocal>& locals);
Result<void> setScmThreadLocalVar(ScmThread thread, int index, ScmLocal value);
Result<std::int32_t> getScmThreadLocalVar(ScmThread thread, int index);
Result<float> getScmThreadLocalFloat(ScmThread thread, int index);
Result<void> destroyScmThread(ScmThread thread);
Result<void> restartScmThread(ScmThread thread, std::initializer_list<ScmLocal> locals = {});
Result<void> restartScmThread(ScmThread thread, const std::vector<ScmLocal>& locals);
Result<void> pauseScmThread(ScmThread thread);
Result<void> resumeScmThread(ScmThread thread);
Result<ScmThread> getScmThreadStructNamed(Text name);

Result<std::uint32_t> getCleoLibraryVersion();
Result<void> setCleoSharedVar(int index, std::int32_t value);
Result<std::int32_t> getCleoSharedVar(int index);
Result<bool> startNewCustomScript(Text path, std::initializer_list<ScmLocal> arguments = {});
Result<bool> startNewCustomScript(Text path, const std::vector<ScmLocal>& arguments);
Result<void> launchCustomMission(Text path, std::initializer_list<ScmLocal> arguments = {});
Result<void> launchCustomMission(Text path, const std::vector<ScmLocal>& arguments);

}
```

### Память и нативные вызовы — `asi/memory.hpp`

```cpp
namespace asi::memory {

Result<void> copy(std::uintptr_t destination, std::uintptr_t source, std::size_t size, bool unprotect = false);
Result<void> fill(std::uintptr_t address, int value, std::size_t size, bool unprotect = false);
Result<bool> compare(std::uintptr_t first, std::uintptr_t second, std::size_t size, bool unprotect = false);
Result<std::string> tostring(std::uintptr_t address, std::size_t size, bool unprotect = false);
Result<std::string> tostring(std::uintptr_t address);
Result<std::string> tohex(std::uintptr_t address, std::size_t size, bool unprotect = false);
Result<std::string> hex2bin(std::string_view hex);
Result<void> hex2bin(std::string_view hex, std::uintptr_t destination, std::size_t size, bool unprotect = false);
Result<std::uint32_t> unprotect(std::uintptr_t address, std::size_t size);
Result<std::uint32_t> protect(std::uintptr_t address, std::size_t size, std::uint32_t protection);
std::uintptr_t strptr(const char* text) noexcept;
Result<std::int64_t> read(std::uintptr_t address, std::size_t size, bool unprotect = false);
Result<void> write(std::uintptr_t address, std::int64_t value, std::size_t size, bool unprotect = false);

template <typename T>
Result<T> get(std::uintptr_t address, bool unprotect = false) {
    static_assert(std::is_trivially_copyable_v<T>, "memory::get requires a trivially copyable type");
    T value{};
    auto status = copy(reinterpret_cast<std::uintptr_t>(&value), address, sizeof(T), unprotect);
    if (!status) return status.error();
    return value;
}

template <typename T>
Result<void> set(std::uintptr_t address, const T& value, bool unprotect = false) {
    static_assert(std::is_trivially_copyable_v<T>, "memory::set requires a trivially copyable type");
    return copy(address, reinterpret_cast<std::uintptr_t>(&value), sizeof(T), unprotect);
}

inline Result<std::int8_t> getint8(std::uintptr_t a, bool u = false) { return get<std::int8_t>(a, u); }
inline Result<std::int16_t> getint16(std::uintptr_t a, bool u = false) { return get<std::int16_t>(a, u); }
inline Result<std::int32_t> getint32(std::uintptr_t a, bool u = false) { return get<std::int32_t>(a, u); }
inline Result<std::int64_t> getint64(std::uintptr_t a, bool u = false) { return get<std::int64_t>(a, u); }
inline Result<std::uint8_t> getuint8(std::uintptr_t a, bool u = false) { return get<std::uint8_t>(a, u); }
inline Result<std::uint16_t> getuint16(std::uintptr_t a, bool u = false) { return get<std::uint16_t>(a, u); }
inline Result<std::uint32_t> getuint32(std::uintptr_t a, bool u = false) { return get<std::uint32_t>(a, u); }
inline Result<std::uint64_t> getuint64(std::uintptr_t a, bool u = false) { return get<std::uint64_t>(a, u); }
inline Result<float> getfloat(std::uintptr_t a, bool u = false) { return get<float>(a, u); }
inline Result<double> getdouble(std::uintptr_t a, bool u = false) { return get<double>(a, u); }
inline Result<void> setint8(std::uintptr_t a, std::int8_t v, bool u = false) { return set(a, v, u); }
inline Result<void> setint16(std::uintptr_t a, std::int16_t v, bool u = false) { return set(a, v, u); }
inline Result<void> setint32(std::uintptr_t a, std::int32_t v, bool u = false) { return set(a, v, u); }
inline Result<void> setint64(std::uintptr_t a, std::int64_t v, bool u = false) { return set(a, v, u); }
inline Result<void> setuint8(std::uintptr_t a, std::uint8_t v, bool u = false) { return set(a, v, u); }
inline Result<void> setuint16(std::uintptr_t a, std::uint16_t v, bool u = false) { return set(a, v, u); }
inline Result<void> setuint32(std::uintptr_t a, std::uint32_t v, bool u = false) { return set(a, v, u); }
inline Result<void> setuint64(std::uintptr_t a, std::uint64_t v, bool u = false) { return set(a, v, u); }
inline Result<void> setfloat(std::uintptr_t a, float v, bool u = false) { return set(a, v, u); }
inline Result<void> setdouble(std::uintptr_t a, double v, bool u = false) { return set(a, v, u); }

}

namespace asi {

inline Result<std::int64_t> readMemory(std::uintptr_t address, std::size_t size, bool unprotect) { return memory::read(address, size, unprotect); }
inline Result<void> writeMemory(std::uintptr_t address, std::size_t size, std::int64_t value, bool unprotect) { return memory::write(address, value, size, unprotect); }
inline Result<std::int64_t> getStructElement(std::uintptr_t base, int offset, std::size_t size, bool unprotect = false) { return memory::read(base + offset, size, unprotect); }
inline Result<void> setStructElement(std::uintptr_t base, int offset, std::size_t size, std::int64_t value, bool unprotect = false) { return memory::write(base + offset, value, size, unprotect); }
inline Result<float> getStructFloatElement(std::uintptr_t base, int offset, bool unprotect = false) { return memory::getfloat(base + offset, unprotect); }
inline Result<void> setStructFloatElement(std::uintptr_t base, int offset, float value, bool unprotect = false) { return memory::setfloat(base + offset, value, unprotect); }
Result<void*> allocateMemory(std::size_t size);
void freeMemory(void* memory) noexcept;

enum class CallConvention { cdeclCall, stdcallCall, thiscallCall };

struct NativeCallResult {
    std::uint32_t eax = 0;
    float st0 = 0.0f;
    bool hasFloat = false;
};

Result<NativeCallResult> callNative(std::uintptr_t address, std::initializer_list<std::uint32_t> arguments, CallConvention convention = CallConvention::cdeclCall, std::uintptr_t thisPointer = 0);
Result<std::int32_t> callFunction(std::uintptr_t address, int parameters, int pop, std::initializer_list<std::uint32_t> arguments);
Result<std::int32_t> callMethod(std::uintptr_t address, std::uintptr_t thisPointer, int parameters, int pop, std::initializer_list<std::uint32_t> arguments);
Result<float> callFunctionFloat(std::uintptr_t address, std::initializer_list<std::uint32_t> arguments, CallConvention convention = CallConvention::cdeclCall, std::uintptr_t thisPointer = 0);
Result<float> popFloat();

template <typename T>
std::uint32_t nativeArgument(T value) {
    static_assert(sizeof(T) <= 4 && std::is_trivially_copyable_v<T>, "native arguments must fit 32 bits");
    std::uint32_t raw = 0;
    std::memcpy(&raw, &value, sizeof(T));
    return raw;
}

}
```

### Файлы, GXT, буфер обмена, DLL, загрузка — `asi/system.hpp`

```cpp
namespace asi {

Result<void> setGxtEntry(Text key, Text text);
Result<std::string> setFreeGxtEntry(Text text);
std::string getFreeGxtKey();
Result<std::string> getGxtText(Text key);
void clearGxtEntry(Text key);

bool doesFileExist(const std::filesystem::path& path);
bool doesDirectoryExist(const std::filesystem::path& path);
Result<void> createDirectory(const std::filesystem::path& path);
Result<std::filesystem::path> getFolderPath(int csidl);

class FileSearch {
public:
    FileSearch() = default;
    FileSearch(const FileSearch&) = delete;
    FileSearch& operator=(const FileSearch&) = delete;
    FileSearch(FileSearch&& other) noexcept;
    FileSearch& operator=(FileSearch&& other) noexcept;
    ~FileSearch();

    const std::wstring& current() const noexcept { return current_; }
    bool next();
    void close() noexcept;
    bool valid() const noexcept { return handle_ != nullptr; }

private:
    friend Result<FileSearch> findFirstFile(const std::filesystem::path& mask);
    void* handle_ = nullptr;
    std::wstring current_;
};

Result<FileSearch> findFirstFile(const std::filesystem::path& mask);
inline std::optional<std::wstring> findNextFile(FileSearch& search) {
    if (!search.next()) return std::nullopt;
    return search.current();
}
inline void findClose(FileSearch& search) noexcept { search.close(); }

Result<void> setClipboardText(Text text);
Result<std::string> getClipboardText();

struct ModuleHandle {
    void* handle = nullptr;
};

Result<ModuleHandle> loadDynamicLibrary(const std::filesystem::path& library);
Result<void> freeDynamicLibrary(ModuleHandle module);
Result<void*> getDynamicLibraryProcedure(Text procedure, ModuleHandle module);
Result<ModuleHandle> getModuleHandle(Text name);
Result<void*> getModuleProcAddress(Text module, Text procedure);

enum class DownloadStatus { connecting = 1, downloading = 2, finished = 3, failed = 4, cancelled = 5 };

struct DownloadProgress {
    std::uint32_t id = 0;
    DownloadStatus status = DownloadStatus::connecting;
    std::uint64_t received = 0;
    std::uint64_t total = 0;
    std::string error;
};

Result<std::uint32_t> downloadUrlToFile(Text url, const std::filesystem::path& file, std::function<void(const DownloadProgress&)> callback = {});
Result<void> cancelDownload(std::uint32_t id);

bool isCleoLoaded();
void reloadScripts();

}
```

### JSON — `asi/json.hpp`

```cpp
namespace asi::json {

class Value;
using Array = std::vector<Value>;
using Object = std::map<std::string, Value, std::less<>>;

enum class Type { null, boolean, number, string, array, object };

class Value {
public:
    Value() = default;
    Value(std::nullptr_t) {}
    Value(bool value) : data_(value) {}
    Value(int value) : data_(static_cast<double>(value)) {}
    Value(unsigned value) : data_(static_cast<double>(value)) {}
    Value(long value) : data_(static_cast<double>(value)) {}
    Value(long long value) : data_(static_cast<double>(value)) {}
    Value(unsigned long long value) : data_(static_cast<double>(value)) {}
    Value(double value) : data_(value) {}
    Value(float value) : data_(static_cast<double>(value)) {}
    Value(const char* value) : data_(std::string(value ? value : "")) {}
    Value(const char8_t* value) : data_(std::string(value ? reinterpret_cast<const char*>(value) : "")) {}
    Value(std::string_view value) : data_(std::string(value)) {}
    Value(std::string value) : data_(std::move(value)) {}
    Value(Array value) : data_(std::make_shared<Array>(std::move(value))) {}
    Value(Object value) : data_(std::make_shared<Object>(std::move(value))) {}
    Value(const Value& other);
    Value(Value&&) noexcept = default;
    Value& operator=(const Value& other);
    Value& operator=(Value&&) noexcept = default;

    static Value array(std::initializer_list<Value> items = {}) { return Value(Array(items)); }
    static Value object() { return Value(Object()); }

    Type type() const noexcept;
    bool isNull() const noexcept { return type() == Type::null; }
    bool isBool() const noexcept { return type() == Type::boolean; }
    bool isNumber() const noexcept { return type() == Type::number; }
    bool isString() const noexcept { return type() == Type::string; }
    bool isArray() const noexcept { return type() == Type::array; }
    bool isObject() const noexcept { return type() == Type::object; }

    bool asBool(bool fallback = false) const noexcept;
    double asNumber(double fallback = 0.0) const noexcept;
    long long asInteger(long long fallback = 0) const noexcept;
    std::string asString(std::string_view fallback = {}) const;

    Array& items();
    const Array& items() const;
    Object& members();
    const Object& members() const;

    Value& operator[](std::string_view key);
    const Value* find(std::string_view key) const;
    Value& operator[](std::size_t index);
    void push(Value value);
    std::size_t size() const noexcept;
    bool contains(std::string_view key) const;
    bool erase(std::string_view key);

    bool operator==(const Value& other) const;

private:
    std::variant<std::monostate, bool, double, std::string, std::shared_ptr<Array>, std::shared_ptr<Object>> data_;
};

struct EncodeOptions {
    bool pretty = false;
    int indent = 2;
    bool sortKeys = true;
};

Result<Value> decode(std::string_view text);
std::string encode(const Value& value, const EncodeOptions& options = {});
Result<Value> load(const std::wstring& path);
Result<void> save(const std::wstring& path, const Value& value, const EncodeOptions& options = {true});

}

namespace asi {

inline Result<json::Value> decodeJson(std::string_view text) { return json::decode(text); }
inline std::string encodeJson(const json::Value& value) { return json::encode(value); }

}
```

### INI — `asi/ini.hpp`

```cpp
namespace asi::inicfg {

enum class Encoding { utf8, gameCodePage };

std::filesystem::path defaultPath();
std::filesystem::path resolve(const std::filesystem::path& name);
Result<json::Value> load(const json::Value& defaults = json::Value::object(), const std::filesystem::path& name = {});
Result<void> save(const json::Value& config, const std::filesystem::path& name = {}, Encoding encoding = Encoding::utf8);
Result<json::Value> parse(std::string_view text, const json::Value& defaults = json::Value::object());
std::string serialize(const json::Value& config);

}
```

### Обёртки опкодов (1448 функций) — `asi/game_opcodes.hpp`

```cpp
namespace asi {

namespace result {

struct createCharAsPassenger {
    bool result = false;
    Ped ped;
};

struct createPickup {
    bool result = false;
    Pickup pickup;
};

struct get2dLinesIntersectPoint {
    bool result = false;
    float X = 0;
    float Y = 0;
};

struct getActiveCameraCoordinates {
    float X = 0;
    float Y = 0;
    float Z = 0;
};

struct getActiveCameraPointAt {
    float X = 0;
    float Y = 0;
    float Z = 0;
};

struct getBeatProximity {
    int int2 = 0;
    int int3 = 0;
    int int4 = 0;
};

struct getCarColours {
    int primaryColor = 0;
    int secondaryColor = 0;
};

struct getCarCoordinates {
    float positionX = 0;
    float positionY = 0;
    float positionZ = 0;
};

struct getCarSpeedVector {
    float vecX = 0;
    float vecY = 0;
    float vecZ = 0;
};

struct getCharCoordinates {
    float positionX = 0;
    float positionY = 0;
    float positionZ = 0;
};

struct getCharVelocity {
    float vecX = 0;
    float vecY = 0;
    float vecZ = 0;
};

struct getCharWeaponInSlot {
    int weapon = 0;
    int ammo = 0;
    Model modelId;
};

struct getClosestCarNode {
    float nodeX = 0;
    float nodeY = 0;
    float nodeZ = 0;
};

struct getClosestCarNodeWithHeading {
    float nodeX = 0;
    float nodeY = 0;
    float nodeZ = 0;
    float angle = 0;
};

struct getClosestCharNode {
    float nodeX = 0;
    float nodeY = 0;
    float nodeZ = 0;
};

struct getClosestStraightRoad {
    float float6 = 0;
    float float7 = 0;
    float float8 = 0;
    float float9 = 0;
    float float10 = 0;
    float float11 = 0;
    float float12 = 0;
};

struct getClothesItem {
    int textureCRC = 0;
    int modelCRC = 0;
};

struct getCurrentDate {
    int day = 0;
    int month = 0;
};

struct getCutsceneOffset {
    bool result = false;
    float X = 0;
    float Y = 0;
    float Z = 0;
};

struct getDeadCharCoordinates {
    float X = 0;
    float Y = 0;
    float Z = 0;
};

struct getDeadCharPickupCoords {
    float coordsX = 0;
    float coordsY = 0;
    float coordsZ = 0;
};

struct getDebugCameraCoordinates {
    float X = 0;
    float Y = 0;
    float Z = 0;
};

struct getDebugCameraPointAt {
    float X = 0;
    float Y = 0;
    float Z = 0;
};

struct getExtraCarColours {
    int tertiaryColor = 0;
    int quaternaryColor = 0;
};

struct getGroupSize {
    int numberOfLeaders = 0;
    int numberOfMembers = 0;
};

struct getHudColour {
    int r = 0;
    int g = 0;
    int b = 0;
    int a = 0;
};

struct getLevelDesignCoordsForObject {
    float X = 0;
    float Y = 0;
    float Z = 0;
};

struct getModelDimensions {
    float x1 = 0;
    float y1 = 0;
    float z1 = 0;
    float x2 = 0;
    float y2 = 0;
    float z2 = 0;
};

struct getNearestTagPosition {
    float X = 0;
    float Y = 0;
    float Z = 0;
};

struct getNthClosestCarNode {
    float X = 0;
    float Y = 0;
    float Z = 0;
};

struct getNthClosestCarNodeWithHeading {
    float X = 0;
    float Y = 0;
    float Z = 0;
    float ZAngle = 0;
};

struct getNumberOfPassengers {
    bool result = false;
    int passengers = 0;
};

struct getObjectCoordinates {
    bool result = false;
    float positionX = 0;
    float positionY = 0;
    float positionZ = 0;
};

struct getObjectRotationVelocity {
    float axisX = 0;
    float axisY = 0;
    float axisZ = 0;
};

struct getObjectVelocity {
    float vecX = 0;
    float vecY = 0;
    float vecZ = 0;
};

struct getOffsetFromCarInWorldCoords {
    float X = 0;
    float Y = 0;
    float Z = 0;
};

struct getOffsetFromCharInWorldCoords {
    float X = 0;
    float Y = 0;
    float Z = 0;
};

struct getOffsetFromObjectInWorldCoords {
    float X = 0;
    float Y = 0;
    float Z = 0;
};

struct getParkingNodeInArea {
    float X = 0;
    float Y = 0;
    float Z = 0;
};

struct getPcMouseMovement {
    float x = 0;
    float y = 0;
};

struct getPickupCoordinates {
    float X = 0;
    float Y = 0;
    float Z = 0;
};

struct getPlayerChar {
    bool result = false;
    Ped ped;
};

struct getPositionOfAnalogueSticks {
    int offset1 = 0;
    int offset2 = 0;
    int offset3 = 0;
    int offset4 = 0;
};

struct getPositionOfEntryExitCharUsed {
    float coordX = 0;
    float coordY = 0;
    float coordZ = 0;
    int angleBits = 0;
};

struct getRandomCarModelInMemory {
    Model modelId;
    int classValue = 0;
};

struct getScriptFireCoords {
    float X = 0;
    float Y = 0;
    float Z = 0;
};

struct getSequenceProgressRecursive {
    int unkProgress1 = 0;
    int unkProgress2 = 0;
};

struct getTimeOfDay {
    int hours = 0;
    int mins = 0;
};

struct getWheelieStats {
    int twowheelstime = 0;
    float twowheelsdistance = 0;
    int wheelietime = 0;
    float wheelieDistance = 0;
    int stoppieTime = 0;
    float stoppieDistance = 0;
};

struct grabEntityOnRopeForObject {
    Vehicle carHandle;
    Ped pedHandle;
    Object objectHandle;
};

struct grabEntityOnWinch {
    Vehicle carHandle;
    Ped pedHandle;
    Object objectHandle;
};

struct isCharInAnySearchlight {
    bool result = false;
    Searchlight searchlight;
};

struct readKillFrenzyStatus {
    bool result = false;
    int status = 0;
};

struct storeWantedLevel {
    bool result = false;
    int level = 0;
};

}

Result<void> activateGarage(Text garage);
Result<void> activateHeliSpeedCheat(Vehicle heli, int power);
Result<void> activateInteriorPeds(bool activate);
Result<void> activateMenuItem(int menu, int row, bool enable);
Result<void> activatePimpCheat(bool enable);
Result<void> activateSaveMenu();
Result<void> addAmmoToChar(Ped ped, int weapon, int ammo);
Result<void> addArmourToChar(Ped ped, int points);
Result<int> addAttractor(float x, float y, float z, float queueAngle, float useAngle, int sequence);
Result<void> addBigGunFlash(float fromX, float fromY, float fromZ, float toX, float toY, float toZ);
Result<Marker> addBlipForCar(Vehicle car);
Result<Marker> addBlipForCarOld(Vehicle car, int unused, bool visibility);
Result<Marker> addBlipForChar(Ped ped);
Result<Marker> addBlipForCharOld(Ped ped, int int2, int int3);
Result<Checkpoint> addBlipForCoord(float atX, float atY, float atZ);
Result<Marker> addBlipForCoordOld(float atX, float atY, float atZ, int color, int flag);
Result<Marker> addBlipForDeadChar(Ped ped);
Result<Marker> addBlipForObject(Object objectValue);
Result<Marker> addBlipForPickup(Pickup pickup);
Result<Marker> addBlipForSearchlight(Searchlight searchlight);
Result<void> addBlood(float atX, float atY, float atZ, float offsetX, float offsetY, float offsetZ, int density, int onActor);
Result<void> addCharDecisionMakerEventResponse(int maker, int event, int taskID, float respect, float hate, float like, float dislike, bool inCar, bool onFoot);
Result<int> addContinuousSound(float atX, float atY, float atZ, int sound);
Result<bool> addExplosion(float atX, float atY, float atZ, int radius);
Result<void> addExplosionNoSound(float pX, float pY, float pZ, int type);
Result<void> addExplosionVariableShake(float atX, float atY, float atZ, int type, float cameraShake);
Result<void> addGroupDecisionMakerEventResponse(int maker, int event, int taskID, float respect, float hate, float like, float dislike, bool inCar, bool onFoot);
Result<void> addHospitalRestart(float atX, float atY, float atZ, float angle, int townNumber);
Result<void> addNextMessageToPreviousBriefs(bool int1);
Result<void> addOneOffSound(float atX, float atY, float atZ, int sound);
Result<void> addPedtypeAsAttractorUser(int attractor, int pedtype);
Result<void> addPoliceRestart(float atX, float atY, float atZ, float angle, int townNumber);
Result<void> addPriceModifier(int item, int price);
Result<void> addSetPiece(int type, float rectX1, float rectY1, float rectX2, float rectY2, float spawnAX, float spawnAY, float headedTowards1X, float headedTowards1Y, float spawnBX, float spawnBY, float headedTowards2X, float headedTowards2Y);
Result<Marker> addShortRangeSpriteBlipForContactPoint(float pX, float pY, float pZ, int icon);
Result<Marker> addShortRangeSpriteBlipForCoord(float atX, float atY, float atZ, int icon);
Result<void> addSmokeParticle(float atX, float atY, float atZ, float velocityX, float velocityY, float velocityZ, int r, int g, int b, int a, float size, float factor);
Result<void> addSparks(float posX, float posY, float posZ, float vecX, float vecY, float vecZ, int density);
Result<int> addSphere(float atX, float atY, float atZ, float radius);
Result<Marker> addSpriteBlipForContactPoint(float atX, float atY, float atZ, int icon);
Result<Marker> addSpriteBlipForCoord(float atX, float atY, float atZ, int type);
Result<void> addStuckCarCheck(Vehicle car, float stuckCheckDistance, int time);
Result<void> addStuckCarCheckWithWarp(Vehicle car, float checkDistance, int time, bool stuck, bool flipped, bool inWater, int numNodesToCheck);
Result<void> addStuntJump(float startX, float startY, float startZ, float radiusX, float radiusY, float radiusZ, float goalX, float goalY, float goalZ, float radius2X, float radius2Y, float radius2Z, float cameraX, float cameraY, float cameraZ, int reward);
Result<void> addToCarRotationVelocity(Vehicle car, float vecX, float vecY, float vecZ);
Result<void> addToObjectRotationVelocity(Object objectValue, float vecX, float vecY, float vecZ);
Result<void> addToObjectVelocity(Object objectValue, float velocityX, float velocityY, float velocityZ);
Result<void> addUpsidedownCarCheck(Vehicle car);
Result<int> addVehicleMod(Vehicle car, Model component);
Result<void> addVelocityRelativeToObjectVelocity(Object objectValue, float vecX, float vecY, float vecZ);
Result<void> allocateStreamedScriptToObject(int externalScript, Model objectModel, int priority, float radius, int groupingId);
Result<void> allocateStreamedScriptToRandomPed(int externalScript, Model actorModel, int priority);
Result<void> allowFixedCameraCollision(bool allow);
Result<void> allowPauseInWidescreen(bool enable);
Result<void> alterWantedLevel(Player playerValue, int wantedLevel);
Result<void> alterWantedLevelNoDrop(Player playerValue, int minimumWantedLevel);
Result<void> anchorBoat(Vehicle boat, bool anchor);
Result<bool> applyBrakesToPlayersCar(Player playerValue, bool apply);
Result<void> applyForceToCar(Vehicle car, float vecX, float vecY, float vecZ, float rotationX, float rotationY, float rotationZ);
Result<bool> areAnyCarCheatsActivated();
Result<bool> areAnyCharsNearChar(Ped ped, float range);
Result<bool> areCreditsFinished();
Result<bool> areMeasurementsInMetres();
Result<bool> areSubtitlesSwitchedOn();
Result<void> attachAnimsToModel(Model modelId, Text IFPFile);
Result<void> attachCameraToChar(Ped ped, float offsetX, float offsetY, float offsetZ, float rotationX, float rotationY, float rotationZ, float tilt, int switchstyle);
Result<void> attachCameraToCharLookAtChar(Ped ped, float offsetX, float offsetY, float offsetZ, int targetActor, float tilt, int switchstyle);
Result<void> attachCameraToVehicle(Vehicle car, float offsetX, float offsetY, float offsetZ, float rotationX, float rotationY, float rotationZ, float tilt, int switchstyle);
Result<void> attachCameraToVehicleLookAtChar(Vehicle car, float offsetX, float offsetY, float offsetZ, Ped ped, float tilt, int switchstyle);
Result<void> attachCameraToVehicleLookAtVehicle(Vehicle car, float offsetX, float offsetY, float offsetZ, int toCar, float tilt, int switchstyle);
Result<void> attachCarToCar(Vehicle car, int toCar, float offsetX, float offsetY, float offsetZ, float rotationX, float rotationY, float rotationZ);
Result<void> attachCarToObject(Vehicle car, Object objectValue, float offsetX, float offsetY, float offsetZ, float rotationX, float rotationY, float rotationZ);
Result<void> attachCharToBike(Ped ped, Vehicle car, float offsetX, float offsetY, float offsetZ, int orientation, float shootingAngle1, float shootingAngle2, int weapon);
Result<void> attachCharToCar(Ped ped, Vehicle car, float offsetX, float offsetY, float offsetZ, int orientation, float shootingAngleLimit, int weapon);
Result<void> attachCharToObject(Ped ped, Object objectValue, float offsetX, float offsetY, float offsetZ, int orientation, float angle, int weapon);
Result<void> attachFxSystemToCharBone(Particle particle, Ped ped, int mode);
Result<void> attachMissionAudioToCar(int audioId, Vehicle car);
Result<void> attachMissionAudioToChar(int id, Ped ped);
Result<void> attachMissionAudioToObject(int id, Object objectValue);
Result<void> attachObjectToCar(Object objectValue, Vehicle car, float offsetX, float offsetY, float offsetZ, float rotationX, float rotationY, float rotationZ);
Result<void> attachObjectToChar(Object objectValue, Ped ped, float offsetX, float offsetY, float offsetZ, float rotationX, float rotationY, float rotationZ);
Result<void> attachObjectToObject(Object objectValue, int toObject, float offsetX, float offsetY, float offsetZ, float rotationX, float rotationY, float rotationZ);
Result<void> attachSearchlightToSearchlightObject(Searchlight searchlight, int tower, int housing, int bulb, float offsetX, float offsetY, float offsetZ);
Result<void> attachTrailerToCab(Vehicle trailer, Vehicle cab);
Result<void> attachWinchToHeli(Vehicle heli, bool magnet);
Result<void> awardPlayerMissionRespect(int respect);
Result<void> boatGotoCoords(Vehicle boat, float toX, float toY, float toZ);
Result<void> boatStop(Vehicle car);
Result<void> breakObject(Object objectValue, int intensity);
Result<void> buildPlayerModel(Player playerValue);
Result<void> burstCarTire(Vehicle car, int tire);
Result<void> buyItem(int item);
Result<bool> cameraIsVectorMoveRunning();
Result<bool> cameraIsVectorTrackRunning();
Result<void> cameraPersistFov(bool lock);
Result<void> cameraPersistPos(bool lock);
Result<void> cameraPersistTrack(bool lock);
Result<void> cameraResetNewScriptables();
Result<void> cameraSetLerpFov(float from, float to, int timelimit, bool smoothTransition);
Result<void> cameraSetShakeSimulationSimple(int type, float timelimit, float intensity);
Result<void> cameraSetVectorMove(float cameraX, float cameraY, float cameraZ, float positionX, float positionY, float positionZ, int time, bool smoothTransition);
Result<void> cameraSetVectorTrack(float pointX, float pointY, float pointZ, float transverseX, float transverseY, float transverseZ, int time, bool smooth);
Result<bool> canCharSeeDeadChar(Ped ped, int pedtype);
Result<void> canTriggerGangWarWhenOnAMission(bool can);
Result<bool> cancelOverrideRestart();
Result<void> carGotoCoordinates(Vehicle car, float driveToX, float driveToY, float driveToZ);
Result<void> carGotoCoordinatesAccurate(Vehicle car, float toX, float toY, float toZ);
Result<void> carGotoCoordinatesRacing(Vehicle car, float toX, float toY, float toZ);
Result<void> carSetIdle(Vehicle car);
Result<void> carWanderRandomly(Vehicle car);
Result<void> changeBlipColour(Marker marker, int color);
Result<void> changeBlipDisplay(Marker marker, int mode);
Result<void> changeBlipScale(Marker marker, int size);
Result<bool> changeCarColour(Vehicle car, int primaryColor, int secondaryColor);
Result<void> changeCarColourFromMenu(int panelID, Vehicle car, int colorslot, int activeRow);
Result<void> changeGarageType(Text garage, int type);
Result<void> changePlaybackToUseAi(Vehicle car);
Result<void> clearAllCharRelationships(Ped ped, int acquaintance);
Result<void> clearAllScriptFireFlags();
Result<void> clearAllScriptRoadblocks();
Result<void> clearArea(float atX, float atY, float atZ, float radius, bool clearProjectilesAndShadows);
Result<void> clearAreaOfCars(float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ);
Result<void> clearAreaOfChars(float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ);
Result<void> clearAttractor(int handleValue);
Result<void> clearCarLastDamageEntity(Vehicle car);
Result<void> clearCarLastWeaponDamage(Vehicle car);
Result<void> clearCharDecisionMakerEventResponse(int maker, int event);
Result<void> clearCharLastDamageEntity(Ped ped);
Result<void> clearCharLastWeaponDamage(Ped ped);
Result<void> clearCharRelationship(Ped ped, int acquaintance, int pedtype);
Result<void> clearCharTasks(Ped ped);
Result<void> clearCharTasksImmediately(Ped ped);
Result<void> clearConversationForChar(Ped ped);
Result<void> clearCutscene();
Result<void> clearExtraColours(bool fade);
Result<void> clearGroupDecisionMakerEventResponse(int maker, int event);
Result<void> clearHeliOrientation(Vehicle heli);
Result<void> clearHelp();
Result<void> clearLastBuildingModelShotByPlayer(Player playerValue);
Result<void> clearLoadedShop();
Result<void> clearLookAt(Ped ped);
Result<void> clearMissionAudio(int id);
Result<void> clearObjectLastWeaponDamage(Object objectValue);
Result<void> clearObjectPath(int int1);
Result<void> clearOnscreenCounter(ScmVar var);
Result<void> clearOnscreenTimer(ScmVar var);
Result<void> clearPrints();
Result<void> clearRelationship(int acquaintance, int pedtype, int toPedtype);
Result<void> clearSequenceTask(int task);
Result<void> clearSkip();
Result<void> clearSmallPrints();
Result<void> clearSpecificZonesToTriggerGangWar();
Result<void> clearThisBigPrint(Text textValue);
Result<void> clearThisPrint(Text textValue);
Result<void> clearThisPrintBigNow(int style);
Result<void> clearWantedLevel(Player playerValue);
Result<void> clearWantedLevelInGarage();
Result<void> closeAllCarDoors(Vehicle car);
Result<void> closeGarage(Text garage);
Result<void> closeSequenceTask(int task);
Result<void> connectLods(Object objectValue, Object lod);
Result<void> controlCarDoor(Vehicle car, int door, int unlatch, float angle);
Result<void> controlCarHydraulics(Vehicle car, float f1, float f2, float f3, float f4);
Result<void> controlMovableVehiclePart(Vehicle car, float angle);
Result<float> convertMetresToFeet(float meters);
Result<int> convertMetresToFeetInt(int metric);
Result<int> copyCharDecisionMaker(Ped ped);
Result<int> copyGroupDecisionMaker(int group);
Result<int> copySharedCharDecisionMaker(int from);
Result<void> createBirds(float x1, float y1, float z1, float x2, float y2, float z2, int flag1, int flag2);
Result<Vehicle> createCar(Model modelId, float atX, float atY, float atZ);
Result<int> createCarGenerator(float atX, float atY, float atZ, float angle, Model modelId, int color1, int color2, bool forceSpawn, int alarm, int doorLock, int minDelay, int maxDelay);
Result<int> createCarGeneratorWithPlate(float atX, float atY, float atZ, float angle, Model modelId, int color1, int color2, bool forceSpawn, int alarm, int doorLock, int minDelay, int maxDelay, Text plate);
Result<Ped> createChar(int pedtype, Model modelId, float atX, float atY, float atZ);
Result<result::createCharAsPassenger> createCharAsPassenger(Vehicle car, Model pedtype, int modelValue, int passengerSeat);
Result<Ped> createCharAtAttractor(int pedtype, Model modelValue, int attractor, int initialTask);
Result<Ped> createCharInsideCar(Vehicle car, Model pedtype, int modelValue);
Result<Checkpoint> createCheckpoint(int type, float atX, float atY, float atZ, float pointX, float pointY, float pointZ, float radius);
Result<Object> createCutsceneObject(Model modelId);
Result<void> createEmergencyServicesCar(Model car, float X, float Y, float Z);
Result<Pickup> createForsalePropertyPickup(float pX, float pY, float pZ, int price, Text gxtString);
Result<Particle> createFxSystem(Text particle, float pX, float pY, float pZ, int type);
Result<Particle> createFxSystemOnCar(Text particle, Vehicle car, float offsetX, float offsetY, float offsetZ, int type);
Result<Particle> createFxSystemOnCarWithDirection(Text particle, Vehicle car, float offsetX, float offsetY, float offsetZ, float rotationX, float rotationY, float rotationZ, int type);
Result<Particle> createFxSystemOnChar(Text particle, Ped ped, float offsetX, float offsetY, float offsetZ, int type);
Result<Particle> createFxSystemOnCharWithDirection(Text particle, Ped ped, float offsetX, float offsetY, float offsetZ, float rotationX, float rotationY, float rotationZ, int type);
Result<Particle> createFxSystemOnObject(Text particle, Object objectValue, float offsetX, float offsetY, float offsetZ, int type);
Result<Particle> createFxSystemOnObjectWithDirection(Text particle, Object objectValue, float offsetX, float offsetY, float offsetZ, float rotationX, float rotationY, float rotationZ, int flag);
Result<int> createGroup(int type);
Result<Pickup> createHorseshoePickup(float atX, float atY, float atZ);
Result<Pickup> createLockedPropertyPickup(float pX, float pY, float pZ, Text gxtString);
Result<int> createMenu(Text title, float posX, float posY, float width, int columns, bool interactive, bool background, int alignment);
Result<int> createMenuGrid(Text gxtString, int positionX, int positionY, float width, int columns, bool interactive, bool background, int alignment);
Result<Vehicle> createMissionTrain(int type, float atX, float atY, float atZ, bool direction);
Result<Pickup> createMoneyPickup(float atX, float atY, float atZ, int cash, bool permanenceFlag);
Result<Object> createObject(Model modelId, float atX, float atY, float atZ);
Result<Object> createObjectNoOffset(Model modelId, float atX, float atY, float atZ);
Result<Pickup> createOysterPickup(float atX, float atY, float atZ);
Result<result::createPickup> createPickup(Model modelId, int type, float atX, float atY, float atZ);
Result<Pickup> createPickupWithAmmo(Model modelId, int type, int ammo, float atX, float atY, float atZ);
Result<Player> createPlayer(int playerIndex, float atX, float atY, float atZ);
Result<Pickup> createProtectionPickup(float atX, float atY, float atZ, int int4, int int5);
Result<void> createRandomCarForCarPark(float coordsX, float coordsY, float coordsZ, float zAngle);
Result<Ped> createRandomChar(float atX, float atY, float atZ);
Result<Ped> createRandomCharAsDriver(Vehicle car);
Result<Ped> createRandomCharAsPassenger(Vehicle car, int seat);
Result<void> createScriptRoadblock(float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ, int type);
Result<Searchlight> createSearchlight(float atX, float atY, float atZ, float targetX, float targetY, float targetZ, float radius1, float radius2);
Result<Searchlight> createSearchlightOnVehicle(Vehicle car, float offsetX, float offsetY, float offsetZ, float targetX, float targetY, float targetZ, float radius, float radius2);
Result<Pickup> createSnapshotPickup(float atX, float atY, float atZ);
Result<int> createSwatRope(int pedtype, Model modelId, float X, float Y, float Z);
Result<Marker> createUser3dMarker(float atX, float atY, float atZ, int color);
Result<void> customPlateDesignForNextCar(Model modelNumplate, int townTexture);
Result<void> customPlateForNextCar(Model modelId, Text numberplate);
Result<void> damageCarDoor(Vehicle car, int door);
Result<void> damageCarPanel(Vehicle car, int door);
Result<void> damageChar(Ped ped, int health, bool affectArmour);
Result<void> deactivateGarage(Text garage);
Result<void> declareMissionFlag(ScmVar flag);
Result<void> decrementFloatStat(int stat, float floatValue);
Result<void> decrementIntStat(int stat, int intValue);
Result<void> deleteAllTrains();
Result<void> deleteCar(Vehicle car);
Result<void> deleteChar(Ped ped);
Result<void> deleteCheckpoint(Checkpoint checkpoint);
Result<void> deleteMenu(int menu);
Result<void> deleteMissionTrain(Vehicle train);
Result<void> deleteMissionTrains();
Result<void> deleteObject(Object objectValue);
Result<void> deletePlayer(Player playerValue);
Result<void> deleteSearchlight(Searchlight searchlight);
Result<void> detachCar(Vehicle car, float X, float Y, float Z, bool collisionDetection);
Result<void> detachCharFromCar(Ped ped);
Result<void> detachObject(Object objectValue, float X, float Y, float Z, bool collisionDetection);
Result<void> detachTrailerFromCab(Vehicle trailer, Vehicle cab);
Result<void> disableAllEntryExits(bool disable);
Result<void> disableCharSpeech(Ped ped, bool disable);
Result<void> disableHeliAudio(Vehicle helicopter, bool disable);
Result<void> disablePlayerSprint(Player playerValue, bool mode);
Result<void> displayCarNames(bool show);
Result<void> displayHud(bool enable);
Result<void> displayNonMinigameHelpMessages(bool display);
Result<void> displayNthOnscreenCounterWithString(ScmVar textValue, int type, int line, Text gxtString);
Result<void> displayOnscreenCounterWithString(ScmVar var, bool type, Text gxtString);
Result<void> displayOnscreenTimer(ScmVar var, bool countInDirection);
Result<void> displayOnscreenTimerWithString(ScmVar timer, int type, Text gxtString);
Result<void> displayRadar(bool enable);
Result<void> displayText(float posX, float posY, Text gxtString);
Result<void> displayTextWith2Numbers(float x, float y, Text gxtString, int numbersX, int numbersY);
Result<void> displayTextWithFloat(float X, float Y, Text GXT, float valueValue, int flag);
Result<void> displayTextWithNumber(float x, float y, Text gxtString, int number);
Result<void> displayZoneNames(bool show);
Result<bool> do2dRectanglesCollide(float areaX, float areaY, float scaleX, float scaleY, float overlapareaX, float overlapareaY, float overlapscaleX, float overlapscaleY);
Result<void> doCameraBump(float rotationZ, float rotationY);
Result<void> doFade(bool in, int time);
Result<void> doWeaponStuffAtStartOf2pGame();
Result<bool> doesBlipExist(Marker marker);
Result<bool> doesCarHaveHydraulics(Vehicle car);
Result<bool> doesCarHaveStuckCarCheck(Vehicle car);
Result<bool> doesCharExist(Ped ped);
Result<bool> doesDecisionMakerExist(int maker);
Result<bool> doesGroupExist(int group);
Result<bool> doesObjectExist(Object objectValue);
Result<bool> doesObjectHaveThisModel(Object objectValue, Model modelId);
Result<bool> doesPickupExist(Pickup pickup);
Result<bool> doesScriptFireExist(int fire);
Result<bool> doesSearchlightExist(Searchlight searchlight);
Result<bool> doesVehicleExist(Vehicle car);
Result<void> dontRemoveChar(Ped ped);
Result<void> dontRemoveObject(Object objectValue);
Result<void> dontSuppressAnyCarModels();
Result<void> dontSuppressCarModel(Model modelId);
Result<void> drawCorona(float atX, float atY, float atZ, float radius, int type, bool lensflares, int r, int g, int b);
Result<void> drawCrosshair(bool draw);
Result<void> drawLightWithRange(float atX, float atY, float atZ, int r, int g, int b, float radius);
Result<void> drawOddjobTitleBeforeFade(bool flag);
Result<void> drawRect(float positionX, float positionY, float width, float height, int r, int g, int b, int a);
Result<void> drawShadow(Particle particle, float atX, float atY, float atZ, float rotationFactor, float size, int intensity, int flags1, int flags2, int flags3);
Result<void> drawSphere(float atX, float atY, float atZ, float radius);
Result<void> drawSprite(int texture, float positionX, float positionY, float width, float height, int r, int g, int b, int a);
Result<void> drawSpriteWithRotation(int texture, float x, float y, float scaleX, float scaleY, float angle, int r, int g, int b, int a);
Result<void> drawSubtitlesBeforeFade(bool flag);
Result<void> drawWeaponshopCorona(float X, float Y, float Z, float radius, int type, int flare, int r, int g, int b);
Result<void> drawWindow(float cornerAX, float cornerAY, float cornerBX, float cornerBY, Text gxtString, int style);
Result<void> dropObject(Ped ped, bool addQuietSoundEvent);
Result<void> dropSecondObject(Ped ped, bool addQuietSoundEvent);
Result<void> enableAmbientCrime(bool enable);
Result<void> enableBurglaryHouses(bool enable);
Result<void> enableCharSpeech(Ped ped);
Result<void> enableConversation(Ped ped, bool enable);
Result<void> enableCraneControls(bool UP, bool DOWN, bool RELEASE);
Result<void> enableDisabledAttractorsOnObject(Object objectValue, bool enable);
Result<void> enableEntryExitPlayerGroupWarping(float X, float Y, float radius, bool access);
Result<void> ensurePlayerHasDriveByWeapon(Player playerValue, int ammo);
Result<bool> explodeCar(Vehicle car);
Result<void> explodeCarInCutscene(Vehicle car);
Result<void> explodeCarInCutsceneShakeAndBits(Vehicle car, bool shake, bool effect, bool sound);
Result<void> explodeCharHead(Ped ped);
Result<void> extendPatrolRoute(float X, float Y, float Z, Text animation, Text IFPFile);
Result<void> extendRoute(float pointX, float pointY, float pointZ);
Result<void> extinguishFireAtPoint(float atX, float atY, float atZ, float radius);
Result<void> failCurrentMission();
Result<void> failKillFrenzy();
Result<int> fetchNextCard();
Result<int> findMaxNumberOfGroupMembers();
Result<int> findNumberTagsTagged();
Result<bool> findTrainDirection(Vehicle train);
Result<void> finishSettingUpConversation();
Result<void> finishSettingUpConversationNoSubtitles();
Result<void> fireHunterGun(Vehicle car);
Result<void> fireSingleBullet(float fromX, float fromY, float fromZ, float targetX, float targetY, float targetZ, int energy);
Result<void> fixCar(Vehicle car);
Result<void> fixCarDoor(Vehicle car, int door);
Result<void> fixCarPanel(Vehicle car, int componentB);
Result<void> fixCarTire(Vehicle car, int tire);
Result<void> flashHudObject(int hudComponent);
Result<void> flushPatrolRoute();
Result<void> flushRoute();
Result<void> forceAllVehicleLightsOff(bool off);
Result<void> forceBigMessageAndCounter(bool stayOnScreen);
Result<void> forceCarLights(Vehicle car, int lights);
Result<void> forceDeathRestart();
Result<void> forceInteriorLightingForPlayer(Player playerValue, bool force);
Result<bool> forceWeather(int weather);
Result<bool> forceWeatherNow(int weather);
Result<void> freezeCarPosition(Vehicle car, bool locked);
Result<void> freezeCarPositionAndDontLoadCollision(Vehicle car, bool keep);
Result<void> freezeCharPosition(Ped ped, bool locked);
Result<void> freezeCharPositionAndDontLoadCollision(Ped ped, bool keep);
Result<void> freezeObjectPosition(Object objectValue, bool freeze);
Result<void> freezeOnscreenTimer(bool timer);
Result<result::get2dLinesIntersectPoint> get2dLinesIntersectPoint(float l1x1, float l1y1, float l1x2, float l1y2, float l2x1, float l2y1, float l2x2, float l2y2);
Result<result::getActiveCameraCoordinates> getActiveCameraCoordinates();
Result<result::getActiveCameraPointAt> getActiveCameraPointAt();
Result<int> getActiveInterior();
Result<int> getAmmoInCharWeapon(Ped ped, int intValue);
Result<float> getAngleBetween2dVectors(float vecX, float vecY, float vecX2, float vecY2);
Result<Model> getAvailableVehicleMod(Vehicle car, int poolIndex);
Result<result::getBeatProximity> getBeatProximity(int track);
Result<int> getBeatTrackStatus();
Result<float> getCameraFov();
Result<int> getCarBlockingCar(Vehicle car);
Result<Vehicle> getCarCharIsUsing(Ped ped);
Result<result::getCarColours> getCarColours(Vehicle car);
Result<result::getCarCoordinates> getCarCoordinates(Vehicle car);
Result<int> getCarDoorLockStatus(Vehicle car);
Result<float> getCarForwardX(Vehicle car);
Result<float> getCarForwardY(Vehicle car);
Result<float> getCarHeading(Vehicle car);
Result<int> getCarHealth(Vehicle car);
Result<float> getCarMass(Vehicle car);
Result<Model> getCarModel(int intValue);
Result<int> getCarModelValue(Model modelId);
Result<float> getCarMovingComponentOffset(Vehicle car);
Result<float> getCarPitch(Vehicle car);
Result<float> getCarRoll(Vehicle car);
Result<float> getCarSpeed(Vehicle car);
Result<result::getCarSpeedVector> getCarSpeedVector(Vehicle car);
Result<float> getCarUprightValue(Vehicle car);
Result<int> getCharActiveInterior(Ped ped);
Result<float> getCharAnimCurrentTime(Ped ped, Text animation);
Result<float> getCharAnimTotalTime(Ped ped, Text animation);
Result<int> getCharArmour(Ped ped);
Result<result::getCharCoordinates> getCharCoordinates(Ped ped);
Result<float> getCharHeading(Ped ped);
Result<int> getCharHealth(Ped ped);
Result<float> getCharHeightAboveGround(Ped ped);
Result<int> getCharHighestPriorityEvent(Ped ped);
Result<Model> getCharModel(Ped ped);
Result<float> getCharSpeed(Ped ped);
Result<int> getCharSwimState(Ped ped);
Result<result::getCharVelocity> getCharVelocity(Ped ped);
Result<result::getCharWeaponInSlot> getCharWeaponInSlot(Ped ped, int slot);
Result<int> getCityFromCoords(float X, float Y, float Z);
Result<int> getCityPlayerIsIn(Player playerValue);
Result<result::getClosestCarNode> getClosestCarNode(float closestToX, float closestToY, float closestToZ);
Result<result::getClosestCarNodeWithHeading> getClosestCarNodeWithHeading(float X, float Y, float Z);
Result<result::getClosestCharNode> getClosestCharNode(float closestToX, float closestToY, float closestToZ);
Result<Object> getClosestStealableObject(float X, float Y, float Z, float radius);
Result<result::getClosestStraightRoad> getClosestStraightRoad(float atX, float atY, float atZ, float height, float radius);
Result<result::getClothesItem> getClothesItem(Player playerValue, int bodypart);
Result<int> getCollectable1sCollected();
Result<int> getControllerMode();
Result<Model> getCurrentCarMod(Vehicle car, int slot);
Result<int> getCurrentCharWeapon(Ped ped);
Result<result::getCurrentDate> getCurrentDate();
Result<int> getCurrentDayOfWeek();
Result<int> getCurrentLanguage();
Result<int> getCurrentPopulationZoneType();
Result<int> getCurrentVehiclePaintjob(Vehicle car);
Result<result::getCutsceneOffset> getCutsceneOffset();
Result<int> getCutsceneTime();
Result<result::getDeadCharCoordinates> getDeadCharCoordinates(Ped ped);
Result<result::getDeadCharPickupCoords> getDeadCharPickupCoords(Ped ped);
Result<result::getDebugCameraCoordinates> getDebugCameraCoordinates();
Result<result::getDebugCameraPointAt> getDebugCameraPointAt();
Result<float> getDistanceBetweenCoords2d(float x1, float y1, float x2, float y2);
Result<float> getDistanceBetweenCoords3d(float x1, float y1, float z1, float x2, float y2, float z2);
Result<float> getDoorAngleRatio(Vehicle car, int door);
Result<Ped> getDriverOfCar(Vehicle car);
Result<result::getExtraCarColours> getExtraCarColours(Vehicle car);
Result<bool> getFadingStatus();
Result<float> getFloatStat(int stat);
Result<int> getGameTimer();
Result<float> getGroundZFor3dCoord(float atX, float atY, float atZ);
Result<int> getGroupMember(int group, int member);
Result<result::getGroupSize> getGroupSize(int group);
Result<int> getHashKey(Text string);
Result<int> getHavocCausedByPlayer(int int1);
Result<float> getHeadingFromVector2d(float pX, float pY);
Result<result::getHudColour> getHudColour(int interfaceValue);
Result<int> getIntStat(int stat);
Result<int> getItemInShop(int index);
Result<result::getLevelDesignCoordsForObject> getLevelDesignCoordsForObject(Object objectValue, int triggerId);
Result<std::string> getLoadedShop();
Result<int> getMaxWantedLevel();
Result<int> getMaximumNumberOfPassengers(Vehicle car);
Result<int> getMenuItemAccepted(int menu);
Result<int> getMenuItemSelected(int menu);
Result<int> getMinutesToTimeOfDay(int hours, int minutes);
Result<result::getModelDimensions> getModelDimensions(Model modelId);
Result<std::string> getNameOfEntryExitCharUsed(Ped ped);
Result<std::string> getNameOfInfoZone(float atX, float atY, float atZ);
Result<std::string> getNameOfItem(int item);
Result<std::string> getNameOfZone(float X, float Y, float Z);
Result<result::getNearestTagPosition> getNearestTagPosition(float X, float Y, float Z);
Result<result::getNthClosestCarNode> getNthClosestCarNode(float X, float Y, float Z, int type);
Result<result::getNthClosestCarNodeWithHeading> getNthClosestCarNodeWithHeading(float forX, float forY, float forZ, int direction);
Result<int> getNumAvailablePaintjobs(Vehicle car);
Result<int> getNumCarColours(Vehicle car);
Result<int> getNumOfModelsKilledByPlayer(Player playerValue, Model modelId);
Result<int> getNumberOfFiresInArea(float x1, float y1, float z1, float x2, float y2, float z2);
Result<int> getNumberOfFiresInRange(float atX, float atY, float atZ, float radius);
Result<int> getNumberOfFollowers(Ped ped);
Result<int> getNumberOfInstancesOfStreamedScript(int externalScript);
Result<int> getNumberOfItemsInShop();
Result<result::getNumberOfPassengers> getNumberOfPassengers(Vehicle car);
Result<float> getObjectAnimCurrentTime(Object objectValue, Text animation);
Result<result::getObjectCoordinates> getObjectCoordinates(Object objectValue);
Result<float> getObjectHeading(Object objectValue);
Result<int> getObjectHealth(Object objectValue);
Result<float> getObjectMass(int intValue);
Result<Model> getObjectModel(Object objectValue);
Result<result::getObjectRotationVelocity> getObjectRotationVelocity(Object objectValue);
Result<float> getObjectSpeed(Object objectValue);
Result<float> getObjectTurnMass(Object objectValue);
Result<result::getObjectVelocity> getObjectVelocity(Object objectValue);
Result<result::getOffsetFromCarInWorldCoords> getOffsetFromCarInWorldCoords(Vehicle car, float offsetX, float offsetY, float offsetZ);
Result<result::getOffsetFromCharInWorldCoords> getOffsetFromCharInWorldCoords(Ped ped, float offsetX, float offsetY, float offsetZ);
Result<result::getOffsetFromObjectInWorldCoords> getOffsetFromObjectInWorldCoords(Object objectValue, float offsetX, float offsetY, float offsetZ);
Result<int> getPadState(Player playerValue, int key);
Result<result::getParkingNodeInArea> getParkingNodeInArea(float x1, float y1, float z1, float x2, float y2, float z2);
Result<result::getPcMouseMovement> getPcMouseMovement();
Result<int> getPedType(Ped ped);
Result<int> getPercentageTaggedInArea(float x1, float y1, float x2, float y2);
Result<result::getPickupCoordinates> getPickupCoordinates(Pickup pickup);
Result<int> getPlaneUndercarriagePosition(int plane);
Result<result::getPlayerChar> getPlayerChar(Player playerValue);
Result<int> getPlayerGroup(Player playerValue);
Result<int> getPlayerInCarCameraMode();
Result<int> getPlayerMaxArmour(Player playerValue);
Result<int> getPlayerMoney(Player playerValue);
Result<result::getPositionOfAnalogueSticks> getPositionOfAnalogueSticks(int joystick);
Result<result::getPositionOfEntryExitCharUsed> getPositionOfEntryExitCharUsed(Ped ped);
Result<int> getPriceOfItem(int item);
Result<float> getProgressPercentage();
Result<int> getRadioChannel();
Result<Vehicle> getRandomCarInSphereNoSave(float X, float Y, float Z, float radius, int modelValue);
Result<result::getRandomCarModelInMemory> getRandomCarModelInMemory(bool unk);
Result<Vehicle> getRandomCarOfTypeInAngledAreaNoSave(float x1, float y1, float x2, float y2, float angle, int int6);
Result<Vehicle> getRandomCarOfTypeInArea(float cornerAX, float cornerAY, float cornerBX, float cornerBY, Model modelId);
Result<Vehicle> getRandomCarOfTypeInAreaNoSave(float x1, float y1, float x2, float y2, Model modelId);
Result<Ped> getRandomCharInAreaOffsetNoSave(float sphereX, float sphereY, float sphereZ, float radiusX, float radiusY, float radiusZ);
Result<Ped> getRandomCharInSphere(float X, float Y, float Z, float radius, bool pedtypeCivilian, bool gang, bool prostitute);
Result<Ped> getRandomCharInSphereNoBrain(float X, float Y, float Z, float radius);
Result<Ped> getRandomCharInSphereOnlyDrugsBuyers(float X, float Y, float Z, float radius);
Result<Ped> getRandomCharInZone(Text zone, bool pedtype, bool gang, bool criminal_prostitute);
Result<int> getRandomCopInArea(float float1, float float2, float float3, float float4, bool int5, bool int6, bool int7, bool int8, bool int9);
Result<Vehicle> getRemoteControlledCar(Player playerValue);
Result<void> getRidOfPlayerProstitute();
Result<float> getRopeHeightForObject(int magnet);
Result<result::getScriptFireCoords> getScriptFireCoords(int fire);
Result<int> getScriptTaskStatus(Ped ped, int task);
Result<int> getSequenceProgress(Ped ped);
Result<result::getSequenceProgressRecursive> getSequenceProgressRecursive(Ped ped);
Result<int> getShoppingExtraInfo(int item, int flag);
Result<float> getSoundLevelAtCoords(Ped ped, float X, float Y, float Z);
Result<int> getStringWidth(Text gxtString);
Result<int> getStringWidthWithNumber(Text gxtString, int number);
Result<int> getTerritoryUnderControlPercentage();
Result<result::getTimeOfDay> getTimeOfDay();
Result<int> getTotalNumberOfPedsKilledByPlayer(Player playerValue);
Result<int> getTrainCaboose(Vehicle train);
Result<int> getTrainCarriage(Vehicle train, int handleValue);
Result<Ped> getUserOfClosestMapAttractor(float sphereX, float sphereY, float sphereZ, float radius, Model modelId, Text externalScriptNamed);
Result<int> getVehicleClass(Vehicle car);
Result<int> getVehicleModType(Model component);
Result<float> getWaterHeightAtCoords(float atX, float atY, bool ignoreWaves);
Result<int> getWeapontypeModel(int id);
Result<int> getWeapontypeSlot(int id);
Result<result::getWheelieStats> getWheelieStats(Player playerValue);
Result<int> getZoneDealerStrength(Text zone);
Result<int> getZoneGangStrength(Text zone, int gang);
Result<void> giveMeleeAttackToChar(Ped ped, int fightingStyle, int moves);
Result<void> giveNonPlayerCarNitro(Vehicle car);
Result<void> givePlayerClothes(Player playerValue, int texture, int modelValue, int bodypart);
Result<void> givePlayerClothesOutsideShop(Player playerValue, Text clothes, Text modelValue, int bodyPart);
Result<void> givePlayerMoney(Player playerValue, int money);
Result<void> giveRemoteControlledCarToPlayer(Player playerValue, float float2, float float3, float float4);
Result<void> giveRemoteControlledModelToPlayer(Player playerValue, float atX, float atY, float atZ, float angle, Model RCModel);
Result<void> giveVehiclePaintjob(int set, int paintjob);
Result<void> giveWeaponToChar(Ped ped, int weapon, int ammo);
Result<result::grabEntityOnRopeForObject> grabEntityOnRopeForObject(int magnet);
Result<result::grabEntityOnWinch> grabEntityOnWinch(Vehicle heli);
Result<bool> hasAnimationLoaded(Text animation);
Result<bool> hasCarBeenDamagedByCar(Vehicle car, Vehicle byCar);
Result<bool> hasCarBeenDamagedByChar(Vehicle car, Ped byActor);
Result<bool> hasCarBeenDamagedByWeapon(Vehicle car, int weapon);
Result<bool> hasCarBeenResprayed(Vehicle car);
Result<bool> hasCarRecordingBeenLoaded(int path);
Result<bool> hasCharBeenArrested(Ped ped);
Result<bool> hasCharBeenDamagedByCar(Ped ped, Vehicle byCar);
Result<bool> hasCharBeenDamagedByChar(Ped ped, Ped byActor);
Result<bool> hasCharBeenDamagedByWeapon(Ped ped, int weapon);
Result<bool> hasCharBeenPhotographed(Ped ped);
Result<bool> hasCharGotWeapon(Ped ped, int weapon);
Result<bool> hasCharSpottedChar(Ped ped, Ped ped2);
Result<bool> hasCharSpottedCharInFront(Ped ped, Ped ped2);
Result<bool> hasCutsceneFinished();
Result<bool> hasCutsceneLoaded();
Result<bool> hasDeatharrestBeenExecuted();
Result<bool> hasGameJustReturnedFromFrontend();
Result<bool> hasImportGarageSlotBeenFilled(int int1, int int2);
Result<bool> hasLanguageChanged();
Result<bool> hasMissionAudioFinished(int id);
Result<bool> hasMissionAudioLoaded(int id);
Result<bool> hasModelLoaded(Model modelId);
Result<bool> hasObjectBeenDamaged(Object objectValue);
Result<bool> hasObjectBeenDamagedByWeapon(Object objectValue, int type);
Result<bool> hasObjectBeenPhotographed(Object objectValue);
Result<bool> hasObjectBeenUprooted(Object objectValue);
Result<bool> hasObjectCollidedWithAnything(Object objectValue);
Result<bool> hasObjectOfTypeBeenSmashed(float X, float Y, float Z, float radius, Model modelId);
Result<bool> hasPickupBeenCollected(Pickup pickup);
Result<bool> hasPlayerBoughtItem(int item);
Result<bool> hasResprayHappened(int garageIndex);
Result<bool> hasSaveGameFinished();
Result<bool> hasSpecialCharacterLoaded(int id);
Result<bool> hasStreamedScriptLoaded(int script);
Result<bool> hasTrainDerailed(Vehicle train);
Result<bool> hasVehicleModLoaded(Model component);
Result<void> heliAttackPlayer(Vehicle heli, Player playerValue, float radius);
Result<void> heliFollowEntity(Vehicle heli, Ped ped, Vehicle car, float radius);
Result<void> heliGotoCoords(Vehicle heli, float toX, float toY, float toZ, float altitudeMin, float altitudeMax);
Result<void> heliKeepEntityInView(Vehicle heli, Ped ped, Vehicle car, float distance, float minAltitude);
Result<void> heliLandAtCoords(Vehicle heli, float X, float Y, float Z, float minaltitude, float maxaltitude);
Result<void> hideAllFrontendBlips(bool hide);
Result<void> hideCharWeaponForScriptedCutscene(Ped ped, bool hide);
Result<void> highlightMenuItem(int panel, int row, bool highlight);
Result<void> ignoreHeightDifferenceFollowingNodes(Ped ped, bool ignore);
Result<void> improveCarByCheating(Vehicle car, bool affectedByCheats);
Result<void> increasePlayerMaxArmour(Player playerValue, int increase);
Result<void> increasePlayerMaxHealth(Player playerValue, int increase);
Result<void> incrementFloatStat(int stat, float add);
Result<void> incrementFloatStatNoMessage(int stat, float valueValue);
Result<void> incrementIntStat(int stat, int add);
Result<void> incrementIntStatNoMessage(int stat, int valueValue);
Result<void> initZonePopulationSettings();
Result<void> initialiseObjectPath(int int1, float float2);
Result<bool> is2playerGameGoingOn();
Result<bool> isAnyPickupAtCoords(float pickupX, float pickupY, float pickupZ);
Result<bool> isAreaOccupied(float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ, bool solid, bool car, bool actor, bool objectValue, bool particle);
Result<bool> isAttachedPlayerHeadingAchieved(Player playerValue);
Result<bool> isBigVehicle(Vehicle car);
Result<bool> isButtonPressed(Player playerValue, int key);
Result<bool> isCarDead(Vehicle car);
Result<bool> isCarDoorDamaged(Vehicle car, int door);
Result<bool> isCarDoorFullyOpen(Vehicle car, int door);
Result<bool> isCarInAirProper(Vehicle car);
Result<bool> isCarInArea2d(Vehicle car, float cornerAX, float cornerAY, float cornerBX, float cornerBY, bool sphere);
Result<bool> isCarInArea3d(Vehicle car, float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ, bool sphere);
Result<bool> isCarInWater(Vehicle car);
Result<bool> isCarLowRider(Vehicle car);
Result<bool> isCarModel(Vehicle car, Model modelId);
Result<bool> isCarOnFire(Vehicle car);
Result<bool> isCarOnScreen(Vehicle car);
Result<bool> isCarPassengerSeatFree(Vehicle car, int seat);
Result<bool> isCarStopped(Vehicle car);
Result<bool> isCarStoppedInArea2d(Vehicle car, float cornerAX, float cornerAY, float cornerBX, float cornerBY, bool sphere);
Result<bool> isCarStoppedInArea3d(Vehicle car, float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ, bool sphere);
Result<bool> isCarStreetRacer(Vehicle car);
Result<bool> isCarStuck(Vehicle car);
Result<bool> isCarStuckOnRoof(Vehicle car);
Result<bool> isCarTireBurst(Vehicle car, int tire);
Result<bool> isCarTouchingCar(Vehicle car1, Vehicle car2);
Result<bool> isCarUpright(Vehicle car);
Result<bool> isCarUpsidedown(Vehicle car);
Result<bool> isCarVisiblyDamaged(Vehicle car);
Result<bool> isCarWaitingForWorldCollision(Vehicle car);
Result<bool> isCharAtScriptedAttractor(Ped ped, int attractor);
Result<bool> isCharAttachedToAnyCar(Ped ped);
Result<bool> isCharDead(Ped ped);
Result<bool> isCharDucking(Ped ped);
Result<bool> isCharGettingInToACar(Ped ped);
Result<bool> isCharHeadMissing(Ped ped);
Result<bool> isCharHoldingObject(Ped ped, Object objectValue);
Result<bool> isCharInAir(Ped ped);
Result<bool> isCharInAngledArea2d(Ped ped, float x1, float y1, float x2, float y2, float angle, bool sphere);
Result<bool> isCharInAngledArea3d(Ped ped, float x1, float y1, float z1, float x2, float y2, float z2, float angle, bool sphere);
Result<bool> isCharInAngledAreaInCar2d(Ped ped, float x1, float y1, float x2, float y2, float angle, bool sphere);
Result<bool> isCharInAngledAreaInCar3d(Ped ped, float x1, float y1, float z1, float x2, float y2, float z2, float depth, bool flag);
Result<bool> isCharInAngledAreaOnFoot2d(Ped ped, float x1, float y1, float x2, float y2, float angle, bool sphere);
Result<bool> isCharInAngledAreaOnFoot3d(Ped ped, float x1, float y1, float z1, float x2, float y2, float z2, float angle, bool sphere);
Result<bool> isCharInAnyBoat(Ped ped);
Result<bool> isCharInAnyCar(Ped ped);
Result<bool> isCharInAnyHeli(Ped ped);
Result<bool> isCharInAnyPlane(Ped ped);
Result<bool> isCharInAnyPoliceVehicle(Ped ped);
Result<result::isCharInAnySearchlight> isCharInAnySearchlight(Ped ped);
Result<bool> isCharInAnyTrain(Ped ped);
Result<bool> isCharInArea2d(Ped ped, float cornerAX, float cornerAY, float cornerBX, float cornerBY, bool sphere);
Result<bool> isCharInArea3d(Ped ped, float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ, bool sphere);
Result<bool> isCharInAreaInCar2d(Ped ped, float cornerAX, float cornerAY, float cornerBX, float cornerBY, bool sphere);
Result<bool> isCharInAreaInCar3d(Ped ped, float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ, bool sphere);
Result<bool> isCharInAreaOnFoot2d(Ped ped, float cornerAX, float cornerAY, float cornerBX, float cornerBY, bool sphere);
Result<bool> isCharInAreaOnFoot3d(Ped ped, float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ, bool sphere);
Result<bool> isCharInCar(Ped ped, Vehicle car);
Result<bool> isCharInFlyingVehicle(Ped ped);
Result<bool> isCharInModel(Ped ped, Model carModel);
Result<bool> isCharInSearchlight(Searchlight searchlight, Ped ped);
Result<bool> isCharInTaxi(Ped ped);
Result<bool> isCharInWater(Ped ped);
Result<bool> isCharInZone(Ped ped, Text zoneName);
Result<bool> isCharMale(Ped ped);
Result<bool> isCharModel(Ped ped, Model modelId);
Result<bool> isCharOnAnyBike(Ped ped);
Result<bool> isCharOnFoot(Ped ped);
Result<bool> isCharOnScreen(Ped ped);
Result<bool> isCharPlayingAnim(Ped ped, Text animation);
Result<bool> isCharRespondingToEvent(Ped ped, int event);
Result<bool> isCharShooting(Ped ped);
Result<bool> isCharShootingInArea(Ped ped, float cornerAX, float cornerAY, float cornerBX, float cornerBY, bool highlightArea);
Result<bool> isCharSittingInAnyCar(Ped ped);
Result<bool> isCharSittingInCar(Ped ped, Vehicle car);
Result<bool> isCharStopped(Ped ped);
Result<bool> isCharStoppedInAngledArea2d(Ped ped, float x1, float y1, float x2, float y2, float height, bool flag);
Result<bool> isCharStoppedInAngledArea3d(Ped ped, float x1, float y1, float z1, float x2, float y2, float z2, float depth, bool flag);
Result<bool> isCharStoppedInAngledAreaInCar2d(Ped ped, float x1, float y1, float x2, float y2, float height, bool flag);
Result<bool> isCharStoppedInAngledAreaInCar3d(Ped ped, float x1, float y1, float z1, float x2, float y2, float z2, float depth, bool flag);
Result<bool> isCharStoppedInAngledAreaOnFoot2d(Ped ped, float x1, float y1, float x2, float y2, float angle, bool sphere);
Result<bool> isCharStoppedInAngledAreaOnFoot3d(Ped ped, float x1, float y1, float z1, float x2, float y2, float z2, float depth, bool flag);
Result<bool> isCharStoppedInArea2d(Ped ped, float cornerAX, float cornerAY, float cornerBX, float cornerBY, bool sphere);
Result<bool> isCharStoppedInArea3d(Ped ped, float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ, bool sphere);
Result<bool> isCharStoppedInAreaInCar2d(Ped ped, float cornerAX, float cornerAY, float cornerBX, float cornerBY, bool sphere);
Result<bool> isCharStoppedInAreaInCar3d(Ped ped, float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ, bool sphere);
Result<bool> isCharStoppedInAreaOnFoot2d(Ped ped, float cornerAX, float cornerAY, float cornerBX, float cornerBY, bool sphere);
Result<bool> isCharStoppedInAreaOnFoot3d(Ped ped, float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ, bool sphere);
Result<bool> isCharStuckUnderCar(Ped ped);
Result<bool> isCharSwimming(Ped ped);
Result<bool> isCharTalking(Ped ped);
Result<bool> isCharTouchingChar(Ped ped, Ped ped2);
Result<bool> isCharTouchingObject(Ped ped, Object objectValue);
Result<bool> isCharTouchingObjectOnFoot(Ped ped, Object objectValue);
Result<bool> isCharTouchingVehicle(Ped ped, Vehicle car);
Result<bool> isCharUsingMapAttractor(Ped ped);
Result<bool> isCharWaitingForWorldCollision(Ped ped);
Result<bool> isClosestObjectOfTypeSmashedOrDamaged(Model modelId, float atX, float atY, float atZ, float radius, bool smashed, bool damaged);
Result<bool> isConversationAtNode(Ped ped, Text gxtString);
Result<bool> isCopVehicleInArea3dNoSave(float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ);
Result<bool> isCurrentCharWeapon(Ped ped, int weapon);
Result<bool> isDebugCameraOn();
Result<bool> isEmergencyServicesVehicle(Vehicle car);
Result<bool> isExplosionInArea(int explosionType, float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ);
Result<bool> isFlameInAngledArea2d(float x1, float y1, float x2, float y2, float angle, bool sphere);
Result<bool> isFlameInAngledArea3d(float x1, float y1, float z1, float x2, float y2, float z2, float angle, bool sphere);
Result<bool> isGangWarFightingGoingOn();
Result<bool> isGangWarGoingOn();
Result<bool> isGarageClosed(Text garage);
Result<bool> isGarageOpen(Text garage);
Result<bool> isGroupLeader(Ped ped, int group);
Result<bool> isGroupMember(Ped ped, int group);
Result<bool> isHelpMessageBeingDisplayed();
Result<bool> isLastBuildingModelShotByPlayer(Player playerValue, Model modelId);
Result<bool> isLineOfSightClear(float fromX, float fromY, float fromZ, float toX, float toY, float toZ, bool checkBuildings, bool checkVehicles, bool checkActors, bool checkObjects, bool checkParticles);
Result<bool> isMessageBeingDisplayed();
Result<bool> isMinigameInProgress();
Result<bool> isModelAvailable(Model modelId);
Result<bool> isModelInCdimage(Model modelId);
Result<bool> isMoneyPickupAtCoords(float atX, float atY, float atZ);
Result<bool> isMouseUsingVerticalInversion();
Result<bool> isNextStationAllowed(Vehicle train);
Result<bool> isNightVisionActive();
Result<bool> isObjectAttached(Object objectValue);
Result<bool> isObjectInAngledArea2d(Object objectValue, float x1, float y1, float x2, float y2, float radius, bool sphere);
Result<bool> isObjectInAngledArea3d(Object objectValue, float x1, float y1, float z1, float x2, float y2, float z2, float depth, bool flag);
Result<bool> isObjectInArea2d(Object objectValue, float cornerAX, float cornerAY, float cornerBX, float cornerBY, bool sphere);
Result<bool> isObjectInArea3d(Object objectValue, float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ, bool flag);
Result<bool> isObjectInWater(Object objectValue);
Result<bool> isObjectIntersectingWorld(Object objectValue);
Result<bool> isObjectOnScreen(Object objectValue);
Result<bool> isObjectPlayingAnim(Object objectValue, Text anim);
Result<bool> isObjectStatic(Object objectValue);
Result<bool> isObjectWithinBrainActivationRange(Object objectValue);
Result<bool> isPcUsingJoypad();
Result<bool> isPcVersion();
Result<bool> isPlaybackGoingOnForCar(Vehicle car);
Result<bool> isPlayerClimbing(Player playerValue);
Result<bool> isPlayerControlOn(Player playerValue);
Result<bool> isPlayerControllable(Player playerValue);
Result<bool> isPlayerDead(Player playerValue);
Result<bool> isPlayerInInfoZone(Player playerValue, Text zone);
Result<bool> isPlayerInPositionForConversation(Ped ped);
Result<bool> isPlayerInRemoteMode(Player playerValue);
Result<bool> isPlayerInShortcutTaxi(Player playerValue);
Result<bool> isPlayerPerformingStoppie(Player playerValue);
Result<bool> isPlayerPerformingWheelie(Player playerValue);
Result<bool> isPlayerPlaying(Player playerValue);
Result<bool> isPlayerPressingHorn(Player playerValue);
Result<bool> isPlayerTargettingAnything(Player playerValue);
Result<bool> isPlayerTargettingChar(Player playerValue, Ped ped);
Result<bool> isPlayerTargettingObject(Player playerValue, Object objectValue);
Result<bool> isPlayerUsingJetpack(Player playerValue);
Result<bool> isPlayerWearing(Player playerValue, Text textureName, int texturePart);
Result<bool> isPointObscuredByAMissionEntity(float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ);
Result<bool> isPointOnScreen(float sphereX, float sphereY, float sphereZ, float radius);
Result<bool> isProceduralInteriorActive(int interior);
Result<bool> isProjectileInArea(float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ);
Result<bool> isPs2KeyboardKeyJustPressed(int key);
Result<bool> isPs2KeyboardKeyPressed(int key);
Result<bool> isRelationshipSet(int acquaintance, int ofActors, int toActors);
Result<bool> isScriptFireExtinguished(int fire);
Result<bool> isSkipCutsceneButtonPressed();
Result<bool> isSkipWaitingForScriptToFadeIn();
Result<bool> isSniperBulletInArea(float float1, float float2, float float3, float float4, float float5, float float6);
Result<bool> isThisHelpMessageBeingDisplayed(Text gxtString);
Result<bool> isThisModelABoat(Model modelId);
Result<bool> isThisModelACar(Model modelId);
Result<bool> isThisModelAHeli(Model modelId);
Result<bool> isThisModelAPlane(Model modelId);
Result<bool> isTrailerAttachedToCab(Vehicle trailer, Vehicle car);
Result<bool> isVehicleAttached(Vehicle car);
Result<bool> isVehicleInSearchlight(int intValue, Vehicle car);
Result<bool> isVehicleOnAllWheels(Vehicle car);
Result<bool> isVehicleTouchingObject(Vehicle car, Object objectValue);
Result<bool> isWantedLevelGreater(Player playerValue, int level);
Result<bool> isWidescreenOnInOptions();
Result<void> killFxSystem(Particle particle);
Result<void> killFxSystemNow(Particle particle);
Result<float> limitAngle(float angle);
Result<void> limitTwoPlayerDistance(float distance);
Result<void> linkObjectToInterior(Object objectValue, int interior);
Result<void> listenToPlayerGroupCommands(Ped ped, bool listen);
Result<void> loadAllModelsNow();
Result<void> loadAndLaunchMissionInternal(int mission);
Result<int> loadCharDecisionMaker(int type);
Result<void> loadCutscene(Text cutscene);
Result<int> loadGroupDecisionMaker(int type);
Result<void> loadMissionAudio(int asId, int name);
Result<void> loadMissionText(Text table);
Result<void> loadPathNodesInArea(float x1, float y1, float x2, float y2);
Result<void> loadPrices(Text shopping);
Result<void> loadScene(float atX, float atY, float atZ);
Result<void> loadSceneInDirection(float coordX, float coordY, float coordZ, float angle);
Result<void> loadShop(Text shopping);
Result<void> loadSpecialCharacter(Text gxtString, int id);
Result<void> loadSpecialModel(Model modelId, Text gxtString);
Result<void> loadSplashScreen(Text gxtString);
Result<bool> locateCar2d(Vehicle car, float pointX, float pointY, float radiusX, float radiusY, bool sphere);
Result<bool> locateCar3d(Vehicle car, float sphereX, float sphereY, float sphereZ, float radiusX, float radiusY, float radiusZ, bool sphere);
Result<bool> locateCharAnyMeans2d(Ped ped, float pointX, float pointY, float radiusX, float radiusY, bool sphere);
Result<bool> locateCharAnyMeans3d(Ped ped, float sphereX, float sphereY, float sphereZ, float radiusX, float radiusY, float radiusZ, bool sphere);
Result<bool> locateCharAnyMeansCar2d(Ped ped, Vehicle car, float radiusX, float radiusY, bool sphere);
Result<bool> locateCharAnyMeansCar3d(Ped ped, Vehicle car, float radiusX, float radiusY, float radiusZ, bool flag);
Result<bool> locateCharAnyMeansChar2d(Ped ped, Ped nearPed, float radiusX, float radiusY, bool sphere);
Result<bool> locateCharAnyMeansChar3d(Ped ped, Ped nearPed, float radiusX, float radiusY, float radiusZ, bool sphere);
Result<bool> locateCharAnyMeansObject2d(Ped ped, Object objectValue, float radiusX, float radiusY, bool sphere);
Result<bool> locateCharAnyMeansObject3d(Ped ped, Object objectValue, float radiusX, float radiusY, float radiusZ, bool sphere);
Result<bool> locateCharInCar2d(Ped ped, float pointX, float pointY, float radiusX, float radiusY, bool sphere);
Result<bool> locateCharInCar3d(Ped ped, float sphereX, float sphereY, float sphereZ, float radiusX, float radiusY, float radiusZ, bool sphere);
Result<bool> locateCharInCarCar2d(Ped ped, Vehicle car, float radiusX, float radiusY, bool sphere);
Result<bool> locateCharInCarCar3d(Ped ped, Vehicle car, float radiusX, float radiusY, float radiusZ, bool flag);
Result<bool> locateCharInCarChar2d(Ped ped, Ped nearPed, float radiusX, float radiusY, bool sphere);
Result<bool> locateCharInCarChar3d(Ped ped, Ped nearPed, float radiusX, float radiusY, float radiusZ, bool sphere);
Result<bool> locateCharInCarObject2d(Ped ped, Object objectValue, float radiusX, float radiusY, bool sphere);
Result<bool> locateCharInCarObject3d(Ped ped, Object objectValue, float radiusX, float radiusY, float radiusZ, bool sphere);
Result<bool> locateCharOnFoot2d(Ped ped, float pointX, float pointY, float radiusX, float radiusY, bool sphere);
Result<bool> locateCharOnFoot3d(Ped ped, float sphereX, float sphereY, float sphereZ, float radiusX, float radiusY, float radiusZ, bool sphere);
Result<bool> locateCharOnFootCar2d(Ped ped, Vehicle car, float radiusX, float radiusY, bool flag);
Result<bool> locateCharOnFootCar3d(Ped ped, Vehicle car, float radiusX, float radiusY, float radiusZ, bool flag);
Result<void> locateCharOnFootChar2d(Ped ped, Ped nearPed, float radiusX, float radiusY, bool sphere);
Result<bool> locateCharOnFootChar3d(Ped ped, Ped nearPed, float radiusX, float radiusY, float radiusZ, bool sphere);
Result<bool> locateCharOnFootObject2d(Ped ped, Object objectValue, float radiusX, float radiusY, bool sphere);
Result<bool> locateCharOnFootObject3d(Ped ped, Object objectValue, float radiusX, float radiusY, float radiusZ, bool sphere);
Result<bool> locateObject2d(Object objectValue, float X, float Y, float radiusX, float radiusY, bool sphere);
Result<bool> locateObject3d(Object objectValue, float X, float Y, float Z, float radiusX, float radiusY, float radiusZ, bool flag);
Result<bool> locateStoppedCar2d(Vehicle car, float pointX, float pointY, float radiusX, float radiusY, bool sphere);
Result<bool> locateStoppedCar3d(Vehicle car, float sphereX, float sphereY, float sphereZ, float radiusX, float radiusY, float radiusZ, bool sphere);
Result<bool> locateStoppedCharAnyMeans2d(Ped ped, float pointX, float pointY, float radiusX, float radiusY, bool sphere);
Result<bool> locateStoppedCharAnyMeans3d(Ped ped, float sphereX, float sphereY, float sphereZ, float radiusX, float radiusY, float radiusZ, bool sphere);
Result<bool> locateStoppedCharInCar2d(Ped ped, float pointX, float pointY, float radiusX, float radiusY, bool sphere);
Result<bool> locateStoppedCharInCar3d(Ped ped, float sphereX, float sphereY, float sphereZ, float radiusX, float radiusY, float radiusZ, bool sphere);
Result<bool> locateStoppedCharOnFoot2d(Ped ped, float pointX, float pointY, float radiusX, float radiusY, bool sphere);
Result<bool> locateStoppedCharOnFoot3d(Ped ped, float sphereX, float sphereY, float sphereZ, float radiusX, float radiusY, float radiusZ, bool sphere);
Result<void> lockCarDoors(Vehicle car, int status);
Result<void> lockDoor(Object door, bool locked);
Result<void> makeHeliComeCrashingDown(Vehicle heli);
Result<void> makeObjectTargettable(Object objectValue, bool targetable);
Result<void> makePlayerFireProof(Player playerValue, bool fireproof);
Result<void> makePlayerGangDisappear();
Result<void> makePlayerGangReappear();
Result<void> makePlayerSafe(Player playerValue);
Result<void> makeRoomInPlayerGangForMissionPeds(int missionFollowerCount);
Result<void> manageAllPopulation();
Result<void> markCarAsConvoyCar(Vehicle car, bool convoy);
Result<void> markCarAsNoLongerNeeded(Vehicle car);
Result<void> markCharAsNoLongerNeeded(Ped ped);
Result<void> markMissionTrainAsNoLongerNeeded(Vehicle train);
Result<void> markMissionTrainsAsNoLongerNeeded();
Result<void> markModelAsNoLongerNeeded(Model modelId);
Result<void> markObjectAsNoLongerNeeded(Object objectValue);
Result<void> markRoadNodeAsDontWander(float atX, float atY, float atZ);
Result<void> markStreamedScriptAsNoLongerNeeded(int externalScript);
Result<void> markVehicleModAsNoLongerNeeded(Model component);
Result<void> moveSearchlightBetweenCoords(Searchlight searchlight, float fromX, float fromY, float fromZ, float toX, float toY, float toZ, float speed);
Result<void> noSpecialCameraForThisGarage(int int1);
Result<void> openCarDoor(Vehicle car, int door);
Result<void> openCarDoorABit(Vehicle car, int door, float rotation);
Result<void> openGarage(Text garage);
Result<int> openSequenceTask();
Result<void> overrideNextRestart(float atX, float atY, float atZ, float angle);
Result<void> pauseCurrentBeatTrack(bool paused);
Result<void> pausePlaybackRecordedCar(Vehicle car);
Result<void> performSequenceTask(Ped ped, int task);
Result<void> performSequenceTaskFromProgress(Ped ped, int sequence, int startIndex, int nestedStartIndex);
Result<void> placeObjectRelativeToCar(Object objectValue, Vehicle car, float offsetX, float offsetY, float offsetZ);
Result<void> planeAttackPlayer(int hydra, Player playerValue, float radius);
Result<void> planeAttackPlayerUsingDogFight(int hydra, Player playerValue, float radius);
Result<void> planeFlyInDirection(int plane, float direction, float altitudemin, float altitudemax);
Result<void> planeFollowEntity(int plane, Ped ped, Vehicle car, float radius);
Result<void> planeGotoCoords(int plane, float X, float Y, float Z, float z1, float z2);
Result<void> planeStartsInAir(int hydra);
Result<void> playAndKillFxSystem(Particle particle);
Result<void> playBeatTrack();
Result<void> playFxSystem(Particle particle);
Result<void> playMissionAudio(int id);
Result<void> playMissionPassedTune(int music);
Result<bool> playObjectAnim(Object objectValue, Text animation, Text IFPFile, float blendDelta, bool loop, bool lockLastFrame);
Result<void> playerEnteredBuildingsiteCrane();
Result<void> playerEnteredDockCrane();
Result<void> playerEnteredLasVegasCrane();
Result<void> playerEnteredQuarryCrane();
Result<void> playerLeftCrane();
Result<void> playerMadeProgress(int progress);
Result<void> playerTakeOffGoggles(Player playerValue, bool useAnim);
Result<void> pointCameraAtCar(Vehicle car, int mode, int switchstyle);
Result<void> pointCameraAtChar(Ped ped, int mode, int switchstyle);
Result<void> pointCameraAtPoint(float pointAtX, float pointAtY, float pointAtZ, int switchstyle);
Result<void> pointSearchlightAtChar(Searchlight searchlight, Ped ped, float speed);
Result<void> pointSearchlightAtCoord(Searchlight searchlight, float toX, float toY, float toZ, float speed);
Result<void> pointSearchlightAtVehicle(Searchlight searchlight, Vehicle car, float speed);
Result<void> policeHeliChaseEntity(Vehicle heli, Ped ped, Vehicle car, float radius);
Result<void> policeRadioMessage(float float1, float float2, float float3);
Result<void> popCarBoot(Vehicle car);
Result<void> popCarDoor(Vehicle car, int door, bool visible);
Result<void> popCarPanel(Vehicle car, int component, bool effectFlag);
Result<void> preloadBeatTrack(int soundtrack);
Result<void> printBig(Text gxtString, int time, int style);
Result<bool> printBigQ(Text gxtString, int time, int style);
Result<void> printHelp(Text gxtString);
Result<void> printHelpForever(Text textValue);
Result<void> printHelpForeverWithNumber(Text textValue, int number);
Result<void> printStringInStringNow(Text gxtString, Text string, int time1, int time2);
Result<void> printText(Text gxtString, int time, int flag);
Result<void> printTextNow(Text gxtString, int time, int flag);
Result<void> printWith2NumbersBig(Text gxtString, int numbers1, int numbers2, int time, int style);
Result<void> printWith2NumbersNow(Text gxtString, int numbers1, int numbers2, int time, int flag);
Result<void> printWith3Numbers(Text gxtString, int numbers1, int numbers2, int numbers3, int time, int flag);
Result<void> printWith4Numbers(Text gxtString, int numbers1, int numbers2, int numbers3, int numbers4, int time, int flag);
Result<void> printWith4NumbersNow(Text gxtString, int numbers1, int numbers2, int numbers3, int numbers4, int time, int flag);
Result<void> printWith6Numbers(Text gxtString, int numbers1, int numbers2, int numbers3, int numbers4, int numbers5, int numbers6, int time, int flag);
Result<bool> printWithNumber(Text gxtString, int number, int time, int flag);
Result<bool> printWithNumberBig(Text gxtString, int number, int time, int style);
Result<bool> printWithNumberNow(Text gxtString, int number, int time, int flag);
Result<void> randomPassengerSay(Vehicle car, int context);
Result<result::readKillFrenzyStatus> readKillFrenzyStatus();
Result<void> registerAttractorScriptBrainForCodeUse(int scriptId, Text script);
Result<void> registerBestPosition(int stat, float floatValue);
Result<void> registerFastestTime(int stat, int to);
Result<void> registerFloatStat(int stat, float valueValue);
Result<void> registerHighestScore(int int1, int int2);
Result<void> registerIntStat(int stat, int intValue);
Result<void> registerMissionGiven();
Result<void> registerMissionPassed(Text mission);
Result<void> registerOddjobMissionPassed();
Result<void> registerScriptBrainForCodeUse(int id, Text scriptName);
Result<void> releaseEntityFromRopeForObject(int magnet);
Result<void> releaseEntityFromWinch(Vehicle heli);
Result<void> releasePathNodes();
Result<void> releaseTwoPlayerDistance();
Result<void> releaseWeather();
Result<void> removeAllCharWeapons(Ped ped);
Result<void> removeAllScriptFires();
Result<void> removeAnimation(Text animation);
Result<void> removeBlip(Marker marker);
Result<void> removeCarRecording(int path);
Result<void> removeCharElegantly(Ped ped);
Result<void> removeCharFromCarMaintainPosition(Ped ped, Vehicle car);
Result<void> removeCharFromGroup(Ped ped);
Result<void> removeDecisionMaker(int maker);
Result<void> removeGroup(int group);
Result<void> removeIpl(Text group);
Result<void> removeIplDiscreetly(Text group);
Result<void> removeObjectElegantly(Object objectValue);
Result<void> removeOilPuddlesInArea(float x1, float y1, float x2, float y2);
Result<bool> removePickup(Pickup pickup);
Result<void> removePriceModifier(int item);
Result<void> removeRcBuggy();
Result<void> removeScriptFire(int fire);
Result<void> removeSound(int sound);
Result<void> removeSphere(int sphere);
Result<void> removeStreamedScript(int externalScript);
Result<void> removeStuckCarCheck(Vehicle car);
Result<void> removeUpsidedownCarCheck(Vehicle car);
Result<void> removeUser3dMarker(Marker marker);
Result<void> removeVehicleMod(Vehicle car, int componentId);
Result<void> removeWeaponFromChar(Ped ped, int weapon);
Result<void> reportMissionAudioEventAtCar(Vehicle car, int event);
Result<void> reportMissionAudioEventAtChar(Ped ped, int event);
Result<void> reportMissionAudioEventAtObject(int at, int event);
Result<void> reportMissionAudioEventAtPosition(float atX, float atY, float atZ, int event);
Result<void> requestAnimation(Text animation);
Result<void> requestCarRecording(int path);
Result<void> requestCollision(float X, float Y);
Result<void> requestIpl(Text group);
Result<void> requestModel(Model modelId);
Result<void> requestVehicleMod(Model component);
Result<void> resetHavocCausedByPlayer(int int1);
Result<void> resetNumOfModelsKilledByPlayer(Player playerValue);
Result<void> resetStuffUponResurrection();
Result<void> resetVehicleCameraTweak();
Result<void> resetVehicleHydraulics(Vehicle car);
Result<void> restoreCamera();
Result<void> restoreCameraJumpcut();
Result<void> restoreCarModState();
Result<void> restoreClock();
Result<void> restoreClothesState();
Result<bool> rotateObject(Object objectValue, float fromAngle, float toAngle, bool flag);
Result<void> selectWeaponsForVehicle(Vehicle car, bool gun);
Result<void> setActiveMenuItem(int panel, int activeRow);
Result<void> setAircraftCarrierSamSite(bool enable);
Result<void> setAllCarsCanBeDamaged(bool enable);
Result<void> setAllTaxisHaveNitro(bool toggle);
Result<void> setAlwaysDraw3dMarkers(bool set);
Result<void> setAnimGroupForChar(Ped ped, Text style);
Result<void> setArea51SamSite(bool enable);
Result<void> setAreaName(Text gxtString);
Result<void> setBlipAlwaysDisplayOnZoomedRadar(Marker marker, bool displayAlways);
Result<void> setBlipAsFriendly(Marker marker, bool friendly);
Result<void> setBlipEntryExit(Marker marker, float X, float Y, float radius);
Result<void> setBoatCruiseSpeed(Vehicle boat, float speed);
Result<void> setCameraBehindPlayer();
Result<void> setCameraInFrontOfChar(Ped ped);
Result<void> setCameraInFrontOfPlayer();
Result<void> setCameraPositionUnfixed(float xAngle, float zAngle);
Result<void> setCameraZoom(int mode);
Result<void> setCanBurstCarTires(Vehicle car, bool vulnerability);
Result<void> setCanResprayCar(Vehicle car, bool sprayable);
Result<void> setCarAlwaysCreateSkids(Vehicle car, bool enable);
Result<void> setCarAsMissionCar(Vehicle car);
Result<void> setCarAvoidLevelTransitions(Vehicle car, bool avoidLevelTransitions);
Result<void> setCarCanBeDamaged(Vehicle car, bool enable);
Result<void> setCarCanBeVisiblyDamaged(Vehicle car, bool can);
Result<void> setCarCanGoAgainstTraffic(Vehicle car, bool can);
Result<void> setCarCollision(Vehicle car, bool collision);
Result<void> setCarCoordinates(Vehicle car, float atX, float atY, float atZ);
Result<void> setCarCoordinatesNoOffset(Vehicle car, float X, float Y, float Z);
Result<void> setCarCruiseSpeed(Vehicle car, float maxSpeed);
Result<bool> setCarDensityMultiplier(float multiplier);
Result<void> setCarDrivingStyle(Vehicle car, int behaviour);
Result<void> setCarEngineBroken(Vehicle car, bool broken);
Result<void> setCarEngineOn(Vehicle car, bool on);
Result<void> setCarEscortCarFront(Vehicle car, Vehicle followCar);
Result<void> setCarEscortCarLeft(Vehicle car, Vehicle followCar);
Result<void> setCarEscortCarRear(Vehicle car, Vehicle followCar);
Result<void> setCarEscortCarRight(Vehicle car, Vehicle followCar);
Result<void> setCarFollowCar(Vehicle car, int followCar, float radius);
Result<void> setCarForwardSpeed(Vehicle car, float speed);
Result<void> setCarHeading(Vehicle car, float angle);
Result<void> setCarHealth(Vehicle car, int health);
Result<bool> setCarHeavy(Vehicle car, bool heavy);
Result<void> setCarHydraulics(Vehicle car, bool hydraulics);
Result<void> setCarLightsOn(Vehicle car, bool lights);
Result<void> setCarMission(Vehicle car, int driverBehaviour);
Result<void> setCarModelComponents(Model car, int variation1, int variation2);
Result<void> setCarOnlyDamagedByPlayer(Vehicle car, bool enabled);
Result<void> setCarProofs(Vehicle car, bool BP, bool FP, bool EP, bool CP, bool MP);
Result<void> setCarRamCar(Vehicle car, Vehicle car2);
Result<void> setCarRandomRouteSeed(Vehicle car, int routeSeed);
Result<void> setCarRoll(Vehicle car, float roll);
Result<void> setCarRotationVelocity(Vehicle car, float vecX, float vecY, float vecZ);
Result<void> setCarStatus(Vehicle car, int action);
Result<void> setCarStayInFastLane(Vehicle car, bool flag);
Result<void> setCarStayInSlowLane(Vehicle car, bool stay);
Result<void> setCarStraightLineDistance(Vehicle car, int radius);
Result<void> setCarStrong(Vehicle car, bool strong);
Result<void> setCarTempAction(Vehicle car, int action, int time);
Result<void> setCarTraction(Vehicle car, float traction);
Result<void> setCarVisible(Vehicle car, bool visible);
Result<void> setCarWatertight(Vehicle car, bool watertight);
Result<void> setCharAccuracy(Ped ped, int accuracy);
Result<void> setCharAllowedToDuck(Ped ped, bool enable);
Result<void> setCharAmmo(Ped ped, int weapon, int ammo);
Result<void> setCharAnimCurrentTime(Ped ped, Text animation, float time);
Result<void> setCharAnimPlayingFlag(Ped ped, Text animation, bool flag);
Result<void> setCharAnimSpeed(Ped ped, Text animation, float speed);
Result<void> setCharBleeding(Ped ped, bool bleeding);
Result<void> setCharBulletproofVest(Ped ped, bool enable);
Result<void> setCharCanBeKnockedOffBike(Ped ped, bool can);
Result<void> setCharCanBeShotInVehicle(Ped ped, bool can);
Result<void> setCharCantBeDraggedOut(Ped ped, bool locked);
Result<void> setCharCollision(Ped ped, bool enable);
Result<void> setCharCoordinates(Ped ped, float posX, float posY, float posZ);
Result<void> setCharCoordinatesDontWarpGang(Ped ped, float X, float Y, float Z);
Result<void> setCharCoordinatesDontWarpGangNoOffset(Ped ped, float atX, float atY, float atZ);
Result<void> setCharCoordinatesNoOffset(Ped ped, float atX, float atY, float atZ);
Result<void> setCharDecisionMaker(Ped ped, int maker);
Result<void> setCharDropsWeaponsWhenDead(Ped ped, bool droppable);
Result<void> setCharDrownsInWater(Ped ped, bool drowns);
Result<void> setCharDruggedUp(Ped ped, bool druggedUp);
Result<void> setCharFireDamageMultiplier(Ped ped, float multiplier);
Result<void> setCharForceDieInCar(Ped ped, bool stayInCarWhenDead);
Result<void> setCharGetOutUpsideDownCar(Ped ped, bool canGetOut);
Result<void> setCharHasUsedEntryExit(Ped ped, float X, float Y, float radius);
Result<void> setCharHeading(Ped ped, float angle);
Result<void> setCharHealth(Ped ped, int health);
Result<void> setCharInterior(Ped ped, int interior);
Result<void> setCharIsChrisCriminal(Ped ped, bool flag);
Result<void> setCharIsTargetPriority(Ped ped, bool targetPriority);
Result<void> setCharKeepTask(Ped ped, bool keepTasks);
Result<void> setCharKindaStayInSamePlace(Ped ped, bool stay);
Result<void> setCharMaxHealth(Ped ped, int health);
Result<void> setCharMoney(Ped ped, int money);
Result<void> setCharNeverLeavesGroup(Ped ped, bool set);
Result<void> setCharNeverTargetted(Ped ped, bool untargetable);
Result<void> setCharOnlyDamagedByPlayer(Ped ped, bool enabled);
Result<void> setCharProofs(Ped ped, bool BP, bool FP, bool EP, bool CP, bool MP);
Result<void> setCharRelationship(Ped ped, int acquaintance, int pedtype);
Result<void> setCharRotation(Ped ped, float vecX, float vecY, float vecZ);
Result<int> setCharSayContext(Ped ped, int speech);
Result<int> setCharSayContextImportant(Ped ped, int soundslot, bool flags1, bool flags2, bool flags3);
Result<void> setCharSayScript(Ped ped, int sound, bool flags1, bool flags2, bool flags3);
Result<void> setCharShootRate(Ped ped, int rate);
Result<void> setCharSignalAfterKill(Ped ped, bool signal);
Result<void> setCharStayInCarWhenJacked(Ped ped, bool stay);
Result<void> setCharStayInSamePlace(Ped ped, bool enabled);
Result<void> setCharSuffersCriticalHits(Ped ped, bool enable);
Result<void> setCharSwimSpeed(Ped ped, float speed);
Result<void> setCharUsesCollisionClosestObjectOfType(float sphereX, float sphereY, float sphereZ, float radius, Model modelId, bool solid, Ped ped);
Result<void> setCharUsesUpperbodyDamageAnimsOnly(Ped ped, bool uninterupted);
Result<void> setCharVelocity(Ped ped, float vecX, float vecY, float vecZ);
Result<void> setCharVisible(Ped ped, bool visible);
Result<void> setCharWantedByPolice(Ped ped, bool wanted);
Result<void> setCharWeaponSkill(Ped ped, int skill);
Result<void> setCheckpointCoords(Checkpoint checkpoint, float X, float Y, float Z);
Result<void> setCheckpointHeading(Checkpoint checkpoint, float angle);
Result<void> setCinemaCamera(bool lock);
Result<void> setClosestEntryExitFlag(float atX, float atY, float radius, int bitmask, bool flag);
Result<void> setCollectable1Total(int total);
Result<void> setCoordBlipAppearance(Checkpoint checkpoint, int type);
Result<void> setCreateRandomCops(bool enable);
Result<void> setCreateRandomGangMembers(bool enable);
Result<void> setCurrentCharWeapon(Ped ped, int weapon);
Result<void> setCutsceneAnim(int cutscene, Text anim);
Result<void> setCutsceneModelTexture(Text cutsceneModel, Text textureName);
Result<void> setCutsceneOffset(float posX, float posY, float posZ);
Result<void> setDarknessEffect(bool enable, int valueValue);
Result<void> setDeathWeaponsPersist(Ped ped, bool persist);
Result<void> setDeatharrestState(bool valueValue);
Result<void> setDisableMilitaryZones(bool disable);
Result<void> setDrunkInputDelay(Player playerValue, int handlingResponsiveness);
Result<void> setEnableRcDetonate(bool detonation);
Result<void> setEnableRcDetonateOnContact(bool enable);
Result<void> setEnterCarRangeMultiplier(float float1);
Result<void> setEveryoneIgnorePlayer(Player playerValue, bool ignored);
Result<void> setExtraCarColours(Vehicle car, int tertiaryColor, int quaternaryColor);
Result<void> setExtraColours(int color, bool fade);
Result<void> setExtraHospitalRestartPoint(float X, float Y, float Z, float radius, float angle);
Result<void> setExtraPoliceStationRestartPoint(float X, float Y, float Z, float radius, float angle);
Result<void> setFadingColour(int r, int g, int b);
Result<void> setFirstPersonInCarCameraMode(bool enable);
Result<void> setFixedCameraPosition(float positionX, float positionY, float positionZ, float rotationX, float rotationY, float rotationZ);
Result<void> setFloatStat(int stat, float floatValue);
Result<void> setFollowNodeThresholdDistance(Ped ped, float dist);
Result<void> setForceRandomCarModel(Model modelId);
Result<void> setFreeHealthCare(Player playerValue, bool free);
Result<void> setFreeResprays(bool enable);
Result<void> setFreebiesInVehicle(Vehicle car, bool containsGoodies);
Result<void> setGangWarsActive(bool enable);
Result<void> setGangWarsTrainingMission(bool set);
Result<void> setGangWeapons(int gang, int weapons1, int weapons2, int weapons3);
Result<void> setGarageResprayFree(Text garage, bool free);
Result<void> setGenerateCarsAroundCamera(bool int1);
Result<void> setGroupDecisionMaker(int group, int maker);
Result<void> setGroupDefaultTaskAllocator(int group, int command);
Result<void> setGroupFollowStatus(int group, bool status);
Result<void> setGroupLeader(int group, Ped ped);
Result<void> setGroupMember(int group, Ped ped);
Result<void> setGroupSeparationRange(int group, float range);
Result<void> setGroupSequence(int group, int sequence);
Result<void> setGunshotSenseRangeForRiot2(float range);
Result<void> setHasBeenOwnedForCarGenerator(int generator, bool owned);
Result<void> setHeadingForAttachedPlayer(Player playerValue, float toAngle, float rotationSpeed);
Result<void> setHeadingLimitForAttachedChar(Ped ped, int orientation, float limit);
Result<void> setHeathazeEffect(bool enable);
Result<void> setHeliBladesFullSpeed(Vehicle heli);
Result<void> setHeliOrientation(Vehicle heli, float angle);
Result<void> setHeliReachedTargetDistance(Vehicle heli, int dist);
Result<void> setHeliStabiliser(Vehicle heli, bool limiter);
Result<void> setHelpMessageBoxSize(int width);
Result<void> setInformRespectedFriends(Ped ped, float radius, int pedsToScan);
Result<void> setInfraredVision(bool enable);
Result<void> setIntStat(int stat, int intValue);
Result<void> setInteriorVisible(int interior);
Result<void> setInterpolationParameters(float delay, int time);
Result<void> setJamesCarOnPathToPlayer(int int1);
Result<void> setLaRiots(bool enable);
Result<void> setLoadCollisionForCarFlag(Vehicle car, bool enable);
Result<void> setLoadCollisionForCharFlag(Ped ped, bool enable);
Result<void> setMaxFireGenerations(int max);
Result<void> setMaxWantedLevel(int level);
Result<void> setMenuColumn(int menu, int column, Text header, Text data1, Text data2, Text data3, Text data4, Text data5, Text data6, Text data7, Text data8, Text data9, Text data10, Text data11, Text data12);
Result<void> setMenuColumnOrientation(int menu, int column, int alignment);
Result<void> setMenuColumnWidth(int panel, int column, int width);
Result<void> setMenuItemWith2Numbers(int panel, int column, int row, Text gxtString, int numbers1, int numbers2);
Result<void> setMenuItemWithNumber(int panel, int column, int row, Text gxtString, int number);
Result<void> setMessageFormatting(bool priority, int leftmargin, int maxwidth);
Result<void> setMinigameInProgress(bool enable);
Result<void> setMissionAudioPosition(int id, float locationX, float locationY, float locationZ);
Result<void> setMissionRespectTotal(int respect);
Result<void> setMissionTrainCoordinates(Vehicle train, float X, float Y, float Z);
Result<void> setMusicDoesFade(bool enable);
Result<void> setNamedEntryExitFlag(Text interior, int bitmask, bool flag);
Result<void> setNearClip(float clip);
Result<void> setNextDesiredMoveState(int speed);
Result<void> setNightVision(bool enable);
Result<void> setNoResprays(bool enable);
Result<void> setObjectAnimCurrentTime(Object objectValue, Text animation, float progress);
Result<void> setObjectAnimSpeed(Object objectValue, Text animation, float speed);
Result<void> setObjectAsStealable(Object objectValue, bool liftable);
Result<void> setObjectCollision(Object objectValue, bool collision);
Result<void> setObjectCollisionDamageEffect(Object objectValue, bool destructible);
Result<bool> setObjectCoordinates(Object objectValue, float atX, float atY, float atZ);
Result<void> setObjectCoordinatesAndVelocity(Object objectValue, float X, float Y, float Z);
Result<void> setObjectDrawLast(Object objectValue, bool drawLast);
Result<void> setObjectDynamic(Object objectValue, bool moveable);
Result<void> setObjectHeading(Object objectValue, float angle);
Result<void> setObjectHealth(Object objectValue, int health);
Result<void> setObjectMass(Object objectValue, float mass);
Result<void> setObjectOnlyDamagedByPlayer(Object objectValue, bool playerValue);
Result<void> setObjectPathPosition(int int1, float float2);
Result<void> setObjectPathSpeed(int int1, int int2);
Result<void> setObjectProofs(Object objectValue, bool BP, bool FP, bool EP, bool CP, bool MP);
Result<void> setObjectRecordsCollisions(Object objectValue, bool set);
Result<void> setObjectRenderScorched(Object objectValue, bool fireproof);
Result<void> setObjectRotation(Object objectValue, float rotationX, float rotationY, float rotationZ);
Result<void> setObjectRotationVelocity(Object objectValue, float vecX, float vecY, float vecZ);
Result<void> setObjectScale(Object objectValue, float scale);
Result<void> setObjectTurnMass(Object objectValue, float turnMass);
Result<void> setObjectVelocity(Object objectValue, float velocityInDirectionX, float velocityInDirectionY, float velocityInDirectionZ);
Result<void> setObjectVisible(Object objectValue, bool visibility);
Result<void> setOnlyCreateGangMembers(bool enable);
Result<void> setOnscreenCounterFlashWhenFirstDisplayed(ScmVar textValue, bool flashing);
Result<void> setPedDensityMultiplier(float multiplier);
Result<void> setPetrolTankWeakpoint(Vehicle car, bool enabled);
Result<void> setPhotoCameraEffect(bool firstPersonView);
Result<void> setPlaneThrottle(int plane, float throttle);
Result<void> setPlaneUndercarriageUp(int plane, bool set);
Result<void> setPlaybackSpeed(Vehicle car, float speed);
Result<void> setPlayerCanDoDriveBy(Player playerValue, bool mode);
Result<bool> setPlayerControl(Player playerValue, bool canMove);
Result<void> setPlayerDisplayVitalStatsButton(Player playerValue, bool display);
Result<void> setPlayerDrunkenness(Player playerValue, int drunk);
Result<void> setPlayerDuckButton(Player playerValue, bool able);
Result<void> setPlayerEnterCarButton(Player playerValue, bool can);
Result<void> setPlayerFastReload(Player playerValue, bool fastReload);
Result<void> setPlayerFireButton(Player playerValue, bool able);
Result<void> setPlayerGroupRecruitment(Player playerValue, bool enabled);
Result<void> setPlayerGroupToFollowAlways(Player playerValue, bool followAlways);
Result<void> setPlayerGroupToFollowNever(Player playerValue, bool neverFollow);
Result<void> setPlayerInCarCameraMode(int mode);
Result<void> setPlayerIsInStadium(bool set);
Result<void> setPlayerJumpButton(Player playerValue, bool enable);
Result<void> setPlayerModel(Player playerValue, Model modelId);
Result<void> setPlayerMood(Player playerValue, int flag, int time);
Result<void> setPlayerNeverGetsTired(Player playerValue, bool infiniteRun);
Result<void> setPlayerPlayerTargetting(bool can);
Result<void> setPlayerWeaponsScrollable(Player playerValue, bool scrollable);
Result<void> setPlayersCanBeInSeparateCars(bool allow);
Result<bool> setPoliceIgnorePlayer(Player playerValue, bool ignored);
Result<void> setPoolTableCoords(float x1, float y1, float z1, float x2, float y2, float z2);
Result<void> setProgressTotal(int maxProgress);
Result<void> setRadarZoom(int zoom);
Result<void> setRadioChannel(int radioStation);
Result<void> setRadioToPlayersFavouriteStation();
Result<void> setRailtrackResistanceMult(float tracksFriction);
Result<void> setRelationship(int acquaintance, int pedtype, int toPedtype);
Result<void> setRespawnPointForDurationOfMission(float posX, float posY, float posZ);
Result<void> setRopeHeightForObject(int magnet, float length);
Result<void> setScriptCoopGame(bool enable);
Result<void> setScriptLimitToGangSize(int maxFollowers);
Result<void> setSearchlightClipIfColliding(Searchlight searchlight, bool flag);
Result<void> setSenseRange(Ped ped, float accuracy);
Result<void> setSequenceToRepeat(int pack, bool loop);
Result<void> setSpecificZoneToTriggerGangWar(Text zone);
Result<void> setSpritesDrawBeforeFade(bool antialiased);
Result<void> setTagStatusInArea(float x1, float y1, float x2, float y2, bool valueValue);
Result<void> setTankDetonateCars(int tank, bool detonate);
Result<bool> setTargetCarForMissionGarage(Text garage, Vehicle car);
Result<bool> setTaxiLights(Vehicle taxi, bool light);
Result<void> setTextBackground(bool background);
Result<void> setTextCentre(bool centered);
Result<void> setTextCentreSize(float linewidth);
Result<void> setTextColour(int r, int g, int b, int a);
Result<void> setTextDrawBeforeFade(bool int1);
Result<void> setTextDropshadow(int shadow, int r, int g, int b, int a);
Result<void> setTextEdge(int size, int r, int g, int b, int a);
Result<void> setTextFont(int font);
Result<void> setTextJustify(bool alignJustify);
Result<void> setTextProportional(bool proportional);
Result<void> setTextRightJustify(bool alignRight);
Result<void> setTextScale(float sizeX, float sizeY);
Result<void> setTextWrapx(float linewidth);
Result<void> setTimeOfDay(int hours, int minutes);
Result<void> setTimeOneDayForward();
Result<void> setTimeScale(float gamespeed);
Result<void> setTimerBeepCountdownTime(ScmVar timer, int reach);
Result<void> setTotalNumberOfMissions(int totalMissions);
Result<void> setTrainCruiseSpeed(Vehicle train, float speed);
Result<void> setTrainForcedToSlowDown(Vehicle train, bool forced);
Result<void> setTrainSpeed(Vehicle train, float speed);
Result<void> setTwoPlayerCameraMode(bool mode);
Result<void> setUpConversationEndNodeWithScriptedSpeech(Text dialogueGxt, int wav);
Result<void> setUpConversationEndNodeWithSpeech(Text gxtString, int speech);
Result<void> setUpConversationNodeWithScriptedSpeech(Text questionGXT, Text answerYesGXT, Text answerNoGXT, int questionWAV, int answerYesWAV, int answerNoWAV);
Result<void> setUpConversationNodeWithSpeech(Text question, Text answerY, Text answerN, int questionWav, int answerYWav, int answerNWav);
Result<void> setUpSkip(float posX, float posY, float posZ, float angle);
Result<void> setUpSkipAfterMission(float posX, float posY, float posZ, float angle);
Result<void> setUpSkipForSpecificVehicle(float posX, float posY, float posZ, float angle, Vehicle car);
Result<void> setUpSkipForVehicleFinishedByScript(float posX, float posY, float posZ, float angle, Vehicle car);
Result<void> setUpsidedownCarNotDamaged(Vehicle car, bool disableFlippedExplosion);
Result<void> setUsesCollisionOfClosestObjectOfType(float X, float Y, float Z, float radius, Model modelId, bool collisionDetection);
Result<void> setVehicleAirResistanceMultiplier(Vehicle car, float multiplier);
Result<void> setVehicleCameraTweak(Model carModel, float distance, float altitudeMultiplier, float angleX);
Result<void> setVehicleCanBeTargetted(Vehicle car, bool unk);
Result<void> setVehicleDirtLevel(Vehicle car, float level);
Result<void> setVehicleInterior(Vehicle car, int interior);
Result<void> setVehicleIsConsideredByPlayer(Vehicle car, bool accessible);
Result<void> setVehicleToFadeIn(Vehicle car, int flag);
Result<void> setVisibilityOfClosestObjectOfType(float atX, float atY, float atZ, float radius, Model modelId, bool visibility);
Result<void> setWantedMultiplier(float sensitivity);
Result<void> setWeatherToAppropriateTypeNow();
Result<void> setZoneDealerStrength(Text zone, int density);
Result<void> setZoneForGangWarsTraining(Text zone);
Result<void> setZoneGangStrength(Text zone, int gang, int density);
Result<void> setZoneNoCops(Text zone, bool disableCops);
Result<void> setZonePopulationRace(Text zone, int popcycle);
Result<void> setZonePopulationType(Text zone, int popcycle);
Result<void> shakeCam(int shake);
Result<void> shakePad(Player playerValue, int time, int intensity);
Result<void> showBlipsOnAllLevels(bool enable);
Result<void> showUpdateStats(bool display);
Result<void> shuffleCardDecks(int decks);
Result<void> shutAllCharsUp(bool enable);
Result<void> shutCharUp(Ped ped, bool muted);
Result<void> shutCharUpForScriptedSpeech(Ped ped, bool muted);
Result<void> shutPlayerUp(Player playerValue, bool shut);
Result<void> skipCutsceneEnd();
Result<void> skipInPlaybackRecordedCar(Vehicle car, float distance);
Result<void> skipToEndAndStopPlaybackRecordedCar(Vehicle car);
Result<void> skipToNextAllowedStation(Vehicle train);
Result<bool> slideObject(Object objectValue, float toX, float toY, float toZ, float speedX, float speedY, float speedZ, bool collisionCheck);
Result<void> sortOutObjectCollisionWithCar(Object objectValue, Vehicle car);
Result<int> startCarFire(Vehicle car);
Result<void> startCharFacialTalk(Ped ped, int time);
Result<int> startCharFire(Ped ped);
Result<void> startCredits();
Result<void> startCutscene();
Result<bool> startKillFrenzy(Text gxtString, int weapon, int timeLimit, int targets, Model targetModels1, Model targetModels2, Model targetModels3, Model targetModels4, bool standardSoundAndMessages);
Result<void> startNewStreamedScript(int externalScript, const std::vector<ScmArg>& args);
Result<void> startPlaybackRecordedCar(Vehicle car, int path);
Result<void> startPlaybackRecordedCarLooped(Vehicle car, int path);
Result<void> startPlaybackRecordedCarUsingAi(Vehicle car, int path);
Result<int> startScriptFire(float atX, float atY, float atZ, int propagation, int size);
Result<void> startSettingUpConversation(Ped ped);
Result<void> stopBeatTrack();
Result<void> stopCharFacialTalk(Ped ped);
Result<void> stopCredits();
Result<void> stopFxSystem(Particle particle);
Result<void> stopPlaybackRecordedCar(Vehicle car);
Result<Vehicle> storeCarCharIsAttachedToNoSave(Ped ped);
Result<Vehicle> storeCarCharIsIn(Ped ped);
Result<Vehicle> storeCarCharIsInNoSave(Ped ped);
Result<void> storeCarModState();
Result<void> storeClock();
Result<void> storeClothesState();
Result<result::storeWantedLevel> storeWantedLevel(Player playerValue);
Result<void> streamScript(int script);
Result<bool> suppressCarModel(Model modelId);
Result<void> swapNearestBuildingModel(float atX, float atY, float atZ, float radius, Model from, Model to);
Result<void> switchAmbientPlanes(bool enable);
Result<void> switchArrestPenalties(bool lose);
Result<void> switchAudioZone(Text zone, bool enableSound);
Result<void> switchCarGenerator(int carGenerator, int carsToGenerate);
Result<void> switchCarSiren(Vehicle car, bool siren);
Result<void> switchCopsOnBikes(bool generate);
Result<void> switchDeathPenalties(bool lose);
Result<void> switchEmergencyServices(bool enable);
Result<void> switchEntryExit(Text interior, bool access);
Result<void> switchObjectBrains(int groupingId, bool canBeStreamedIn);
Result<void> switchOnGroundSearchlight(Searchlight searchlight, bool lightsThroughObstacles);
Result<void> switchPedRoadsBackToOriginal(float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ);
Result<void> switchPedRoadsOff(float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ);
Result<void> switchPedRoadsOn(float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ);
Result<void> switchPoliceHelis(bool enable);
Result<void> switchRandomTrains(bool enable);
Result<void> switchRoadsBackToOriginal(float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ);
Result<void> switchRoadsOff(float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ);
Result<bool> switchRoadsOn(float cornerAX, float cornerAY, float cornerAZ, float cornerBX, float cornerBY, float cornerBZ);
Result<void> switchRubbish(bool int1);
Result<void> switchSecurityCamera(bool int1);
Result<void> switchStreaming(bool streaming);
Result<void> switchWidescreen(bool enable);
Result<void> switchWorldProcessing(bool cutsceneOnly);
Result<void> syncWater();
Result<void> takePhoto(bool unk);
Result<void> takeRemoteControlOfCar(Player playerValue, Vehicle car);
Result<void> taskAchieveHeading(Ped ped, float angle);
Result<void> taskAimGunAtChar(Ped ped, int aimAt, int timeMS);
Result<void> taskAimGunAtCoord(Ped ped, float atX, float atY, float atZ, int timeMS);
Result<void> taskCarDriveToCoord(Ped ped, Vehicle car, float toX, float toY, float toZ, float speed, int int7, int modelValue, int int9);
Result<void> taskCarDriveWander(Ped ped, Vehicle hijackCar, float searchRadius, int trafficBehavior);
Result<void> taskCarMission(Ped ped, Vehicle car, int targetCar, int order, float maxSpeed, int trafficFlag);
Result<void> taskCarTempAction(Ped ped, Vehicle car, int performAction, int timelimit);
Result<void> taskCharArrestChar(Ped ped, int bustActor);
Result<void> taskCharSlideToCoord(Ped ped, float toX, float toY, float toZ, float angle, float withinRadius);
Result<void> taskCharSlideToCoordAndPlayAnim(Ped ped, float x, float y, float z, float heading, float slideSpeed, Text animation, Text ifp, float blendSpeed, bool loop, bool lockX, bool lockY, bool keepLastFrame, int time);
Result<void> taskChatWithChar(Ped ped, int withActor, bool flag, int unknownFlag);
Result<void> taskClimb(Ped ped, bool climb);
Result<void> taskComplexPickupObject(Ped ped, Object objectValue);
Result<void> taskCower(Ped ped);
Result<void> taskDead(Ped ped);
Result<void> taskDestroyCar(Ped ped, Vehicle car);
Result<void> taskDie(Ped ped);
Result<void> taskDieNamedAnim(Ped ped, Text animation, Text ifp, float blendSpeed, int extractRootMotion);
Result<void> taskDiveAndGetUp(Ped ped, float toOffsetX, float toOffsetY, int time);
Result<void> taskDiveFromAttachmentAndGetUp(Ped ped, int timeMS);
Result<void> taskDriveBy(Ped ped, Ped targetPed, Vehicle targetVehicle, float x, float y, float z, float abortRange, int style, bool seatRHS, int frequency);
Result<void> taskDrivePointRoute(Ped ped, Vehicle car, float speed);
Result<void> taskDrivePointRouteAdvanced(Ped ped, Vehicle car, float speed, int driveMode, int desiredModel, int drivingStyle);
Result<void> taskDuck(Ped ped, int timeMS);
Result<void> taskEnterCarAsDriver(Ped ped, Vehicle car, int timeMS);
Result<void> taskEnterCarAsPassenger(Ped ped, Vehicle car, int time, int passengerSeat);
Result<void> taskEveryoneLeaveCar(Vehicle car);
Result<void> taskFallAndGetUp(Ped ped, bool int2, int time);
Result<void> taskFleeChar(Ped ped, Ped fromActor, float radius, int timelimit);
Result<void> taskFleeCharAnyMeans(Ped ped, Ped threat, float safeDistance, int fleeTime, bool shoot, int shootTime, int shootCooldown, float stealCarDistance);
Result<void> taskFleePoint(Ped ped, float fromX, float fromY, float fromZ, float awayRadius, int timelimit);
Result<void> taskFollowFootsteps(Ped ped, int followActor);
Result<void> taskFollowPathNodesToCoord(Ped ped, float pathX, float pathY, float pathZ, int mode, int time);
Result<void> taskFollowPathNodesToCoordWithRadius(Ped ped, float toX, float toY, float toZ, int mode, int time, float stopRadius);
Result<void> taskFollowPatrolRoute(Ped ped, int moveState, int routeMode);
Result<void> taskFollowPointRoute(Ped ped, int moveState, int routeMode);
Result<void> taskGoStraightToCoord(Ped ped, float toX, float toY, float toZ, int mode, int time);
Result<void> taskGoToCoordAnyMeans(Ped ped, float x, float y, float z, int moveState, Vehicle vehicle);
Result<void> taskGoToCoordWhileAiming(Ped ped, float x, float y, float z, int moveState, float targetRadius, float slowDownDistance, Ped target, float aimX, float aimY, float aimZ);
Result<void> taskGoToCoordWhileShooting(Ped ped, float x, float y, float z, int moveState, float targetRadius, float slowDownDistance, Ped target);
Result<void> taskGoToObject(Ped ped, int toObject, int timelimit, float stopWithinRadius);
Result<void> taskGotoCar(Ped ped, Vehicle car, int timeMS, float stopAtDistance);
Result<void> taskGotoChar(Ped ped, Ped toActor, int timelimit, float stopWithinRadius);
Result<void> taskGotoCharAiming(Ped ped, Ped target, float seekRadius, float aimRadius);
Result<void> taskGotoCharOffset(Ped ped, int toActor, int timelimit, float approachDistance, float approachAngle);
Result<void> taskGreetPartner(Ped ped, Ped ped2, float unk1, int unk2);
Result<void> taskHandGesture(Ped ped, Ped ped2);
Result<void> taskHandsUp(Ped ped, int timeMS);
Result<void> taskJetpack(Ped ped);
Result<void> taskJump(Ped ped, bool jump);
Result<void> taskKillCharOnFoot(Ped ped, Ped killActor);
Result<void> taskKillCharOnFootTimed(Ped ped, int attackActor, int time);
Result<void> taskKillCharOnFootWhileDucking(Ped ped, int weapon, int flags, int time, int chance);
Result<void> taskKindaStayInSamePlace(Ped ped, bool stay);
Result<void> taskLeaveAnyCar(Ped ped);
Result<void> taskLeaveCar(Ped ped, Vehicle car);
Result<void> taskLeaveCarAndFlee(Ped ped, Vehicle car, float X, float Y, float Z);
Result<void> taskLeaveCarImmediately(Ped ped, Vehicle car);
Result<void> taskLookAbout(Ped ped, int timeMS);
Result<void> taskLookAtChar(Ped ped, int lookAt, int timeMS);
Result<void> taskLookAtCoord(Ped ped, float toX, float toY, float toZ, int timeMS);
Result<void> taskLookAtObject(Ped ped, int lookAt, int timeMS);
Result<void> taskLookAtVehicle(Ped ped, int lookAt, int timeMS);
Result<void> taskPause(Ped ped, int timeMS);
Result<void> taskPickUpObject(Ped ped, Object objectValue, float offsetX, float offsetY, float offsetZ, int boneFrameId, int boneFlags, Text animation, Text ifp, int keepLastFrame);
Result<void> taskPickUpSecondObject(Ped ped, Object objectValue, float offsetX, float offsetY, float offsetZ, int boneFrameId, int boneFlags, Text animation, Text ifp, int keepLastFrame);
Result<void> taskPlayAnim(Ped ped, Text animation, Text IFP, float framedelta, bool loop, bool lockX, bool lockY, bool lockF, int time);
Result<void> taskPlayAnimNonInterruptable(Ped ped, Text animation, Text IFP, float framedelta, bool loopA, bool lockX, bool lockY, bool lockF, int time);
Result<void> taskPlayAnimSecondary(Ped ped, Text animation, Text IFP, float framedelta, bool loopA, bool lockX, bool lockY, bool lockF, int time);
Result<void> taskPlayAnimWithFlags(Ped ped, Text animation, Text ifp, float framedelta, bool loopA, bool lockX, bool lockY, bool lockF, int time, bool force, bool lockZ);
Result<void> taskSay(Ped ped, int audio);
Result<void> taskScratchHead(Ped ped);
Result<void> taskSetCharDecisionMaker(Ped ped, int maker);
Result<void> taskSetIgnoreWeaponRangeFlag(Ped ped, bool ignore);
Result<void> taskShakeFist(Ped ped);
Result<void> taskShootAtChar(Ped ped, int atActor, int timelimit);
Result<void> taskShootAtCoord(Ped ped, float atX, float atY, float atZ, int timeMS);
Result<void> taskShuffleToNextCarSeat(Ped ped, Vehicle car);
Result<void> taskSitDown(Ped ped, int timeMS);
Result<void> taskSmartFleeChar(Ped ped, Ped fromActor, float originRadius, int timelimit);
Result<void> taskSmartFleePoint(Ped ped, float fromX, float fromY, float fromZ, float stopAtRadius, int timelimit);
Result<void> taskStandStill(Ped ped, int timeMS);
Result<void> taskStayInSamePlace(Ped ped, bool stay);
Result<void> taskSwimToCoord(Ped ped, float toX, float toY, float toZ);
Result<void> taskTired(Ped ped, int timeMS);
Result<void> taskToggleDuck(Ped ped, bool crouch);
Result<void> taskTogglePedThreatScanner(Ped ped, bool unknownFlag1, bool unknownFlag2, bool unknownFlag3);
Result<void> taskTurnCharToFaceChar(Ped ped, int rotateTo);
Result<void> taskTurnCharToFaceCoord(Ped ped, float atX, float atY, float atZ);
Result<void> taskUseAtm(Ped ped);
Result<void> taskUseAttractor(Ped ped, int attractor);
Result<bool> taskUseClosestMapAttractor(Ped ped, float radius, Model modelValue, float x, float y, float z, Text script);
Result<void> taskUseMobilePhone(Ped ped, bool hold);
Result<void> taskWalkAlongsideChar(Ped ped, int alongisdeActor);
Result<void> taskWanderStandard(Ped ped);
Result<void> taskWarpCharIntoCarAsDriver(Ped ped, Vehicle car);
Result<void> taskWarpCharIntoCarAsPassenger(Ped ped, Vehicle car, int passengerseat);
Result<void> taskWeaponRoll(Ped ped, bool roll);
Result<void> turnCarToFaceCoord(Vehicle car, float coordX, float coordY);
Result<void> unloadSpecialCharacter(int id);
Result<void> unmarkAllRoadNodesAsDontWander();
Result<void> unpausePlaybackRecordedCar(Vehicle car);
Result<void> updatePickupMoneyPerDay(Pickup pickup, int cash);
Result<void> useDetonator();
Result<void> vehicleCanBeTargettedByHsMissile(Vehicle car, bool targetable);
Result<void> vehicleDoesProvideCover(Vehicle car, bool providesCover);
Result<void> warpCharFromCarToCoord(Ped ped, float placeAtX, float placeAtY, float placeAtZ);
Result<void> warpCharIntoCar(Ped ped, Vehicle car);
Result<void> warpCharIntoCarAsPassenger(Ped ped, Vehicle car, int passengerSeat);
Result<bool> wasCutsceneSkipped();
Result<void> winchCanPickObjectUp(Object objectValue, bool enable);
Result<void> winchCanPickVehicleUp(Vehicle car, bool attractive);

}
```
