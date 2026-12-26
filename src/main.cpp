#include "capture.h"
#include "renderer.h"

#include <Windows.h>
#include <CommCtrl.h>
#include <dwmapi.h>

#include <algorithm>
#include <cwchar>
#include <stdexcept>
#include <string>
#include <vector>


namespace
{
    constexpr wchar_t kMainClassName[] = L"ARS1.ControlWindow";
    constexpr wchar_t kOutputClassName[] = L"ARS1.FullscreenOutput";
    constexpr int IDC_WINDOW_LIST = 1001;
    constexpr int IDC_REFRESH = 1002;
    constexpr int IDC_START = 1003;
    constexpr int IDC_STATUS = 1004;
    constexpr int ID_HOTKEY_STOP = 1;

    struct WindowCandidate
    {
        HWND handle{};
        std::wstring title;
    };

    class Application
    {
    public:
        explicit Application(HINSTANCE instance) : m_instance(instance) {}
        ~Application()
        {
            Stop();
            if (m_controlWindow)
                UnregisterHotKey(m_controlWindow, ID_HOTKEY_STOP);
        }

        bool Initialize()
        {
            INITCOMMONCONTROLSEX controls{ sizeof(controls), ICC_STANDARD_CLASSES };
            InitCommonControlsEx(&controls);

            WNDCLASSEXW mainClass{ sizeof(WNDCLASSEXW) };
            mainClass.lpfnWndProc = MainWindowProc;
            mainClass.hInstance = m_instance;
            mainClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            mainClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
            mainClass.lpszClassName = kMainClassName;
            if (!RegisterClassExW(&mainClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
                return false;

            WNDCLASSEXW outputClass{ sizeof(WNDCLASSEXW) };
            outputClass.lpfnWndProc = OutputWindowProc;
            outputClass.hInstance = m_instance;
            outputClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            outputClass.hbrBackground = nullptr;
            outputClass.lpszClassName = kOutputClassName;
            if (!RegisterClassExW(&outputClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
                return false;

            m_controlWindow = CreateWindowExW(
                0, kMainClassName, L"ARS1 — AI Resolution 1 · Etapa 1",
                WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 700, 350,
                nullptr, nullptr, m_instance, this);
            if (!m_controlWindow)
                return false;

            RegisterHotKey(m_controlWindow, ID_HOTKEY_STOP,
                MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_F9);
            RefreshWindowList();
            ShowWindow(m_controlWindow, SW_SHOW);
            UpdateWindow(m_controlWindow);
            return true;
        }

        [[nodiscard]] bool IsRunning() const noexcept { return m_running; }
        [[nodiscard]] bool ShouldQuit() const noexcept { return m_quit; }
        void RequestQuit() noexcept { m_quit = true; }

        void Tick()
        {
            if (!m_running)
                return;

            try
            {
                m_capture.ApplyPendingResize();
                auto frame = m_capture.TakeLatestFrame();
                if (frame)
                    m_renderer.Render(frame.Get());
            }
            catch (const winrt::hresult_error& error)
            {
                const std::wstring message = std::wstring(L"Falha durante a captura/renderização: ") + error.message().c_str();
                MessageBoxW(m_controlWindow, message.c_str(), L"ARS1", MB_ICONERROR | MB_OK);
                Stop();
            }
            catch (const std::exception& error)
            {
                const std::string text = error.what();
                const std::wstring message(text.begin(), text.end());
                MessageBoxW(m_controlWindow, message.c_str(), L"ARS1", MB_ICONERROR | MB_OK);
                Stop();
            }
        }

    private:
        static LRESULT CALLBACK MainWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
        {
            Application* app = reinterpret_cast<Application*>(GetWindowLongPtrW(window, GWLP_USERDATA));
            if (message == WM_NCCREATE)
            {
                const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
                app = static_cast<Application*>(create->lpCreateParams);
                SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
            }
            return app ? app->HandleMainMessage(window, message, wParam, lParam)
                       : DefWindowProcW(window, message, wParam, lParam);
        }

        static LRESULT CALLBACK OutputWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
        {
            Application* app = reinterpret_cast<Application*>(GetWindowLongPtrW(window, GWLP_USERDATA));
            if (message == WM_NCCREATE)
            {
                const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
                app = static_cast<Application*>(create->lpCreateParams);
                SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
            }

            if (app)
            {
                if (message == WM_MOUSEACTIVATE)
                    return MA_NOACTIVATE;
                if (message == WM_KEYDOWN && wParam == VK_ESCAPE)
                {
                    app->Stop();
                    return 0;
                }
                if (message == WM_CLOSE)
                {
                    app->Stop();
                    return 0;
                }
            }
            return DefWindowProcW(window, message, wParam, lParam);
        }

        LRESULT HandleMainMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
        {
            switch (message)
            {
            case WM_CREATE:
                CreateControls(window);
                return 0;
            case WM_COMMAND:
                switch (LOWORD(wParam))
                {
                case IDC_REFRESH:
                    RefreshWindowList();
                    return 0;
                case IDC_START:
                    if (m_running)
                    {
                        Stop();
                    }
                    else
                    {
                        try
                        {
                            Start();
                        }
                        catch (const winrt::hresult_error& error)
                        {
                            const std::wstring message = std::wstring(L"Falha ao iniciar: ") + error.message().c_str();
                            MessageBoxW(m_controlWindow, message.c_str(), L"ARS1", MB_ICONERROR | MB_OK);
                        }
                        catch (const std::exception& error)
                        {
                            const std::string text = error.what();
                            const std::wstring message(text.begin(), text.end());
                            MessageBoxW(m_controlWindow, message.c_str(), L"ARS1", MB_ICONERROR | MB_OK);
                        }
                    }
                    return 0;
                default:
                    break;
                }
                break;
            case WM_ARS1_FRAME_READY:
                m_capture.ClearNotificationPending();
                Tick();
                return 0;
            case WM_HOTKEY:
                if (wParam == ID_HOTKEY_STOP)
                    Stop();
                return 0;
            case WM_CLOSE:
                Stop();
                DestroyWindow(window);
                return 0;
            case WM_DESTROY:
                m_quit = true;
                PostQuitMessage(0);
                return 0;
            default:
                break;
            }
            return DefWindowProcW(window, message, wParam, lParam);
        }

        void CreateControls(HWND parent)
        {
            const HFONT font = reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
            auto make = [&](DWORD exStyle, const wchar_t* type, const wchar_t* text,
                DWORD style, int x, int y, int width, int height, int id) -> HWND
            {
                HWND control = CreateWindowExW(exStyle, type, text,
                    WS_CHILD | WS_VISIBLE | style, x, y, width, height,
                    parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), m_instance, nullptr);
                if (control)
                    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
                return control;
            };

            make(0, L"STATIC", L"ARS1 — AI Resolution 1", SS_LEFT, 28, 22, 610, 34, 0);
            make(0, L"STATIC", L"ETAPA 1  /  Captura de janela e apresentação em tela cheia", SS_LEFT,
                30, 60, 620, 24, 0);
            make(0, L"STATIC", L"Janela do jogo", SS_LEFT, 30, 112, 180, 22, 0);
            m_windowCombo = make(0, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL,
                30, 140, 480, 280, IDC_WINDOW_LIST);
            make(0, L"BUTTON", L"Atualizar", BS_PUSHBUTTON, 525, 140, 120, 28, IDC_REFRESH);
            m_startButton = make(0, L"BUTTON", L"Iniciar captura", BS_PUSHBUTTON,
                30, 198, 615, 48, IDC_START);
            m_statusLabel = make(0, L"STATIC", L"Status: aguardando seleção de janela", SS_LEFT,
                30, 270, 615, 28, IDC_STATUS);
            make(0, L"STATIC",
                L"Ctrl+Alt+F9 encerra a apresentação. A janela de saída não toma o foco do jogo.",
                SS_LEFT, 30, 300, 630, 30, 0);
        }

        static BOOL CALLBACK EnumWindowCallback(HWND window, LPARAM parameter)
        {
            auto* candidates = reinterpret_cast<std::vector<WindowCandidate>*>(parameter);
            if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER) != nullptr)
                return TRUE;

            DWORD processId = 0;
            GetWindowThreadProcessId(window, &processId);
            if (processId == GetCurrentProcessId())
                return TRUE;

            const int titleLength = GetWindowTextLengthW(window);
            if (titleLength <= 0)
                return TRUE;

            std::wstring title(static_cast<size_t>(titleLength) + 1, L'\0');
            const int copied = GetWindowTextW(window, title.data(), titleLength + 1);
            if (copied <= 0)
                return TRUE;
            title.resize(static_cast<size_t>(copied));

            BOOL cloaked = FALSE;
            if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked)
                return TRUE;

            candidates->push_back({ window, std::move(title) });
            return TRUE;
        }

        void RefreshWindowList()
        {
            if (!m_windowCombo)
                return;

            SendMessageW(m_windowCombo, CB_RESETCONTENT, 0, 0);
            m_candidates.clear();
            EnumWindows(EnumWindowCallback, reinterpret_cast<LPARAM>(&m_candidates));

            for (const auto& candidate : m_candidates)
            {
                const LRESULT index = SendMessageW(m_windowCombo, CB_ADDSTRING, 0,
                    reinterpret_cast<LPARAM>(candidate.title.c_str()));
                if (index != CB_ERR && index != CB_ERRSPACE)
                    SendMessageW(m_windowCombo, CB_SETITEMDATA, static_cast<WPARAM>(index),
                        reinterpret_cast<LPARAM>(candidate.handle));
            }

            if (!m_candidates.empty())
                SendMessageW(m_windowCombo, CB_SETCURSEL, 0, 0);
            SetStatus(m_candidates.empty()
                ? L"Status: nenhuma janela elegível encontrada"
                : L"Status: selecione uma janela e inicie a captura");
        }

        void SetStatus(const std::wstring& status)
        {
            if (m_statusLabel)
                SetWindowTextW(m_statusLabel, status.c_str());
        }

        HWND SelectedWindow() const
        {
            if (!m_windowCombo)
                return nullptr;
            const LRESULT index = SendMessageW(m_windowCombo, CB_GETCURSEL, 0, 0);
            if (index == CB_ERR)
                return nullptr;
            return reinterpret_cast<HWND>(SendMessageW(
                m_windowCombo, CB_GETITEMDATA, static_cast<WPARAM>(index), 0));
        }

        void Start()
        {
            HWND target = SelectedWindow();
            if (!target || !IsWindow(target))
            {
                MessageBoxW(m_controlWindow, L"Selecione uma janela válida primeiro.",
                    L"ARS1", MB_ICONINFORMATION | MB_OK);
                RefreshWindowList();
                return;
            }

            RECT monitorRect{};
            MONITORINFO monitorInfo{ sizeof(MONITORINFO) };
            const HMONITOR monitor = MonitorFromWindow(target, MONITOR_DEFAULTTONEAREST);
            if (!GetMonitorInfoW(monitor, &monitorInfo))
                throw std::runtime_error("Não foi possível consultar o monitor da janela.");
            monitorRect = monitorInfo.rcMonitor;

            const UINT outputWidth = static_cast<UINT>(monitorRect.right - monitorRect.left);
            const UINT outputHeight = static_cast<UINT>(monitorRect.bottom - monitorRect.top);
            if (outputWidth == 0 || outputHeight == 0)
                throw std::runtime_error("O monitor de saída possui dimensões inválidas.");

            m_outputWindow = CreateWindowExW(
                WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                kOutputClassName,
                L"ARS1 Output",
                WS_POPUP,
                monitorRect.left, monitorRect.top, outputWidth, outputHeight,
                nullptr, nullptr, m_instance, this);
            if (!m_outputWindow)
                throw std::runtime_error("Não foi possível criar a janela de saída sem bordas.");

            try
            {
                m_renderer.Initialize(m_outputWindow, outputWidth, outputHeight);
                m_capture.Start(target, m_renderer.Device(), m_controlWindow);
            }
            catch (...)
            {
                m_capture.Stop();
                m_renderer.Shutdown();
                DestroyWindow(m_outputWindow);
                m_outputWindow = nullptr;
                throw;
            }

            m_running = true;
            SetStatus(L"Status: captura ativa · tela cheia sem bordas");
            SetWindowTextW(m_startButton, L"Parar captura");
            // Keep the game as the foreground input window; the borderless output does not activate.
            SetForegroundWindow(target);
            ShowWindow(m_controlWindow, SW_HIDE);
            ShowWindow(m_outputWindow, SW_SHOWNOACTIVATE);
        }

        void Stop() noexcept
        {
            if (!m_running && !m_outputWindow)
                return;

            m_running = false;
            m_capture.Stop();
            m_renderer.Shutdown();

            if (m_outputWindow)
            {
                HWND output = m_outputWindow;
                m_outputWindow = nullptr;
                DestroyWindow(output);
            }

            if (m_controlWindow && IsWindow(m_controlWindow))
            {
                SetWindowTextW(m_startButton, L"Iniciar captura");
                SetStatus(L"Status: captura encerrada");
                ShowWindow(m_controlWindow, SW_SHOW);
                SetForegroundWindow(m_controlWindow);
                RefreshWindowList();
            }
        }

        HINSTANCE m_instance{};
        HWND m_controlWindow{};
        HWND m_outputWindow{};
        HWND m_windowCombo{};
        HWND m_startButton{};
        HWND m_statusLabel{};
        bool m_running{ false };
        bool m_quit{ false };
        std::vector<WindowCandidate> m_candidates;
        GraphicsCapture m_capture;
        D3DRenderer m_renderer;
    };
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    if (wcsstr(GetCommandLineW(), L"--selftest") != nullptr)
        return D3DRenderer::SelfTest();

    try
    {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        winrt::init_apartment(winrt::apartment_type::multi_threaded);

        Application app(instance);
        if (!app.Initialize())
        {
            winrt::uninit_apartment();
            MessageBoxW(nullptr, L"Não foi possível inicializar a interface do ARS1.",
                L"ARS1", MB_ICONERROR | MB_OK);
            return 1;
        }

        MSG message{};
        while (!app.ShouldQuit())
        {
            bool receivedMessage = false;
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
            {
                receivedMessage = true;
                if (message.message == WM_QUIT)
                {
                    app.RequestQuit();
                    break;
                }
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }

            if (app.ShouldQuit())
                break;

            if (!receivedMessage)
                WaitMessage();
        }

        winrt::uninit_apartment();
        return 0;
    }
    catch (const winrt::hresult_error& error)
    {
        const std::wstring message = std::wstring(L"Erro WinRT: ") + error.message().c_str();
        MessageBoxW(nullptr, message.c_str(), L"ARS1", MB_ICONERROR | MB_OK);
        return 2;
    }
    catch (const std::exception& error)
    {
        const std::string text = error.what();
        const std::wstring message(text.begin(), text.end());
        MessageBoxW(nullptr, message.c_str(), L"ARS1", MB_ICONERROR | MB_OK);
        return 3;
    }
}
