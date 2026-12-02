# Примеры AsiSDK

## Сборка

1. Для сборки примеров из репозитория скачайте [`AsiSDK-1.1.0.zip`](https://github.com/pnwjdw/AsiSDK-by-yorenov/releases/download/v1.1.0/AsiSDK-1.1.0.zip) и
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

В архиве [`AsiSDK-1.1.0-examples.zip`](https://github.com/pnwjdw/AsiSDK-by-yorenov/releases/download/v1.1.0/AsiSDK-1.1.0-examples.zip) собран 31 пример. В каждой папке есть исходники и копия SDK.
Всего в архиве 32 готовых `.asi` для x86. Они лежат в папках `bin\`.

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

Горячие клавиши примеров из таблицы выше не пересекаются со стандартными клавишами SA-MP и с F12 и не срабатывают, пока открыт ввод чата или
консоль SAMPFUNCS. Исключение — F4 в примере 10: клавиша взята из исходного скрипта.

Пример 10 работает с интерфейсом конкретного сервера. Прежде чем запускать его на сервере, проверьте, что его правила
разрешают такие скрипты.

## Переносы Lua-скриптов

| Пример | ASI | Назначение |
|---|---|---|
| [`11_arizona_skin_changer`](11_arizona_skin_changer/) | `ArizonaSkinChanger.asi` | Локальная смена скина, походки и стиля боя |
| [`12_mrender`](12_mrender/) | `MRender.asi` | Метки объектов, ресурсов и 3D-надписей на Arizona RP |
| [`13_adoklad`](13_adoklad/) | `ADoklad.asi` | Доклады о состоянии поста в рацию по заданному интервалу |
| [`14_detali`](14_detali/) | `Detali.asi` | Подбор доступных деталей в магазине тюнинга |
| [`15_poezd_bot`](15_poezd_bot/) | `PoezdBot.asi` | Управление поездом на маршруте Arizona RP |
| [`16_casino_bot`](16_casino_bot/) | `CasinoBot.asi` | Игровые ставки в кости и статистика результатов |
| [`17_hlopok_bot`](17_hlopok_bot/) | `HlopokBot.asi` | Сбор спелого хлопка рядом с персонажем |
| [`18_ultimate_miner`](18_ultimate_miner/) | `UltimateMiner.asi` | Поиск руды, маршруты и статистика добычи |
| [`19_ghetto_graffiti`](19_ghetto_graffiti/) | `GhettoGraffiti.asi` | Метки граффити и закладок, автозакраска |
| [`20_long_miner`](20_long_miner/) | `LongMiner.asi` | Добыча руды на шахте Eclipse по встроенному маршруту |
| [`21_arizona_auto_taxes`](21_arizona_auto_taxes/) | `ArizonaAutoTaxes.asi` | Оплата игровых налогов через телефон и банк |
| [`22_meta_miner`](22_meta_miner/) | `MetaMiner.asi` | Добыча руды по маршруту с выбором ресурсов |
| [`23_radio_notifier`](23_radio_notifier/) | `RadioNotifier.asi` | Оповещения из рации, Telegram и выбор точки спавна |
| [`24_ai_roleplay`](24_ai_roleplay/) | `AIRolePlay.asi` | Подготовка ролевых действий и реплик по описанию игрока |
| [`25_arizona_piar`](25_arizona_piar/) | `ArizonaPiar.asi` | Отправка заданных сообщений в игровые чаты |
| [`26_dark_ghetto`](26_dark_ghetto/) | `DarkGhetto.asi` | Метки граффити и закладок, помощник фермы укропа |
| [`27_routes_recorder`](27_routes_recorder/) | `RoutesRecorder.asi` | Запись и воспроизведение пеших и автомобильных маршрутов |
| [`28_noanim`](28_noanim/) | `NoAnim.asi` | Настройка показа серверных анимаций |
| [`29_shachta_helper`](29_shachta_helper/) | `ShachtaHelper.asi` | Поиск руды и метки месторождений на шахте |
| [`30_tax_ord_lovlya`](30_tax_ord_lovlya/) | `TaxOrdLovlya.asi` | Приём ближайшего заказа такси из списка в телефоне |
| [`31_farm_bot`](31_farm_bot/) | `FarmBot.asi` | Сбор хлопка и льна на ферме Arizona RP |

Подробное описание API — в [документации](../docs/AsiSDK_API.md).
