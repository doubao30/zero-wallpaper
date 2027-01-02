Unicode True
SetCompressor /SOLID lzma
SetCompressorDictSize 64

!include "MUI2.nsh"
!include "FileFunc.nsh"
!include "LogicLib.nsh"

!define APP_NAME "zero wallpaper"
!define APP_VERSION "1.1.0"
!define APP_PUBLISHER "zero"
!define APP_EXE "zero wallpaper.exe"
!define APP_KEY "Software\zero wallpaper"
!define APP_UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\zero wallpaper"
!define DIST_DIR "..\dist\app"
!define ASSETS_DIR "..\assets"

Name "${APP_NAME}"
Caption "${APP_NAME} v${APP_VERSION} 安装程序"
BrandingText "zero wallpaper · 每天一张高清原图"
OutFile "..\dist\ZeroWallpaper_v${APP_VERSION}_Setup.exe"
InstallDir "$PROGRAMFILES64\zero wallpaper"
InstallDirRegKey HKLM "Software\zero wallpaper" "InstallDir"
RequestExecutionLevel admin

VIProductVersion "1.1.0.0"
VIFileVersion "1.1.0.0"
VIAddVersionKey /LANG=2052 "ProductName" "${APP_NAME}"
VIAddVersionKey /LANG=2052 "FileDescription" "${APP_NAME} 安装程序"
VIAddVersionKey /LANG=2052 "CompanyName" "${APP_PUBLISHER}"
VIAddVersionKey /LANG=2052 "FileVersion" "1.1.0.0"
VIAddVersionKey /LANG=2052 "ProductVersion" "1.1.0.0"
VIAddVersionKey /LANG=2052 "LegalCopyright" "Copyright (c) 2026 zero"

!define MUI_ABORTWARNING
!define MUI_ICON "${ASSETS_DIR}\zero_wallpaper.ico"
!define MUI_UNICON "${ASSETS_DIR}\zero_wallpaper.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "${ASSETS_DIR}\installer_sidebar.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "${ASSETS_DIR}\installer_sidebar.bmp"
!define MUI_WELCOMEPAGE_TITLE "安装 ${APP_NAME}"
!define MUI_WELCOMEPAGE_TEXT "zero wallpaper 是一款用纯 C++ 编写的轻量 Windows 壁纸工具：支持必应每日壁纸、Windows 聚焦和 NASA 每日天文图，自动更换 4K 原图，不二次压缩，支持开机自启、托盘运行，以及 Gitee / GitHub 双源自动更新。$\r$\n$\r$\n本向导将把 ${APP_NAME} v${APP_VERSION} 安装到您的电脑。"
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "立即启动 ${APP_NAME}"
!define MUI_FINISHPAGE_LINK "访问 Gitee 仓库"
!define MUI_FINISHPAGE_LINK_LOCATION "https://gitee.com/zeroapp/zero-wallpaper"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "SimpChinese"

Var UpdateMode
Var AppPid

Function .onInit
  SetRegView 64
  StrCpy $UpdateMode "0"
  StrCpy $AppPid ""
  ${GetParameters} $R0
  ${GetOptions} $R0 "/UPDATE=1" $R1
  ${If} $R1 != ""
    StrCpy $UpdateMode "1"
  ${EndIf}
  ${GetOptions} $R0 "/PID=" $AppPid
  ${If} ${Silent}
    StrCpy $UpdateMode "1"
  ${EndIf}
  ${If} $UpdateMode == "1"
    Sleep 500
    ${If} $AppPid != ""
      nsExec::ExecToLog '"$SYSDIR\taskkill.exe" /F /PID $AppPid'
      Pop $0
    ${EndIf}
    nsExec::ExecToLog '"$SYSDIR\taskkill.exe" /F /IM "${APP_EXE}"'
    Pop $0
    Sleep 700
    ; 先把旧版程序改名备份，保证新版本文件能够完整写入，避免旧进程占用导致覆盖失败。
    Delete "$INSTDIR\${APP_EXE}.old"
    Rename "$INSTDIR\${APP_EXE}" "$INSTDIR\${APP_EXE}.old"
  ${EndIf}
FunctionEnd

Section "zero wallpaper（主程序）" SecMain
  SectionIn RO
  SetShellVarContext all
  SetOutPath "$INSTDIR"
  File /r "${DIST_DIR}\*.*"
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  WriteRegStr HKLM "${APP_KEY}" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "${APP_KEY}" "Version" "${APP_VERSION}"

  WriteRegStr HKLM "${APP_UNINST_KEY}" "DisplayName" "${APP_NAME}"
  WriteRegStr HKLM "${APP_UNINST_KEY}" "DisplayVersion" "${APP_VERSION}"
  WriteRegStr HKLM "${APP_UNINST_KEY}" "Publisher" "${APP_PUBLISHER}"
  WriteRegStr HKLM "${APP_UNINST_KEY}" "DisplayIcon" "$INSTDIR\${APP_EXE},0"
  WriteRegStr HKLM "${APP_UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${APP_UNINST_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKLM "${APP_UNINST_KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegStr HKLM "${APP_UNINST_KEY}" "URLInfoAbout" "https://gitee.com/zeroapp/zero-wallpaper"
  WriteRegDWORD HKLM "${APP_UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${APP_UNINST_KEY}" "NoRepair" 1

  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\App Paths\${APP_EXE}" "" "$INSTDIR\${APP_EXE}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\App Paths\${APP_EXE}" "Path" "$INSTDIR"

  CreateDirectory "$SMPROGRAMS\zero wallpaper"
  CreateShortCut "$SMPROGRAMS\zero wallpaper\zero wallpaper.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0
  CreateShortCut "$DESKTOP\zero wallpaper.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0

  ${If} $UpdateMode == "1"
    Delete "$INSTDIR\${APP_EXE}.old"
    Delete /REBOOTOK "$INSTDIR\${APP_EXE}.old"
    Sleep 400
    Exec '"$INSTDIR\${APP_EXE}"'
  ${EndIf}
SectionEnd

Function un.onInit
  SetRegView 64
  SetShellVarContext all
  Sleep 500
  nsExec::ExecToLog '"$SYSDIR\taskkill.exe" /F /IM "${APP_EXE}"'
  Pop $0
FunctionEnd

Section "Uninstall"
  SetShellVarContext all
  Delete "$DESKTOP\zero wallpaper.lnk"
  Delete "$SMPROGRAMS\zero wallpaper\zero wallpaper.lnk"
  RMDir "$SMPROGRAMS\zero wallpaper"

  DeleteRegKey HKLM "${APP_UNINST_KEY}"
  DeleteRegKey HKLM "${APP_KEY}"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\App Paths\${APP_EXE}"

  ; 清理当前用户的开机自启项（如果由本软件写入）。
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "zero wallpaper"

  Delete "$INSTDIR\${APP_EXE}"
  Delete "$INSTDIR\${APP_EXE}.old"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
SectionEnd
