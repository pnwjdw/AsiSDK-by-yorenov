# Примеры AsiSDK

## Сборка

1. Скачайте `AsiSDK-1.1.0.zip` со [страницы релиза](https://github.com/pnwjdw/AsiSDK-by-yorenov/releases/latest) и
   распакуйте в `sdk\` в корне репозитория:

   ```
   AsiSDK-by-yorenov\
     sdk\include\  sdk\lib\AsiSDK.lib  sdk\cmake\AsiSDK.cmake
     examples\01_minimal_chat_command\ ...
   ```

2. Запустите `build.cmd` в папке примера. Нужна Visual Studio 2022 или новее с инструментами C++ x86; `build.cmd` сам
   находит её, CMake и Ninja. Готовый ASI появится в `bin\` примера.
3. Скопируйте ASI в папку игры рядом с `gta_sa.exe` (нужен ASI Loader). Журнал пишется в `<имя ASI>.log` рядом с ним.

`build.cmd` и `CMakeLists.txt` ищут SDK сначала в `sdk\` рядом с примером, затем в `sdk\` в корне репозитория. Поэтому
любой пример можно скопировать отдельно: положите `sdk\` прямо в его папку. Каталог сборки — `%TEMP%\AsiSDK-examples`,
его можно задать переменной `ASI_BUILD_ROOT`.

Архив `AsiSDK-1.1.0-examples.zip` из релиза содержит те же примеры уже с SDK внутри и собранными ASI.

## Список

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

Горячие клавиши не пересекаются со стандартными клавишами SA-MP и с F12 и не срабатывают, пока открыт ввод чата или
консоль SAMPFUNCS. Исключение — F4 в примере 10: клавиша взята из исходного скрипта.

Пример 10 работает с интерфейсом конкретного сервера. Прежде чем запускать его на сервере, проверьте, что его правила
разрешают такие скрипты.

Подробное описание API — в [документации](../docs/AsiSDK_API.md).
