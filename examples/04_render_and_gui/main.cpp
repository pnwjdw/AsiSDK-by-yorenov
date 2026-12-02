#include <asi/sdk.hpp>

#include <string>

namespace {

asi::DxFont g_font;
bool g_window = false;
bool g_showHud = true;
float g_boxAlpha = 0.6f;
int g_frames = 0;
int g_fps = 0;
double g_fpsStarted = 0;
char g_note[128] = "Привет, ImGui!";

void drawHud() {
    ++g_frames;
    double now = asi::localClock();
    if (now - g_fpsStarted >= 1.0) {
        g_fps = g_frames;
        g_frames = 0;
        g_fpsStarted = now;
    }
    if (!g_showHud) return;
    if (!g_font) {
        auto font = asi::renderCreateFont("Arial", 11, asi::FontBold | asi::FontBorder);
        if (!font) return;
        g_font = *font;
    }
    auto alpha = static_cast<std::uint8_t>(g_boxAlpha * 255.0f);
    (void)asi::renderDrawBoxWithBorder(20, 300, 230, 48, asi::Color::fromArgb(alpha, 16, 16, 16), 1, 0xFF3A7BD5).ok();
    std::string line = "FPS: " + std::to_string(g_fps) + "  {33CCFF}F3{FFFFFF} — окно";
    auto drawn = asi::renderFontDrawText(g_font, line, 30, 312, 0xFFFFFFFF);
    if (!drawn) asi::log::warn(drawn.error().message);
}

void drawWindow() {
    auto& io = ImGui::GetIO();
    io.MouseDrawCursor = false;
    if (!g_window) return;
    ImGui::SetNextWindowSize(ImVec2(360, 0), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("AsiSDK: рендер и интерфейс", &g_window)) {
        ImGui::Text("Кадров в секунду: %d", g_fps);
        ImGui::Checkbox("Показывать панель", &g_showHud);
        ImGui::SliderFloat("Прозрачность", &g_boxAlpha, 0.1f, 1.0f);
        ImGui::InputText("Заметка", g_note, sizeof(g_note));
        if (ImGui::Button("Вывести в лог")) asi::print("заметка: {}", g_note);
    }
    ImGui::End();
    if (!g_window) (void)asi::gui::setInputCapture(false).ok();
    io.MouseDrawCursor = g_window && asi::isGameWindowForeground();
}

}

ASI_PLUGIN("RenderAndGui", "1.0") {
    asi::script_description(u8"Текст и примитивы поверх игры, окно Dear ImGui по F3");

    asi::onD3DPresent(drawHud);
    asi::gui::onInitialize([] {
        auto& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        io.MouseDrawCursor = false;
    });
    asi::gui::onFrame(drawWindow);
    asi::onD3DDeviceReset([] { asi::print("устройство D3D сброшено, шрифты восстановлены SDK"); });

    asi::lua_thread::create([]() -> asi::Task {
        while (true) {
            co_await asi::wait(0);
            if (asi::wasKeyPressed(asi::Key::F3) && !asi::sampIsChatInputActive() && !asi::isSampfuncsConsoleActive()) {
                g_window = !g_window;
                auto captured = asi::gui::setInputCapture(g_window);
                if (!captured) asi::log::warn(captured.error().message);
            }
        }
    });
}
