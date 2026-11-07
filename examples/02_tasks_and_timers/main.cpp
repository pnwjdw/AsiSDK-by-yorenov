#include <asi/sdk.hpp>

#include <chrono>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>

using namespace std::chrono_literals;

namespace {

asi::TaskHandle g_counter;
asi::TaskHandle g_failing;
asi::TaskHandle g_parked;

int countPrimes(int limit) {
    int count = 0;
    for (int n = 2; n < limit; ++n) {
        bool prime = true;
        for (int d = 2; d * d <= n; ++d) {
            if (n % d == 0) {
                prime = false;
                break;
            }
        }
        if (prime) ++count;
    }
    return count;
}

asi::Task blinkText(std::string text, int times) {
    for (int i = 0; i < times; ++i) {
        auto shown = asi::printStringNow(text, 600);
        if (!shown) asi::log::warn(shown.error().message);
        co_await asi::wait(900ms);
    }
}

asi::Task counterBody(int step) {
    int value = 0;
    while (true) {
        value += step;
        asi::print("счётчик {}: игровое время {:.1f} с, реальное {:.1f} с", value, asi::gameClock(), asi::localClock());
        co_await asi::wait(1s);
    }
}

bool hotkeysAllowed() { return !asi::sampIsChatInputActive() && !asi::isSampfuncsConsoleActive(); }

void toggleCounter() {
    if (g_counter.status() == asi::TaskStatus::suspended || g_counter.dead()) {
        auto started = g_counter.run();
        if (!started) asi::log::warn("счётчик не запущен: " + started.error().message);
    } else {
        g_counter.terminate();
    }
    asi::print("задача счётчика: {}", g_counter.statusName());
}

}

ASI_PLUGIN("TasksAndTimers", "1.0") {
    asi::script_description(u8"Задачи-корутины: ожидание, пауза, фон, перезапуск и ошибки");

    g_counter = asi::lua_thread::create_suspended(counterBody, 5);

    asi::lua_thread::create_in_pause([]() -> asi::Task {
        bool wasPaused = false;
        while (true) {
            bool paused = asi::isGamePaused();
            if (paused != wasPaused) asi::print(std::string_view(paused ? "игра на паузе: эта задача продолжает работать" : "игра продолжена"));
            wasPaused = paused;
            co_await asi::wait(250ms);
        }
    });

    g_parked = asi::lua_thread::create([]() -> asi::Task {
        asi::print("задача уходит в бессрочное ожидание и остаётся живой");
        co_await asi::waitForever();
    });

    g_failing = asi::lua_thread::create([]() -> asi::Task {
        co_await asi::wait(2s);
        throw std::runtime_error("намеренная ошибка внутри задачи");
    });

    asi::lua_thread::create([](std::unique_ptr<std::string> title) -> asi::Task {
        co_await asi::gameReady();
        co_await blinkText(*title, 3);

        int primes = co_await asi::background::run([] { return countPrimes(300000); });
        asi::print("фоновый расчёт завершён: {} простых чисел меньше 300000, снова игровой поток: {}", primes, asi::isGameThread());

        std::thread([] {
            asi::post_to_game_thread([] { asi::print("сообщение из рабочего потока выполнено в игровом потоке: {}", asi::isGameThread()); });
        }).detach();

        co_await asi::wait(3s);
        asi::print("состояние задач: счётчик={}, ожидающая={}, ошибочная={}", g_counter.statusName(), g_parked.statusName(), g_failing.statusName());
        if (auto failure = g_failing.failure()) asi::print("ошибка задачи сохранена: {}", *failure);
        asi::print("F2 — запустить или остановить счётчик");
    }, std::make_unique<std::string>("AsiSDK: задачи"));

    asi::lua_thread::create([]() -> asi::Task {
        while (true) {
            co_await asi::wait(0);
            if (asi::wasKeyPressed(asi::Key::F2) && hotkeysAllowed()) toggleCounter();
        }
    });
}
