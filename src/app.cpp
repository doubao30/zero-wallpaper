#include "app.h"
#include "app_messages.h"
#include "settings.h"
#include "sources.h"
#include "wallpaper.h"
#include "updater.h"
#include "update_dialog.h"
#include "ui_common.h"
#include "util.h"
#include "version.h"
#include "resource.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <dwmapi.h>
#include <wtypes.h>
#include <gdiplus.h>
#include <memory>
#include <thread>
#include <vector>

namespace zw {

namespace {

constexpr wchar_t kMainClass[] = L"ZeroWallpaperMainWindow";
constexpr int kClientW = 1040;
constexpr int kClientH = 736;

struct UpdateCheckPacket {
    bool manual = false;
    UpdateInfo info;
};

void addRoundPath(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& r, float radius) {
    float d = radius * 2.0f;
    if (d > r.Width) d = r.Width;
    if (d > r.Height) d = r.Height;
    path.AddArc(r.X, r.Y, d, d, 180.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y, d, d, 270.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0.0f, 90.0f);
    path.AddArc(r.X, r.Y + r.Height - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

class App {
public:
    App(HINSTANCE hInst, bool startHidden) : hInst_(hInst), startHidden_(startHidden) {
        scale_ = systemDpiScale();
        loadSettings(settings_);
        hIcon_ = static_cast<HICON>(LoadImageW(hInst_, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR));
        hIconLarge_ = static_cast<HICON>(LoadImageW(hInst_, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 128, 128, LR_DEFAULTCOLOR));
        if (hIconLarge_) iconBitmap_.reset(Gdiplus::Bitmap::FromHICON(hIconLarge_));
        statusText_ = L"准备就绪";
        footerUpdate_ = L"正在检查更新…";
        reloadPreview();
    }

    int run() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = &App::sWndProc;
        wc.hInstance = hInst_;
        wc.hIcon = hIcon_;
        wc.hIconSm = hIcon_;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = kMainClass;
        RegisterClassExW(&wc);

        DWORD style = WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX;
        RECT rc{0, 0, static_cast<LONG>(kClientW * scale_), static_cast<LONG>(kClientH * scale_)};
        AdjustWindowRectEx(&rc, style, FALSE, 0);
        int w = rc.right - rc.left, h = rc.bottom - rc.top;
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        int x = work.left + ((work.right - work.left) - w) / 2;
        int y = work.top + ((work.bottom - work.top) - h) / 2;
        if (x < work.left) x = work.left;
        if (y < work.top) y = work.top;

        hwnd_ = CreateWindowExW(0, kMainClass, L"zero wallpaper", style, x, y, w, h,
                                nullptr, nullptr, hInst_, this);
        if (!hwnd_) return 1;
        applyDwmDark();

        if (settings_.showTray) addTray();
        if (settings_.autostart) syncAutostart(settings_);

        ShowWindow(hwnd_, startHidden_ ? SW_HIDE : SW_SHOW);
        if (!startHidden_) UpdateWindow(hwnd_);

        if (settings_.daily && settings_.lastChangeDay != nowDateKey()) {
            startChange();
        }
        startUpdateCheck(false);

        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        return 0;
    }

private:
    float scale_ = 1.0f;
    HINSTANCE hInst_ = nullptr;
    HWND hwnd_ = nullptr;
    HICON hIcon_ = nullptr;
    HICON hIconLarge_ = nullptr;
    std::unique_ptr<Gdiplus::Bitmap> iconBitmap_;
    std::unique_ptr<Gdiplus::Image> preview_;
    std::wstring previewPath_;
    Settings settings_;
    bool startHidden_ = false;
    bool trayAdded_ = false;

    bool changing_ = false;
    int changeProgress_ = 0;
    bool hasChangeProgress_ = false;
    std::wstring statusText_;
    int statusTone_ = 0; // 0 normal, 1 success, 2 error
    ULONGLONG retryAfter_ = 0;

    bool checkingUpdate_ = false;
    bool autoUpdatePrompted_ = false;
    bool hasUpdate_ = false;
    UpdateInfo updateInfo_;
    std::wstring footerUpdate_;
    ULONGLONG updateRetryAfter_ = 0;

    int hoverSource_ = -1;
    int hoverToggle_ = -1;
    bool hoverChange_ = false;
    bool hoverCheck_ = false;
    bool hoverFolder_ = false;
    bool hoverRepo_ = false;
    bool hoverGitHub_ = false;
    bool hoverExit_ = false;

    Gdiplus::RectF headerCheckRect_{892, 26, 116, 34};
    Gdiplus::RectF changeRect_{32, 606, 448, 48};
    Gdiplus::RectF folderRect_{52, 498, 170, 26};
    Gdiplus::RectF repoRect_{716, 606, 88, 30};
    Gdiplus::RectF githubRect_{810, 606, 92, 30};
    Gdiplus::RectF exitRect_{908, 604, 100, 34};

    Gdiplus::RectF sourceRowRect(int i) const { return Gdiplus::RectF(516.0f, 150.0f + i * 46.0f, 476.0f, 42.0f); }
    Gdiplus::RectF toggleRect(int i) const { return Gdiplus::RectF(946.0f, 437.0f + i * 56.0f, 42.0f, 24.0f); }
    Gdiplus::RectF autoRowRect(int i) const { return Gdiplus::RectF(516.0f, 426.0f + i * 56.0f, 476.0f, 46.0f); }

    void reloadPreview() {
        preview_.reset();
        previewPath_.clear();
        if (!settings_.currentImage.empty() && fileExists(settings_.currentImage)) {
            auto* img = Gdiplus::Image::FromFile(settings_.currentImage.c_str());
            if (img && img->GetLastStatus() == Gdiplus::Ok) {
                preview_.reset(img);
                previewPath_ = settings_.currentImage;
            } else {
                delete img;
            }
        }
    }

    void applyDwmDark() {
        BOOL dark = getTheme().dark ? TRUE : FALSE;
        HRESULT hr = DwmSetWindowAttribute(hwnd_, 20, &dark, sizeof(dark));
        if (FAILED(hr)) DwmSetWindowAttribute(hwnd_, 19, &dark, sizeof(dark));
    }

    static LRESULT CALLBACK sWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        App* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            self = static_cast<App*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->hwnd_ = hwnd;
        } else {
            self = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
        return self->wndProc(msg, wParam, lParam);
    }

    LRESULT wndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
        switch (msg) {
            case WM_CREATE:
                SetTimer(hwnd_, 1, 30000, nullptr);
                return 0;
            case WM_ERASEBKGND:
                return 1;
            case WM_PAINT:
                paint();
                return 0;
            case WM_MOUSEMOVE: {
                float x = static_cast<float>(GET_X_LPARAM(lParam)) / scale_;
                float y = static_cast<float>(GET_Y_LPARAM(lParam)) / scale_;
                updateHover(x, y);
                return 0;
            }
            case WM_SETCURSOR: {
                POINT pt{};
                GetCursorPos(&pt);
                ScreenToClient(hwnd_, &pt);
                float lx = static_cast<float>(pt.x) / scale_;
                float ly = static_cast<float>(pt.y) / scale_;
                SetCursor(LoadCursorW(nullptr, isClickable(lx, ly) ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            case WM_LBUTTONUP: {
                onClick(static_cast<float>(GET_X_LPARAM(lParam)) / scale_,
                        static_cast<float>(GET_Y_LPARAM(lParam)) / scale_);
                return 0;
            }
            case WM_CLOSE:
                ShowWindow(hwnd_, SW_HIDE);
                return 0;
            case WM_DESTROY:
                KillTimer(hwnd_, 1);
                removeTray();
                PostQuitMessage(0);
                return 0;
            case WM_ENDSESSION:
                if (wParam) removeTray();
                return 0;
            case WM_SETTINGCHANGE:
                if (lParam && wcscmp(reinterpret_cast<LPCWSTR>(lParam), L"ImmersiveColorSet") == 0) {
                    applyDwmDark();
                    InvalidateRect(hwnd_, nullptr, FALSE);
                }
                return 0;
            case WM_TIMER:
                if (wParam == 1) onDailyTimer();
                return 0;
            case ZW_WM_SHOW:
                showMainWindow();
                return 0;
            case ZW_WM_TRAY:
                onTrayEvent(lParam);
                return 0;
            case ZW_WM_CHANGE_PROGRESS: {
                int pct = static_cast<int>(wParam);
                changeProgress_ = pct;
                hasChangeProgress_ = pct >= 0;
                if (pct < 0) changeProgress_ = 0;
                statusText_ = hasChangeProgress_ ? format(L"正在下载原图… %d%%", changeProgress_) : L"正在下载原图…";
                statusTone_ = 0;
                InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
            case ZW_WM_CHANGE_DONE: {
                auto* res = reinterpret_cast<ChangeResult*>(lParam);
                changing_ = false;
                hasChangeProgress_ = false;
                if (res) {
                    if (res->ok) {
                        settings_.lastChangeDay = nowDateKey();
                        settings_.currentImage = res->localPath;
                        settings_.currentTitle = res->title;
                        settings_.currentSource = res->sourceName;
                        settings_.currentResolution = res->resolution;
                        settings_.currentTime = nowFileStamp();
                        settings_.currentCredit = res->credit;
                        saveSettings(settings_);
                        reloadPreview();
                        statusText_ = L"已更换壁纸：" + res->title;
                        statusTone_ = 1;
                        retryAfter_ = 0;
                    } else {
                        statusText_ = res->error.empty() ? L"更换壁纸失败" : res->error;
                        statusTone_ = 2;
                        retryAfter_ = GetTickCount64() + 300000;
                    }
                    delete res;
                }
                InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
            case ZW_WM_UPDATE_CHECK: {
                auto* packet = reinterpret_cast<UpdateCheckPacket*>(lParam);
                onUpdateCheckDone(packet);
                return 0;
            }
            case ZW_WM_UPDATE_INSTALLING:
                PostQuitMessage(0);
                return 0;
            default:
                break;
        }
        return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }

    bool isClickable(float x, float y) const {
        if (hitRect(headerCheckRect_, x, y) || hitRect(changeRect_, x, y) || hitRect(folderRect_, x, y) ||
            hitRect(repoRect_, x, y) || hitRect(githubRect_, x, y) || hitRect(exitRect_, x, y)) return true;
        for (int i = 0; i < 3; ++i) {
            if (hitRect(sourceRowRect(i), x, y) || hitRect(autoRowRect(i), x, y)) return true;
        }
        return false;
    }

    void updateHover(float x, float y) {
        int ns = -1;
        for (int i = 0; i < 3; ++i) if (hitRect(sourceRowRect(i), x, y)) ns = i;
        int nt = -1;
        for (int i = 0; i < 3; ++i) if (hitRect(autoRowRect(i), x, y)) nt = i;
        bool nc = hitRect(changeRect_, x, y) && !changing_;
        bool nk = hitRect(headerCheckRect_, x, y) && !checkingUpdate_;
        bool nf = hitRect(folderRect_, x, y);
        bool nr = hitRect(repoRect_, x, y);
        bool ng = hitRect(githubRect_, x, y);
        bool ne = hitRect(exitRect_, x, y);
        if (ns != hoverSource_ || nt != hoverToggle_ || nc != hoverChange_ || nk != hoverCheck_ ||
            nf != hoverFolder_ || nr != hoverRepo_ || ng != hoverGitHub_ || ne != hoverExit_) {
            hoverSource_ = ns; hoverToggle_ = nt; hoverChange_ = nc; hoverCheck_ = nk;
            hoverFolder_ = nf; hoverRepo_ = nr; hoverGitHub_ = ng; hoverExit_ = ne;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }

    void onClick(float x, float y) {
        if (hitRect(headerCheckRect_, x, y)) {
            startUpdateCheck(true);
            return;
        }
        for (int i = 0; i < 3; ++i) {
            if (hitRect(sourceRowRect(i), x, y)) {
                if (settings_.source != i) {
                    settings_.source = i;
                    saveSettings(settings_);
                    InvalidateRect(hwnd_, nullptr, FALSE);
                }
                return;
            }
        }
        for (int i = 0; i < 3; ++i) {
            if (hitRect(autoRowRect(i), x, y)) {
                toggleSetting(i);
                return;
            }
        }
        if (hitRect(changeRect_, x, y)) {
            if (!changing_) startChange();
            return;
        }
        if (hitRect(folderRect_, x, y)) {
            std::wstring dir = getCacheDirForWallpapers();
            ShellExecuteW(hwnd_, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return;
        }
        if (hitRect(repoRect_, x, y)) {
            ShellExecuteW(hwnd_, L"open", ZW_GITEE_REPO_URL, nullptr, nullptr, SW_SHOWNORMAL);
            return;
        }
        if (hitRect(githubRect_, x, y)) {
            ShellExecuteW(hwnd_, L"open", ZW_GITHUB_REPO_URL, nullptr, nullptr, SW_SHOWNORMAL);
            return;
        }
        if (hitRect(exitRect_, x, y)) {
            PostQuitMessage(0);
            return;
        }
    }

    void toggleSetting(int idx) {
        if (idx == 0) {
            settings_.daily = !settings_.daily;
            saveSettings(settings_);
            if (settings_.daily && !changing_ && settings_.lastChangeDay != nowDateKey()) startChange();
            setStatus(settings_.daily ? L"已开启每天自动更换" : L"已关闭每天自动更换", 0);
        } else if (idx == 1) {
            settings_.autostart = !settings_.autostart;
            syncAutostart(settings_);
            saveSettings(settings_);
            setStatus(settings_.autostart ? L"已开启开机自启" : L"已关闭开机自启", 0);
        } else {
            settings_.showTray = !settings_.showTray;
            saveSettings(settings_);
            updateTray();
            setStatus(settings_.showTray ? L"已显示托盘图标" : L"已隐藏托盘图标，程序仍在后台运行", 0);
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void setStatus(const std::wstring& text, int tone) {
        statusText_ = text;
        statusTone_ = tone;
        if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void onDailyTimer() {
        std::wstring today = nowDateKey();
        // 每天至少检查一次更新（启动时也会立即检查一次）。
        if (!checkingUpdate_ && settings_.lastUpdateCheckDay != today &&
            GetTickCount64() >= updateRetryAfter_) {
            startUpdateCheck(false);
        }
        if (changing_) return;
        if (!settings_.daily) return;
        if (settings_.lastChangeDay == today) return;
        if (GetTickCount64() < retryAfter_) return;
        startChange();
    }

    void startChange() {
        if (changing_) return;
        changing_ = true;
        hasChangeProgress_ = false;
        changeProgress_ = 0;
        statusTone_ = 0;
        statusText_ = L"正在获取壁纸信息…";
        InvalidateRect(hwnd_, nullptr, FALSE);
        int source = settings_.source;
        HWND hwnd = hwnd_;
        std::thread([hwnd, source]() {
            ChangeResult res = performWallpaperChange(source, [hwnd](uint64_t got, uint64_t total) {
                int pct = total > 0 ? static_cast<int>((got * 100) / total) : -1;
                PostMessageW(hwnd, ZW_WM_CHANGE_PROGRESS, static_cast<WPARAM>(pct), 0);
            });
            auto* p = new ChangeResult(std::move(res));
            PostMessageW(hwnd, ZW_WM_CHANGE_DONE, 0, reinterpret_cast<LPARAM>(p));
        }).detach();
    }

    void startUpdateCheck(bool manual) {
        if (checkingUpdate_) return;
        checkingUpdate_ = true;
        footerUpdate_ = L"正在检查更新…";
        InvalidateRect(hwnd_, nullptr, FALSE);
        HWND hwnd = hwnd_;
        std::thread([hwnd, manual]() {
            auto* packet = new UpdateCheckPacket();
            packet->manual = manual;
            packet->info = checkForUpdates();
            PostMessageW(hwnd, ZW_WM_UPDATE_CHECK, 0, reinterpret_cast<LPARAM>(packet));
        }).detach();
    }

    void onUpdateCheckDone(UpdateCheckPacket* packet) {
        if (!packet) return;
        bool manual = packet->manual;
        UpdateInfo info = std::move(packet->info);
        delete packet;
        checkingUpdate_ = false;
        updateInfo_ = info;
        bool newDay = settings_.lastUpdateCheckDay != nowDateKey();
        if (info.checkOk) {
            settings_.lastUpdateCheckDay = nowDateKey();
            saveSettings(settings_);
            updateRetryAfter_ = 0;
        } else {
            updateRetryAfter_ = GetTickCount64() + 30ULL * 60ULL * 1000ULL;
        }
        if (info.checkOk && info.available) {
            hasUpdate_ = true;
            footerUpdate_ = L"发现新版本 v" + info.version;
            setStatus(L"发现新版本 v" + info.version, 0);
            if (manual || !autoUpdatePrompted_ || newDay) {
                autoUpdatePrompted_ = true;
                if (!IsWindowVisible(hwnd_)) showMainWindow();
                showUpdateDialog(hwnd_, info);
            }
        } else if (info.checkOk) {
            hasUpdate_ = false;
            footerUpdate_ = L"已是最新版本 v" + std::wstring(ZW_VERSION);
            if (manual) setStatus(L"当前已是最新版本", 1);
            if (statusTone_ != 1 || statusText_ == L"准备就绪") statusText_ = L"准备就绪";
        } else {
            hasUpdate_ = false;
            footerUpdate_ = L"暂时无法检查更新";
            if (manual) setStatus(L"检查更新失败：" + (info.error.empty() ? L"网络错误" : info.error), 2);
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void showMainWindow() {
        ShowWindow(hwnd_, SW_SHOW);
        if (IsIconic(hwnd_)) ShowWindow(hwnd_, SW_RESTORE);
        SetForegroundWindow(hwnd_);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    // ---------- Tray ----------
    void addTray() {
        if (trayAdded_) return;
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = hwnd_;
        nid.uID = ZW_TRAY_ID;
        nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        nid.uCallbackMessage = ZW_WM_TRAY;
        nid.hIcon = hIcon_;
        wcscpy_s(nid.szTip, L"zero wallpaper");
        if (Shell_NotifyIconW(NIM_ADD, &nid)) trayAdded_ = true;
    }

    void removeTray() {
        if (!trayAdded_) return;
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = hwnd_;
        nid.uID = ZW_TRAY_ID;
        Shell_NotifyIconW(NIM_DELETE, &nid);
        trayAdded_ = false;
    }

    void updateTray() {
        if (settings_.showTray) addTray();
        else removeTray();
    }

    void onTrayEvent(LPARAM lParam) {
        if (lParam == WM_LBUTTONUP || lParam == WM_LBUTTONDBLCLK) {
            showMainWindow();
            return;
        }
        if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
            HMENU menu = CreatePopupMenu();
            AppendMenuW(menu, MF_STRING, ZW_MENU_OPEN, L"打开 zero wallpaper");
            AppendMenuW(menu, MF_STRING, ZW_MENU_CHANGE, L"立即更换壁纸");
            AppendMenuW(menu, MF_STRING | (settings_.daily ? MF_CHECKED : 0), ZW_MENU_DAILY, L"每天自动更换壁纸");
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu, MF_STRING, ZW_MENU_EXIT, L"退出");
            POINT pt{};
            GetCursorPos(&pt);
            SetForegroundWindow(hwnd_);
            int cmd = TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, hwnd_, nullptr);
            PostMessageW(hwnd_, WM_NULL, 0, 0);
            DestroyMenu(menu);
            if (cmd == ZW_MENU_OPEN) showMainWindow();
            else if (cmd == ZW_MENU_CHANGE) { if (!changing_) startChange(); }
            else if (cmd == ZW_MENU_DAILY) toggleSetting(0);
            else if (cmd == ZW_MENU_EXIT) PostQuitMessage(0);
        }
    }

    // ---------- Painting ----------
    void paint() {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd_, &ps);
        RECT rc{};
        GetClientRect(hwnd_, &rc);
        int W = rc.right - rc.left, H = rc.bottom - rc.top;
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H);
        HGDIOBJ old = SelectObject(mem, bmp);
        {
            Gdiplus::Graphics g(mem);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetTextRenderingHint(scale_ > 1.05f ? Gdiplus::TextRenderingHintAntiAliasGridFit : Gdiplus::TextRenderingHintClearTypeGridFit);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
            g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            Theme th = getTheme();
            Gdiplus::SolidBrush bg(th.bg);
            g.FillRectangle(&bg, 0, 0, W, H);
            g.ScaleTransform(scale_, scale_);
            drawAll(g, th);
        }
        BitBlt(hdc, 0, 0, W, H, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd_, &ps);
    }

    void drawAll(Gdiplus::Graphics& g, const Theme& th) {
        // Header
        if (iconBitmap_) g.DrawImage(iconBitmap_.get(), Gdiplus::RectF(32, 18, 38, 38));
        Gdiplus::Font fBrand(L"Segoe UI", 23.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        drawText(g, L"zero wallpaper", fBrand, Gdiplus::RectF(82, 15, 360, 34), th.text, Gdiplus::StringAlignmentNear);
        Gdiplus::Font fHeaderSub(L"Microsoft YaHei UI", 12.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        drawText(g, L"每天一张，高清原图", fHeaderSub, Gdiplus::RectF(83, 47, 320, 20), th.subtext, Gdiplus::StringAlignmentNear);

        // Check update button
        bool checkHot = hoverCheck_ && !checkingUpdate_;
        Gdiplus::Color cbBg = hasUpdate_ && !checkingUpdate_ ? th.accentSoft : (checkHot ? th.cardHover : th.card);
        Gdiplus::Color cbBorder = hasUpdate_ && !checkingUpdate_ ? th.accent : th.border;
        fillRoundRect(g, headerCheckRect_, 17.0f, cbBg);
        strokeRoundRect(g, headerCheckRect_, 17.0f, cbBorder, 1.0f);
        std::wstring cbText = checkingUpdate_ ? L"检查中…" : (hasUpdate_ ? L"发现新版本" : L"检查更新");
        Gdiplus::Font fBtnSm(L"Microsoft YaHei UI", 12.5f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        drawText(g, cbText, fBtnSm, headerCheckRect_, hasUpdate_ && !checkingUpdate_ ? th.accent : th.text, Gdiplus::StringAlignmentCenter);

        // Left preview card
        Gdiplus::RectF leftCard(32, 88, 448, 504);
        fillRoundRect(g, leftCard, 16.0f, th.card);
        strokeRoundRect(g, leftCard, 16.0f, th.border, 1.0f);

        Gdiplus::RectF imgRect(32, 88, 448, 252);
        if (preview_) {
            Gdiplus::GraphicsPath clip;
            addRoundPath(clip, imgRect, 16.0f);
            g.SetClip(&clip);
            float sw = static_cast<float>(preview_->GetWidth());
            float sh = static_cast<float>(preview_->GetHeight());
            float tr = imgRect.Width / imgRect.Height;
            float cw = sw, ch = sh;
            if (sw / sh > tr) cw = sh * tr;
            else ch = sw / tr;
            float sx = (sw - cw) / 2.0f, sy = (sh - ch) / 2.0f;
            g.DrawImage(preview_.get(), imgRect, sx, sy, cw, ch, Gdiplus::UnitPixel);
            Gdiplus::LinearGradientBrush grad(Gdiplus::Rect(32, 228, 448, 112),
                                              Gdiplus::Color(0, 0, 0, 0), Gdiplus::Color(200, 0, 0, 0),
                                              Gdiplus::LinearGradientModeVertical);
            g.FillRectangle(&grad, 32.0f, 228.0f, 448.0f, 112.0f);
            g.ResetClip();
            Gdiplus::Font fImgTitle(L"Microsoft YaHei UI", 18.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            std::wstring t = ellipsizeMiddle(settings_.currentTitle, 22);
            drawText(g, t, fImgTitle, Gdiplus::RectF(52, 274, 380, 28), Gdiplus::Color(255, 255, 255, 255), Gdiplus::StringAlignmentNear);
            Gdiplus::Font fImgMeta(L"Microsoft YaHei UI", 11.5f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            std::wstring meta = settings_.currentSource;
            if (!settings_.currentResolution.empty()) meta += L"  ·  " + settings_.currentResolution;
            drawText(g, meta, fImgMeta, Gdiplus::RectF(52, 304, 400, 20), Gdiplus::Color(225, 255, 255, 255), Gdiplus::StringAlignmentNear);
        } else {
            Gdiplus::SolidBrush ph(th.accentSoft);
            g.FillRectangle(&ph, imgRect);
            if (iconBitmap_) {
                float sz = 74.0f;
                g.DrawImage(iconBitmap_.get(), Gdiplus::RectF(imgRect.X + (imgRect.Width - sz) / 2, imgRect.Y + 58, sz, sz));
            }
            Gdiplus::Font fPh(L"Microsoft YaHei UI", 15.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            Gdiplus::Font fPhMeta(L"Microsoft YaHei UI", 11.5f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            drawText(g, L"还没有更换过壁纸", fPh, Gdiplus::RectF(52, 230, 408, 26), th.text, Gdiplus::StringAlignmentCenter);
            drawText(g, L"点击下方按钮获取第一张 4K 原图", fPhMeta, Gdiplus::RectF(52, 260, 408, 20), th.subtext, Gdiplus::StringAlignmentCenter);
        }

        // Details under preview
        Gdiplus::Font fSmall(L"Microsoft YaHei UI", 11.5f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font fLabel(L"Microsoft YaHei UI", 12.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font fTitle(L"Microsoft YaHei UI", 19.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        drawText(g, L"当前壁纸", fLabel, Gdiplus::RectF(52, 356, 200, 20), th.subtext, Gdiplus::StringAlignmentNear);
        std::wstring curTitle = settings_.currentTitle.empty() ? L"还没有更换壁纸" : settings_.currentTitle;
        drawText(g, ellipsizeMiddle(curTitle, 24), fTitle, Gdiplus::RectF(52, 376, 408, 28), th.text, Gdiplus::StringAlignmentNear);
        std::wstring curMeta = settings_.currentSource.empty() ? L"选择来源后点击“立即更换壁纸”"
                                                               : settings_.currentSource + L"  ·  " + settings_.currentResolution;
        drawText(g, curMeta, fLabel, Gdiplus::RectF(52, 408, 408, 20), th.subtext, Gdiplus::StringAlignmentNear);

        Gdiplus::Pen divPen(th.divider, 1.0f);
        g.DrawLine(&divPen, 52.0f, 440.0f, 460.0f, 440.0f);
        drawText(g, L"上次更换", fSmall, Gdiplus::RectF(52, 452, 120, 18), th.subtext, Gdiplus::StringAlignmentNear);
        std::wstring lastTime = settings_.currentTime.empty() ? L"—" : prettyTimeForDisplay(settings_.currentTime);
        Gdiplus::Font fTime(L"Microsoft YaHei UI", 14.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        drawText(g, lastTime, fTime, Gdiplus::RectF(52, 472, 260, 24), th.text, Gdiplus::StringAlignmentNear);

        Gdiplus::Font fLink(L"Microsoft YaHei UI", 12.5f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        drawText(g, L"打开原图文件夹", fLink, folderRect_, hoverFolder_ ? th.accentHover : th.accent, Gdiplus::StringAlignmentNear);
        if (hoverFolder_) {
            Gdiplus::Pen up(th.accentHover, 1.0f);
            g.DrawLine(&up, folderRect_.X, folderRect_.Y + 21.0f, folderRect_.X + 100.0f, folderRect_.Y + 21.0f);
        }
        drawText(g, L"原图保存在本地，不二次压缩，画幅保持源文件分辨率。", fSmall, Gdiplus::RectF(52, 532, 408, 20), th.subtext, Gdiplus::StringAlignmentNear);

        // Change button
        bool changeDisabled = changing_;
        Gdiplus::Color changeBg = changeDisabled ? th.controlOff : (hoverChange_ ? th.accentHover : th.accent);
        fillRoundRect(g, changeRect_, 12.0f, changeBg);
        std::wstring changeText = L"立即更换壁纸";
        if (changing_) {
            changeText = hasChangeProgress_ ? format(L"正在更换壁纸…  %d%%", changeProgress_) : L"正在更换壁纸…";
        }
        Gdiplus::Font fChange(L"Microsoft YaHei UI", 14.5f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        drawText(g, changeText, fChange, changeRect_, changeDisabled ? Gdiplus::Color(255, 255, 255, 255) : th.onAccent, Gdiplus::StringAlignmentCenter);

        if (changing_) {
            Gdiplus::RectF bar(32, 662, 448, 4);
            fillRoundRect(g, bar, 2.0f, th.border);
            float p = hasChangeProgress_ ? static_cast<float>(changeProgress_) / 100.0f : 0.25f;
            if (p > 0.02f) fillRoundRect(g, Gdiplus::RectF(32, 662, 448 * p, 4), 2.0f, th.accent);
        }

        Gdiplus::Color statusColor = th.subtext;
        if (statusTone_ == 1) statusColor = th.accent;
        else if (statusTone_ == 2) statusColor = th.danger;
        drawText(g, statusText_, fLabel, Gdiplus::RectF(32, 674, 448, 22), statusColor, Gdiplus::StringAlignmentNear);

        Gdiplus::Font fFoot(L"Microsoft YaHei UI", 11.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        drawText(g, L"zero wallpaper v" + std::wstring(ZW_VERSION), fFoot, Gdiplus::RectF(32, 706, 448, 18), th.subtext, Gdiplus::StringAlignmentNear);

        // Source card
        Gdiplus::RectF srcCard(500, 88, 508, 220);
        fillRoundRect(g, srcCard, 16.0f, th.card);
        strokeRoundRect(g, srcCard, 16.0f, th.border, 1.0f);
        Gdiplus::Font fCardTitle(L"Microsoft YaHei UI", 17.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        drawText(g, L"壁纸来源", fCardTitle, Gdiplus::RectF(520, 102, 300, 26), th.text, Gdiplus::StringAlignmentNear);
        drawText(g, L"选择每日壁纸的获取渠道", fSmall, Gdiplus::RectF(520, 126, 400, 18), th.subtext, Gdiplus::StringAlignmentNear);

        const auto& sources = sourceList();
        Gdiplus::Font fSrcName(L"Microsoft YaHei UI", 13.5f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        for (int i = 0; i < 3 && i < static_cast<int>(sources.size()); ++i) {
            Gdiplus::RectF rr = sourceRowRect(i);
            bool sel = settings_.source == i;
            if (sel) {
                fillRoundRect(g, rr, 9.0f, th.accentSoft);
                strokeRoundRect(g, rr, 9.0f, th.accent, 1.0f);
            } else if (hoverSource_ == i) {
                fillRoundRect(g, rr, 9.0f, th.cardHover);
            }
            drawRadio(g, Gdiplus::RectF(530, rr.Y + 12, 18, 18), sel, th);
            drawText(g, sources[i].name, fSrcName, Gdiplus::RectF(560, rr.Y + 3, 410, 20), th.text, Gdiplus::StringAlignmentNear);
            drawText(g, sources[i].desc, fSmall, Gdiplus::RectF(560, rr.Y + 22, 410, 17), th.subtext, Gdiplus::StringAlignmentNear);
        }

        // Automation card
        Gdiplus::RectF autoCard(500, 376, 508, 216);
        fillRoundRect(g, autoCard, 16.0f, th.card);
        strokeRoundRect(g, autoCard, 16.0f, th.border, 1.0f);
        drawText(g, L"自动化", fCardTitle, Gdiplus::RectF(520, 392, 300, 26), th.text, Gdiplus::StringAlignmentNear);

        const wchar_t* autoNames[3] = {L"每天自动更换壁纸", L"开机自动启动", L"显示托盘图标"};
        const wchar_t* autoDescs[3] = {L"跨天或开机后自动换一张", L"登录 Windows 后自动后台运行", L"关闭窗口后驻留系统托盘"};
        bool autoValues[3] = {settings_.daily, settings_.autostart, settings_.showTray};
        for (int i = 0; i < 3; ++i) {
            Gdiplus::RectF rr = autoRowRect(i);
            if (hoverToggle_ == i) fillRoundRect(g, Gdiplus::RectF(rr.X, rr.Y + 4, rr.Width, rr.Height - 8), 8.0f, th.cardHover);
            drawText(g, autoNames[i], fSrcName, Gdiplus::RectF(520, rr.Y + 2, 400, 22), th.text, Gdiplus::StringAlignmentNear);
            drawText(g, autoDescs[i], fSmall, Gdiplus::RectF(520, rr.Y + 25, 400, 18), th.subtext, Gdiplus::StringAlignmentNear);
            drawToggle(g, toggleRect(i), autoValues[i], th);
        }

        // Footer right
        Gdiplus::Font fFooter(L"Microsoft YaHei UI", 12.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Color footerColor = hasUpdate_ ? th.accent : th.subtext;
        drawText(g, footerUpdate_, fFooter, Gdiplus::RectF(500, 607, 212, 24), footerColor, Gdiplus::StringAlignmentNear);
        drawText(g, L"每天自动检查 Gitee / GitHub", fFoot, Gdiplus::RectF(500, 632, 212, 18), th.subtext, Gdiplus::StringAlignmentNear);

        fillRoundRect(g, repoRect_, 8.0f, hoverRepo_ ? th.cardHover : th.card);
        strokeRoundRect(g, repoRect_, 8.0f, th.border, 1.0f);
        drawText(g, L"Gitee 仓库", fLink, repoRect_, th.accent, Gdiplus::StringAlignmentCenter);

        fillRoundRect(g, githubRect_, 8.0f, hoverGitHub_ ? th.cardHover : th.card);
        strokeRoundRect(g, githubRect_, 8.0f, th.border, 1.0f);
        drawText(g, L"GitHub 仓库", fLink, githubRect_, th.accent, Gdiplus::StringAlignmentCenter);

        fillRoundRect(g, exitRect_, 9.0f, hoverExit_ ? th.cardHover : th.card);
        strokeRoundRect(g, exitRect_, 9.0f, th.border, 1.0f);
        drawText(g, L"退出程序", fLink, exitRect_, th.text, Gdiplus::StringAlignmentCenter);
    }
};

} // namespace

int runApplication(HINSTANCE hInstance, bool startHidden) {
    App app(hInstance, startHidden);
    return app.run();
}

} // namespace zw
