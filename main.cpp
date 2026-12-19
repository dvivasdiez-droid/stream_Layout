// Stream Layout
// ---------------------------------------------------------------------------
// Idea: el juego se dibuja NORMAL (con toda la decoración) -> eso es lo que
// capturan Medal, TikTok Live Studio, OBS y Discord.
//
// Justo antes de presentar cada frame, el mod vuelve a dibujar la escena en
// una textura con la decoración oculta (layout), la lee y la pinta en una
// ventana overlay transparente al ratón, encima de la ventana del juego.
// Esa ventana tiene SetWindowDisplayAffinity(WDA_EXCLUDEFROMCAPTURE), así que
// Windows la excluye de cualquier captura: solo tú la ves.
//
// Solo Windows 10 (2004+) / Windows 11. El juego debe estar en ventana o
// borderless, no en pantalla completa exclusiva.
// ---------------------------------------------------------------------------

#include <Geode/Geode.hpp>
#include <Geode/modify/CCEGLView.hpp>

#ifdef GEODE_IS_WINDOWS

#include <windows.h>
#include <vector>
#include <string>

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

#ifndef GL_BGRA_EXT
#define GL_BGRA_EXT 0x80E1
#endif

using namespace geode::prelude;

namespace sl {
    constexpr const wchar_t* kClassName = L"StreamLayoutOverlay";

    HWND g_game = nullptr;
    HWND g_overlay = nullptr;
    bool g_overlayShown = false;
    bool g_overlayFailed = false; // si la exclusión de captura falla, nunca mostramos nada
    bool g_prevKeyDown = false;

    Ref<CCRenderTexture> g_rt;
    int g_rtKeyW = 0;
    int g_rtKeyH = 0;

    std::vector<uint8_t> g_pixels; // BGRA, de abajo a arriba (igual que OpenGL)

    // Decoración cacheada del PlayLayer actual
    PlayLayer* g_cachedPL = nullptr;
    std::vector<Ref<GameObject>> g_decoration;

    LRESULT CALLBACK overlayProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
        if (msg == WM_NCHITTEST) return HTTRANSPARENT;
        if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
        return DefWindowProcW(h, msg, w, l);
    }

    HWND getGameWindow() {
        HDC dc = wglGetCurrentDC();
        if (!dc) return nullptr;
        return WindowFromDC(dc);
    }

    void destroyOverlay() {
        if (g_overlay && IsWindow(g_overlay)) DestroyWindow(g_overlay);
        g_overlay = nullptr;
        g_overlayShown = false;
    }

    bool createOverlay(HWND game) {
        HINSTANCE inst = GetModuleHandleW(nullptr);

        WNDCLASSW wc{};
        wc.lpfnWndProc = overlayProc;
        wc.hInstance = inst;
        wc.lpszClassName = kClassName;
        wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
        RegisterClassW(&wc); // si ya existe, falla sin problema

        // WS_POPUP con "game" como owner: siempre queda encima del juego, se
        // minimiza con él y no se queda flotando sobre otras apps.
        g_overlay = CreateWindowExW(
            WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
            kClassName, L"", WS_POPUP,
            0, 0, 100, 100,
            game, nullptr, inst, nullptr
        );
        if (!g_overlay) {
            log::error("No se pudo crear la ventana overlay");
            return false;
        }

        SetLayeredWindowAttributes(g_overlay, 0, 255, LWA_ALPHA);

        // Lo importante: excluir esta ventana de TODAS las capturas.
        if (!SetWindowDisplayAffinity(g_overlay, WDA_EXCLUDEFROMCAPTURE)) {
            log::error(
                "SetWindowDisplayAffinity(WDA_EXCLUDEFROMCAPTURE) fallo (error {}). "
                "Se desactiva el mod para que el layout NO salga en el stream.",
                GetLastError()
            );
            destroyOverlay();
            g_overlayFailed = true;
            return false;
        }

        g_game = game;
        return true;
    }

    void hideOverlay() {
        if (g_overlay && g_overlayShown) {
            ShowWindow(g_overlay, SW_HIDE);
            g_overlayShown = false;
        }
    }

    int hotkeyToVK(std::string const& name) {
        if (name.size() >= 2 && name[0] == 'F') {
            int n = std::atoi(name.c_str() + 1);
            if (n >= 1 && n <= 12) return VK_F1 + (n - 1);
        }
        return VK_F8;
    }

    void rebuildDecorationCache(PlayLayer* pl) {
        g_decoration.clear();
        g_cachedPL = pl;
        if (!pl || !pl->m_objects) return;
        for (auto obj : CCArrayExt<GameObject*>(pl->m_objects)) {
            if (obj && obj->m_objectType == GameObjectType::Decoration) {
                g_decoration.push_back(obj);
            }
        }
        log::info("Stream Layout: {} objetos de decoracion detectados", g_decoration.size());
    }

    void clearCache() {
        g_decoration.clear();
        g_cachedPL = nullptr;
    }

    // Dibuja la escena en modo layout en g_rt y copia los píxeles a g_pixels.
    bool renderLayout(PlayLayer* pl, int& outW, int& outH) {
        auto mod = Mod::get();
        auto director = CCDirector::get();
        auto scene = director->getRunningScene();
        if (!scene) return false;

        float scale = static_cast<float>(mod->getSettingValue<double>("render-scale"));
        auto winSize = director->getWinSize();
        int rw = std::max(16, static_cast<int>(winSize.width * scale));
        int rh = std::max(16, static_cast<int>(winSize.height * scale));

        if (!g_rt || rw != g_rtKeyW || rh != g_rtKeyH) {
            g_rt = CCRenderTexture::create(rw, rh, kCCTexture2DPixelFormat_RGBA8888);
            g_rtKeyW = rw;
            g_rtKeyH = rh;
            if (!g_rt) return false;
        }

        auto tex = g_rt->getSprite()->getTexture();
        int w = static_cast<int>(tex->getPixelsWide());
        int h = static_cast<int>(tex->getPixelsHigh());
        if (w <= 0 || h <= 0) return false;

        // --- ocultar lo que no queremos en el layout ---
        std::vector<CCNode*> hidden;
        auto hide = [&](CCNode* n) {
            if (n && n->isVisible()) {
                n->setVisible(false);
                hidden.push_back(n);
            }
        };

        if (mod->getSettingValue<bool>("hide-background")) {
            hide(pl->m_background);
        }
        if (mod->getSettingValue<bool>("hide-decoration")) {
            for (auto& obj : g_decoration) hide(obj);
        }

        auto c = mod->getSettingValue<ccColor3B>("bg-color");

        // --- render a textura + lectura ---
        g_rt->beginWithClear(c.r / 255.f, c.g / 255.f, c.b / 255.f, 1.f);
        scene->visit();

        g_pixels.resize(static_cast<size_t>(w) * h * 4);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, w, h, GL_BGRA_EXT, GL_UNSIGNED_BYTE, g_pixels.data());

        g_rt->end();

        // --- restaurar ---
        for (auto n : hidden) n->setVisible(true);

        outW = w;
        outH = h;
        return true;
    }

    void presentOverlay(HWND game, int w, int h) {
        RECT rc;
        GetClientRect(game, &rc);
        int cw = rc.right - rc.left;
        int ch = rc.bottom - rc.top;
        if (cw <= 0 || ch <= 0) return;

        POINT origin{0, 0};
        ClientToScreen(game, &origin);

        UINT flags = SWP_NOACTIVATE | SWP_NOZORDER;
        if (!g_overlayShown) flags |= SWP_SHOWWINDOW;
        SetWindowPos(g_overlay, nullptr, origin.x, origin.y, cw, ch, flags);
        g_overlayShown = true;

        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = h; // positivo = de abajo a arriba, como OpenGL
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        HDC dc = GetDC(g_overlay);
        if (!dc) return;
        SetStretchBltMode(dc, COLORONCOLOR);
        StretchDIBits(
            dc, 0, 0, cw, ch,
            0, 0, w, h,
            g_pixels.data(), &bmi, DIB_RGB_COLORS, SRCCOPY
        );
        ReleaseDC(g_overlay, dc);
    }

    void onFrame() {
        if (g_overlayFailed) return;

        auto mod = Mod::get();
        HWND game = getGameWindow();
        if (!game) return;

        // Si GD recrea su ventana (p. ej. al cambiar fullscreen), recreamos el overlay.
        if (game != g_game || (g_overlay && !IsWindow(g_overlay))) {
            destroyOverlay();
            g_game = game;
        }

        // Atajo de teclado (solo con el juego en primer plano)
        int vk = hotkeyToVK(mod->getSettingValue<std::string>("hotkey"));
        bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
        if (down && !g_prevKeyDown && GetForegroundWindow() == game) {
            bool cur = mod->getSettingValue<bool>("enabled");
            mod->setSettingValue<bool>("enabled", !cur);
        }
        g_prevKeyDown = down;

        auto pl = PlayLayer::get();
        bool wanted =
            mod->getSettingValue<bool>("enabled") &&
            pl != nullptr &&
            IsWindowVisible(game) && !IsIconic(game);

        if (!wanted) {
            hideOverlay();
            if (!pl) clearCache();
            return;
        }

        if (pl != g_cachedPL) rebuildDecorationCache(pl);

        if (!g_overlay && !createOverlay(game)) return;

        int w = 0, h = 0;
        if (!renderLayout(pl, w, h)) {
            hideOverlay();
            return;
        }
        presentOverlay(game, w, h);
    }
}

class $modify(SLEGLView, CCEGLView) {
    void swapBuffers() {
        // El frame normal (con decoración) ya está en el backbuffer; es lo
        // que verán Medal / TikTok Live Studio. Ahora preparamos lo tuyo.
        sl::onFrame();
        CCEGLView::swapBuffers();
    }
};

#endif // GEODE_IS_WINDOWS
