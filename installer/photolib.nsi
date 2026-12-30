; PhotoLib NSIS installer script (per-user install, no admin required)
Unicode True
!include "MUI2.nsh"
!include "nsDialogs.nsh"

!define APP_NAME "PhotoLib"
!define APP_VERSION "1.0.0"
!define APP_PUBLISHER "PhotoLib"
!define APP_EXE "PhotoLib.exe"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\PhotoLib"

!ifndef PHOTOLIB_ROOT
    !define PHOTOLIB_ROOT "${__FILEDIR__}\.."
!endif

Name "${APP_NAME}"
OutFile "${PHOTOLIB_ROOT}\release\PhotoLib-Setup.exe"
InstallDir "$LOCALAPPDATA\Programs\PhotoLib"
RequestExecutionLevel user
SetCompressor /SOLID lzma
ShowInstDetails show

VIProductVersion "1.0.0.0"
VIAddVersionKey "ProductName" "${APP_NAME}"
VIAddVersionKey "CompanyName" "${APP_PUBLISHER}"
VIAddVersionKey "LegalCopyright" "Copyright (C) 2026 PhotoLib"
VIAddVersionKey "FileDescription" "PhotoLib Local Photo Manager"
VIAddVersionKey "FileVersion" "${APP_VERSION}"
VIAddVersionKey "ProductVersion" "${APP_VERSION}"

!define MUI_ICON "${PHOTOLIB_ROOT}\assets\icons\app_icon.ico"
!define MUI_UNICON "${PHOTOLIB_ROOT}\assets\icons\app_icon.ico"
!define MUI_ABORTWARNING

!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_TEXT "立即运行 PhotoLib"
!define MUI_FINISHPAGE_RUN_FUNCTION LaunchPhotoLib

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "SimpChinese"

Function LaunchPhotoLib
    Exec '"$INSTDIR\PhotoLib.exe"'
FunctionEnd

Section "安装 ${APP_NAME}" SecMain
    SetOutPath "$INSTDIR"
    File /r "${PHOTOLIB_ROOT}\dist\stage\*"
    WriteUninstaller "$INSTDIR\Uninstall.exe"

    CreateDirectory "$SMPROGRAMS\PhotoLib"
    CreateShortcut "$SMPROGRAMS\PhotoLib\PhotoLib.lnk" "$INSTDIR\PhotoLib.exe" "" "$INSTDIR\PhotoLib.exe" 0
    CreateShortcut "$SMPROGRAMS\PhotoLib\卸载 PhotoLib.lnk" "$INSTDIR\Uninstall.exe" "" "$INSTDIR\Uninstall.exe" 0
    CreateShortcut "$DESKTOP\PhotoLib.lnk" "$INSTDIR\PhotoLib.exe" "" "$INSTDIR\PhotoLib.exe" 0

    WriteRegStr HKCU "${UNINST_KEY}" "DisplayName" "${APP_NAME}"
    WriteRegStr HKCU "${UNINST_KEY}" "DisplayVersion" "${APP_VERSION}"
    WriteRegStr HKCU "${UNINST_KEY}" "Publisher" "${APP_PUBLISHER}"
    WriteRegStr HKCU "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\PhotoLib.exe"
    WriteRegStr HKCU "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${UNINST_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegStr HKCU "${UNINST_KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
    WriteRegDWORD HKCU "${UNINST_KEY}" "NoModify" 1
    WriteRegDWORD HKCU "${UNINST_KEY}" "NoRepair" 1
SectionEnd

Section "Uninstall"
    Delete "$DESKTOP\PhotoLib.lnk"
    RMDir /r "$SMPROGRAMS\PhotoLib"
    DeleteRegKey HKCU "${UNINST_KEY}"

    ${If} ${Silent}
        Goto keepData
    ${Else}
        MessageBox MB_YESNO|MB_DEFBUTTON2 "是否同时删除本地图库数据（data 文件夹：索引、缓存等）？$\r$\n选择「否」将保留这些数据以便下次安装继续使用。" IDNO keepData
    ${EndIf}
    RMDir /r "$INSTDIR"
    Goto unDone

    keepData:
        FindFirst $0 $1 "$INSTDIR\*.*"
        loop:
            StrCmp $1 "" done
            StrCmp $1 "." next
            StrCmp $1 ".." next
            StrCmp $1 "data" next
            IfFileExists "$INSTDIR\$1\*.*" 0 isFile
                RMDir /r "$INSTDIR\$1"
                Goto next
            isFile:
                Delete "$INSTDIR\$1"
            next:
                FindNext $0 $1
                Goto loop
        done:
            FindClose $0
            RMDir "$INSTDIR"

    unDone:
SectionEnd
