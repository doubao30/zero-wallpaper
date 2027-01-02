#include "update_dialog.h"
#include "app_messages.h"
#include "ui_common.h"
#include "util.h"
#include "version.h"

#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <dwmapi.h>
#include <thread>
#include <memory>

namespace zw {

namespace {

constexpr wchar_t kDlgClass[] = L"ZeroWallpaperUpdateDialog";
constexpr int kDlgW = 640;
constexpr int kDlgH = 520;

class UpdateDialog {
public:
    UpdateDialog(HWND owner, const UpdateInfo& info) : owner_(owner), info_(info) {
        scale_ = systemDpiScale();
        path_ = joinPath(getTempDir(), fileNameOf(info_.assetName).empty()
                                                ? L"ZeroWallpaper_update_Setup.exe"
                                                : fileNameOf(info_.assetName));
    }

    ~UpdateDialog() {
        if (fontIcon_) {}
    }

    bool create() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &UpdateDialog::wndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = kDlgClass;
        wc.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101));
        wc.hIconSm = wc.hIcon;
        RegisterClassExW(&wc);

        DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
        DWORD exStyle = WS_EX_DLGMODALFRAME | WS_EX_APPWINDOW;
        RECT rc{0, 0, static_cast<LONG>(kDlgW * scale_), static_cast<LONG>(kDlgH * scale_)};
        AdjustWindowRectEx(&rc, style, FALSE, exStyle);
        int w = rc.right - rc.left, h = rc.bottom - rc.top;
        RECT orc{};
        GetWindowRect(owner_, &orc);
        int x = orc.left + ((orc.right - orc.left) - w) / 2;
        int y = orc.top + ((orc.bottom - orc.top) - h) / 2;
        if (x < 0) x = 0;
        if (y < 0) y = 0;

        hwnd_ = CreateWindowExW(exStyle, kDlgClass, L"zero wallpaper 更新", style, x, y, w, h,
                                owner_, nullptr, GetModuleHandleW(nullptr), this);
        if (!hwnd_) return false;
        BOOL dark = TRUE;
        DwmSetWindowAttribute(hwnd_, 20, &dark, sizeof(dark));
        EnableWindow(owner_, FALSE);
        ShowWindow(hwnd_, SW_SHOW);
        UpdateWindow(hwnd_);
        SetForegroundWindow(hwnd_);
        return true;
    }

private:
    float scale_ = 1.0f;
    HWND owner_ = nullptr;
    HWND hwnd_ = nullptr;
    UpdateInfo info_;
    std::wstring path_;
    enum State { Ready, Downloading, Launching, Error } state_ = Ready;
    int progress_ = 0;
    bool hasProgress_ = false;
    std::wstring error_;
    bool hoverUpdate_ = false;
    bool hoverLater_ = false;
    bool downloaded_ = false;
    HFONT fontIcon_ = nullptr; // unused placeholder for future
    Gdiplus::RectF updateRect_{496, 456, 116, 42};
    Gdiplus::RectF laterRect_{394, 456, 90, 42};

    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        UpdateDialog* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            self = static_cast<UpdateDialog*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->hwnd_ = hwnd;
        } else {
            self = reinterpret_cast<UpdateDialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
        switch (msg) {
            case WM_PAINT: self->paint(); return 0;
            case WM_ERASEBKGND: return 1;
            case WM_MOUSEMOVE: self->onMouseMove(static_cast<int>(GET_X_LPARAM(lParam) / self->scale_), static_cast<int>(GET_Y_LPARAM(lParam) / self->scale_)); return 0;
            case WM_SETCURSOR: {
                POINT pt{};
                GetCursorPos(&pt);
                ScreenToClient(hwnd, &pt);
                float lx = static_cast<float>(pt.x) / self->scale_;
                float ly = static_cast<float>(pt.y) / self->scale_;
                bool hand = hitRect(self->updateRect_, lx, ly) || hitRect(self->laterRect_, lx, ly);
                SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            case WM_LBUTTONUP: self->onClick(static_cast<float>(GET_X_LPARAM(lParam)) / self->scale_, static_cast<float>(GET_Y_LPARAM(lParam)) / self->scale_); return 0;
            case WM_CLOSE:
                if (self->state_ == Downloading || self->state_ == Launching) return 0;
                DestroyWindow(hwnd);
                return 0;
            case WM_DESTROY:
                EnableWindow(self->owner_, TRUE);
                SetForegroundWindow(self->owner_);
                return 0;
            case WM_NCDESTROY:
                delete self;
                return 0;
            case ZW_WM_UPDATE_PROGRESS:
                self->progress_ = static_cast<int>(wParam);
                self->hasProgress_ = self->progress_ >= 0;
                if (self->progress_ < 0) self->progress_ = 0;
                if (self->progress_ > 100) self->progress_ = 100;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            case ZW_WM_UPDATE_DOWNLOADED: {
                bool ok = wParam != 0;
                auto* err = reinterpret_cast<std::wstring*>(lParam);
                if (ok) {
                    self->state_ = Launching;
                    self->progress_ = 100;
                    self->error_.clear();
                    InvalidateRect(hwnd, nullptr, FALSE);
                    PostMessageW(hwnd, WM_APP + 50, 0, 0); // launch on next loop
                } else {
                    self->state_ = Error;
                    self->error_ = err ? *err : L"下载失败";
                    self->downloaded_ = false;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                delete err;
                return 0;
            }
            case WM_APP + 50:
                if (self->state_ == Launching) self->launchInstaller();
                return 0;
            default: break;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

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
            Theme th = getTheme();
            Gdiplus::SolidBrush bg(th.bg);
            g.FillRectangle(&bg, 0, 0, W, H);
            g.ScaleTransform(scale_, scale_);

            Gdiplus::Font fBadge(L"Segoe UI", 10.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            drawText(g, L"UPDATE", fBadge, Gdiplus::RectF(28, 22, 120, 18), th.accent, Gdiplus::StringAlignmentNear);

            Gdiplus::Font fTitle(L"Microsoft YaHei UI", 25.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            drawText(g, L"发现新版本 v" + info_.version, fTitle, Gdiplus::RectF(28, 44, 584, 38), th.text, Gdiplus::StringAlignmentNear);

            Gdiplus::Font fSub(L"Microsoft YaHei UI", 12.5f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            drawText(g, L"当前版本 v" + std::wstring(ZW_VERSION) + L" · 更新来自 Gitee / GitHub Release", fSub,
                     Gdiplus::RectF(28, 86, 584, 22), th.subtext, Gdiplus::StringAlignmentNear);

            Gdiplus::RectF card(28, 116, 584, 270);
            fillRoundRect(g, card, 12.0f, th.card);
            strokeRoundRect(g, card, 12.0f, th.border, 1.0f);
            Gdiplus::Font fCardTitle(L"Microsoft YaHei UI", 14.5f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            drawText(g, L"更新内容", fCardTitle, Gdiplus::RectF(48, 132, 500, 24), th.text, Gdiplus::StringAlignmentNear);
            Gdiplus::Font fNotes(L"Microsoft YaHei UI", 12.5f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            std::wstring notes = info_.notes.empty() ? L"修复问题并提升使用体验。" : info_.notes;
            drawWrappedText(g, notes, fNotes, Gdiplus::RectF(48, 162, 544, 206), th.text, Gdiplus::StringAlignmentNear);

            // Progress / status
            std::wstring status;
            Gdiplus::Color statusColor = th.subtext;
            if (state_ == Downloading) {
                status = hasProgress_ ? format(L"正在下载安装包（优先 Gitee）… %d%%", progress_) : L"正在下载安装包（优先 Gitee）…";
                statusColor = th.text;
            } else if (state_ == Launching) {
                status = L"下载完成，正在启动安装程序…";
                statusColor = th.accent;
            } else if (state_ == Error) {
                status = error_.empty() ? L"更新失败，请稍后重试" : error_;
                statusColor = th.danger;
            } else {
                status = L"点击“立即更新”后，优先从 Gitee 下载，失败时改用 GitHub，原设置会保留。";
            }
            Gdiplus::Font fStatus(L"Microsoft YaHei UI", 12.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            drawText(g, status, fStatus, Gdiplus::RectF(28, 400, 584, 22), statusColor, Gdiplus::StringAlignmentNear);

            if (state_ == Downloading || state_ == Launching) {
                Gdiplus::RectF bar(28, 430, 584, 8);
                fillRoundRect(g, bar, 4.0f, th.border);
                float p = state_ == Launching ? 100.0f : static_cast<float>(progress_) / 100.0f;
                if (p > 0.02f) {
                    Gdiplus::RectF fill(bar.X, bar.Y, bar.Width * p, bar.Height);
                    fillRoundRect(g, fill, 4.0f, th.accent);
                }
            }

            bool busy = (state_ == Downloading || state_ == Launching);
            // Later button
            fillRoundRect(g, laterRect_, 9.0f, hoverLater_ && !busy ? th.cardHover : th.card);
            strokeRoundRect(g, laterRect_, 9.0f, th.border, 1.0f);
            Gdiplus::Font fBtn(L"Microsoft YaHei UI", 13.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            drawText(g, L"稍后", fBtn, laterRect_, busy ? th.subtext : th.text, Gdiplus::StringAlignmentCenter);

            // Update button
            Gdiplus::Color btnBg = busy ? th.controlOff : (hoverUpdate_ ? th.accentHover : th.accent);
            fillRoundRect(g, updateRect_, 9.0f, btnBg);
            std::wstring btnText = state_ == Error ? L"重试" : (state_ == Downloading || state_ == Launching ? L"更新中…" : L"立即更新");
            drawText(g, btnText, fBtn, updateRect_, busy ? th.bg : th.onAccent, Gdiplus::StringAlignmentCenter);

            Gdiplus::Font fFoot(L"Microsoft YaHei UI", 11.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            drawText(g, L"安装包文件名：" + (info_.assetName.empty() ? std::wstring(L"未知") : info_.assetName) +
                             (info_.assetSize > 0 ? L" · " + formatBytes(info_.assetSize) : L""),
                     fFoot, Gdiplus::RectF(28, 488, 584, 18), th.subtext, Gdiplus::StringAlignmentNear);
        }
        BitBlt(hdc, 0, 0, W, H, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd_, &ps);
    }

    void onMouseMove(int x, int y) {
        bool u = hitRect(updateRect_, static_cast<float>(x), static_cast<float>(y));
        bool l = hitRect(laterRect_, static_cast<float>(x), static_cast<float>(y));
        if (u != hoverUpdate_ || l != hoverLater_) {
            hoverUpdate_ = u;
            hoverLater_ = l;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }

    void onClick(float x, float y) {
        if (state_ == Downloading || state_ == Launching) return;
        if (hitRect(laterRect_, x, y)) {
            DestroyWindow(hwnd_);
            return;
        }
        if (hitRect(updateRect_, x, y)) {
            if (downloaded_ && fileExists(path_)) {
                launchInstaller();
            } else {
                startDownload();
            }
        }
    }

    void startDownload() {
        state_ = Downloading;
        progress_ = 0;
        hasProgress_ = false;
        error_.clear();
        downloaded_ = false;
        InvalidateRect(hwnd_, nullptr, FALSE);
        HWND hwnd = hwnd_;
        UpdateInfo info = info_;
        std::wstring path = path_;
        std::thread([hwnd, info, path]() {
            std::wstring err;
            bool ok = downloadUpdate(info, path,
                [hwnd](uint64_t got, uint64_t total) {
                    int pct = total > 0 ? static_cast<int>((got * 100) / total) : -1;
                    PostMessageW(hwnd, ZW_WM_UPDATE_PROGRESS, static_cast<WPARAM>(pct), 0);
                }, err);
            auto* perr = new std::wstring(err);
            PostMessageW(hwnd, ZW_WM_UPDATE_DOWNLOADED, ok ? 1 : 0, reinterpret_cast<LPARAM>(perr));
        }).detach();
    }

    void launchInstaller() {
        if (!fileExists(path_)) {
            state_ = Error;
            error_ = L"更新安装包不存在，请重试";
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }
        SHELLEXECUTEINFOW sei{};
        sei.cbSize = sizeof(sei);
        sei.fMask = SEE_MASK_NOCLOSEPROCESS;
        sei.hwnd = hwnd_;
        sei.lpVerb = L"runas";
        sei.lpFile = path_.c_str();
        std::wstring params = L"/S /UPDATE=1 /PID=" + std::to_wstring(GetCurrentProcessId());
        sei.lpParameters = params.c_str();
        sei.nShow = SW_SHOWNORMAL;
        if (!ShellExecuteExW(&sei)) {
            DWORD err = GetLastError();
            state_ = Error;
            if (err == ERROR_CANCELLED) error_ = L"已取消管理员授权，未开始安装";
            else error_ = format(L"无法启动安装程序（错误 %lu），请以管理员身份运行", err);
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }
        if (sei.hProcess) CloseHandle(sei.hProcess);
        downloaded_ = true;
        state_ = Launching;
        PostMessageW(owner_, ZW_WM_UPDATE_INSTALLING, 0, 0);
        DestroyWindow(hwnd_);
    }
};

} // namespace

void showUpdateDialog(HWND owner, const UpdateInfo& info) {
    UpdateDialog* dlg = new UpdateDialog(owner, info);
    if (!dlg->create()) {
        delete dlg;
        MessageBoxW(owner, L"无法打开更新窗口。", ZW_APP_NAME, MB_ICONERROR | MB_OK);
    }
}

} // namespace zw
