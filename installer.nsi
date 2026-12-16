Target amd64-unicode
Unicode true
RequestExecutionLevel user
ManifestDPIAware true
SetCompressor /SOLID lzma
!include "MUI2.nsh"
!include "nsDialogs.nsh"
!include "LogicLib.nsh"
!define APPKEY "Software\SnipIT"
!define RUNKEY "Software\Microsoft\Windows\CurrentVersion\Run"
!define UNKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\SnipIT"
Name "SnipIT"
OutFile "build/SnipIT-Setup-1.9.1-x64.exe"
InstallDir "$LOCALAPPDATA\Programs\SnipIT"
BrandingText "SnipIT    /    1.9.1"
VIProductVersion "1.9.1.0"
VIAddVersionKey "ProductName" "SnipIT"
VIAddVersionKey "FileDescription" "SnipIT Setup"
VIAddVersionKey "FileVersion" "1.9.1"
VIAddVersionKey "ProductVersion" "1.9.1"
VIAddVersionKey "LegalCopyright" "Copyright (c) 2026 SnipIT contributors"
!define MUI_ICON "src/snipit.ico"
!define MUI_UNICON "src/snipit.ico"
Var Folder
Var AutoStart
Var Shortcut
Var EditField
Var StartupCheck
Var DesktopCheck
Var Page
Var HotkeyFinish
Var Upgrade
Var Stage
Var QuietRequested
Var Problem
Var SetupMutex

Page custom OptionsShow OptionsLeave
Page custom HotkeyShow HotkeyLeave
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_TITLE "You're ready to snip"
!define MUI_FINISHPAGE_TEXT "$HotkeyFinish$\r$\n$\r$\nDrag to select a rectangle. Release to save and copy. Press Esc to cancel."
!define MUI_FINISHPAGE_RUN "$INSTDIR\SnipIT.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Start SnipIT now"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!include "hotkey.nsh"

!macro CheckRunning
retry:
    FindWindow $0 "SnipIT.Tray.v1"
    ${If} $0 != 0
        MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "Please exit SnipIT from the system tray, then click Retry." /SD IDCANCEL IDRETRY retry
        Abort
    ${EndIf}
!macroend

Function ShowUpgradeError
    ${If} $QuietRequested != 1
        ; This still shows a real error after a normal one-click upgrade
        ; switched to silent mode to omit the options and Finish pages.
        System::Call 'user32::MessageBoxW(p 0, w "$Problem", w "SnipIT Setup", i 0x00040010)i'
    ${EndIf}
FunctionEnd

Function .onInit
    SetRegView 64
    SetShellVarContext current
    StrCpy $QuietRequested 0
    IfSilent 0 +2
    StrCpy $QuietRequested 1
    StrCpy $Upgrade 0
    System::Call 'kernel32::CreateMutexW(p 0, i 0, w "Local\SnipIT-Setup-2AD569A0")p .r0 ?e'
    Pop $1
    StrCpy $SetupMutex $0
    ${If} $0 == 0
    ${OrIf} $1 == 183
        StrCpy $Problem "Another SnipIT setup is running. Wait for it to finish, then try again."
        Call ShowUpgradeError
        SetErrorLevel 3
        Abort
    ${EndIf}
    ReadRegStr $0 HKCU "${UNKEY}" "InstallLocation"
    ${If} $0 != ""
        StrCpy $3 $0
        InitPluginsDir
        SetOutPath "$PLUGINSDIR"
        File /oname=SnipIT-Upgrade.exe "build/SnipIT-Upgrade.exe"
        nsExec::ExecToStack '"$PLUGINSDIR\SnipIT-Upgrade.exe" check "$3"'
        Pop $0
        Pop $1
        ${If} $0 == 0
            StrCpy $INSTDIR $3
            StrCpy $Upgrade 1
            SetSilent silent
            Return
        ${EndIf}
    ${EndIf}
    !insertmacro CheckRunning
    ReadRegStr $Folder HKCU "${APPKEY}" "Folder"
    Call LoadHotkey
    StrCpy $AutoStart 1
    StrCpy $Shortcut 0
    ${If} $Folder == ""
        StrCpy $Folder "$PICTURES\SnipIT"
    ${Else}
        ReadRegStr $0 HKCU "${RUNKEY}" "SnipIT"
        ${If} $0 == ""
            StrCpy $AutoStart 0
        ${EndIf}
        IfFileExists "$DESKTOP\SnipIT.lnk" 0 +2
        StrCpy $Shortcut 1
    ${EndIf}
FunctionEnd

Function CleanUpgradeStage
    ${If} $Stage != ""
        Delete "$Stage\SnipIT.exe"
        Delete "$Stage\LICENSE"
        Delete "$Stage\SnipIT-source.zip"
        Delete "$Stage\Uninstall.exe"
        Delete "$Stage\previous-SnipIT.exe"
        Delete "$Stage\previous-LICENSE"
        Delete "$Stage\previous-SnipIT-source.zip"
        Delete "$Stage\previous-Uninstall.exe"
        RMDir "$Stage"
    ${EndIf}
FunctionEnd

Function ApplyUpgrade
    StrCpy $Stage ""
    ClearErrors
    GetTempFileName $Stage "$INSTDIR"
    IfErrors stagefailed
    Delete "$Stage"
    IfErrors stagefailed
    CreateDirectory "$Stage"
    IfErrors stagefailed
    SetOutPath "$Stage"
    IfErrors stagefailed
    File "build/SnipIT.exe"
    File "LICENSE"
    File "build/SnipIT-source.zip"
    IfErrors stagefailed
    WriteUninstaller "$Stage\Uninstall.exe"
    IfErrors stagefailed
    nsExec::ExecToStack '"$PLUGINSDIR\SnipIT-Upgrade.exe" apply "$INSTDIR" "$Stage"'
    Pop $0
    Pop $1
    SetOutPath "$INSTDIR"
    ${If} $0 != 5
    ${AndIf} $0 != "error"
        Call CleanUpgradeStage
    ${EndIf}
    ; A launch failure doesn't invalidate the completed update.
    ${If} $0 == 7
        StrCpy $Problem "SnipIT was updated. Start it again from the Start menu."
        Call ShowUpgradeError
        Return
    ${EndIf}
    ${If} $0 == 0
        Return
    ${ElseIf} $0 == 3
        StrCpy $Problem "SnipIT hasn't closed yet. Finish your current capture or close any SnipIT dialogs and run this installer again. No program files were changed."
    ${ElseIf} $0 == 4
        StrCpy $Problem "SnipIT couldn't replace all program files, so your previous version was restored. Close any other SnipIT sessions and try again."
    ${ElseIf} $0 == 5
        StrCpy $Problem "SnipIT couldn't finish or restore all program files. Backups were kept in:$\r$\n$Stage"
    ${ElseIf} $0 == 6
        StrCpy $Problem "A newer version of SnipIT is already installed. No files were changed."
    ${Else}
        StrCpy $Problem "SnipIT couldn't verify or prepare this update. Check that the installer can access your SnipIT folder, then try again."
    ${EndIf}
    SetErrorLevel 2
    Call ShowUpgradeError
    Abort
stagefailed:
    SetOutPath "$INSTDIR"
    ${If} $Stage != ""
        Call CleanUpgradeStage
    ${EndIf}
    StrCpy $Problem "SnipIT couldn't prepare its update files. Free some disk space or check your folder permissions, then try again. Your current installation was not changed."
    SetErrorLevel 2
    Call ShowUpgradeError
    Abort
FunctionEnd

Function Browse
    Pop $0
    ${NSD_GetText} $EditField $Folder
    nsDialogs::SelectFolderDialog "Choose your captures folder" "$Folder"
    Pop $1
    ${If} $1 != "error"
        ${NSD_SetText} $EditField "$1"
    ${EndIf}
FunctionEnd

Function OptionsShow
    !insertmacro MUI_HEADER_TEXT "Set up SnipIT" "Choose your capture folder and sign-in preferences."
    nsDialogs::Create 1018
    Pop $Page
    ${If} $Page == error
        Abort
    ${EndIf}
    ${NSD_CreateLabel} 0 0 100% 20u "Each snip is copied to your clipboard and saved as a PNG. Choose your capture folder below. You can set your shortcut on the next page."
    Pop $0
    ${NSD_CreateLabel} 0 28u 100% 10u "Save screenshots in"
    Pop $0
    ${NSD_CreateDirRequest} 0 41u 228u 14u "$Folder"
    Pop $EditField
    ${NSD_CreateBrowseButton} 232u 40u 65u 16u "Browse..."
    Pop $0
    ${NSD_OnClick} $0 Browse
    ${NSD_CreateCheckBox} 0 69u 100% 12u "Start SnipIT when I sign in"
    Pop $StartupCheck
    ${NSD_SetState} $StartupCheck $AutoStart
    ${NSD_CreateCheckBox} 0 86u 100% 12u "Add a desktop shortcut"
    Pop $DesktopCheck
    ${NSD_SetState} $DesktopCheck $Shortcut
    ${NSD_CreateLabel} 0 109u 100% 16u "No account, cloud service or administrator access required."
    Pop $0
    nsDialogs::Show
FunctionEnd

Function OptionsLeave
    ${NSD_GetText} $EditField $Folder
    ${NSD_GetState} $StartupCheck $AutoStart
    ${NSD_GetState} $DesktopCheck $Shortcut
    StrLen $0 $Folder
    ${If} $0 > 200
    ${OrIf} $0 < 3
        Goto invalid
    ${EndIf}
    StrCpy $0 $Folder 2 1
    StrCpy $1 $Folder 2
    ${If} $0 != ":\"
    ${AndIf} $1 != "\\"
        Goto invalid
    ${EndIf}
    ClearErrors
    CreateDirectory "$Folder"
    IfErrors invalid
    GetTempFileName $1 "$Folder"
    IfErrors invalid
    Delete "$1"
    Return
invalid:
    MessageBox MB_ICONEXCLAMATION|MB_OK "Choose a writable, full folder path of 200 characters or fewer."
    Abort
FunctionEnd

Section "SnipIT"
    SetRegView 64
    ${If} $Upgrade == 1
        Call ApplyUpgrade
        Goto done
    ${EndIf}
    SetOutPath "$INSTDIR"
    File "build/SnipIT.exe"
    File "LICENSE"
    File "build/SnipIT-source.zip"
    ClearErrors
    WriteUninstaller "$INSTDIR\Uninstall.exe"
    WriteRegStr HKCU "${APPKEY}" "Folder" "$Folder"
    WriteRegDWORD HKCU "${APPKEY}" "Hotkey" $HotkeyValue
    WriteRegStr HKCU "${UNKEY}" "DisplayName" "SnipIT"
    WriteRegStr HKCU "${UNKEY}" "DisplayVersion" "1.9.1"
    WriteRegStr HKCU "${UNKEY}" "Publisher" "SnipIT contributors"
    WriteRegStr HKCU "${UNKEY}" "DisplayIcon" "$INSTDIR\SnipIT.exe"
    WriteRegStr HKCU "${UNKEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${UNKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegDWORD HKCU "${UNKEY}" "NoRepair" 1
    WriteRegDWORD HKCU "${UNKEY}" "NoModify" 1
    CreateShortCut "$SMPROGRAMS\SnipIT.lnk" "$INSTDIR\SnipIT.exe"
    IfErrors failed
    ${If} $AutoStart == 1
        WriteRegStr HKCU "${RUNKEY}" "SnipIT" '"$INSTDIR\SnipIT.exe" --startup'
    ${Else}
        DeleteRegValue HKCU "${RUNKEY}" "SnipIT"
        ClearErrors
    ${EndIf}
    ${If} $Shortcut == 1
        CreateShortCut "$DESKTOP\SnipIT.lnk" "$INSTDIR\SnipIT.exe"
    ${Else}
        IfFileExists "$DESKTOP\SnipIT.lnk" 0 +2
        Delete "$DESKTOP\SnipIT.lnk"
    ${EndIf}
    IfErrors 0 done
failed:
    MessageBox MB_OK|MB_ICONSTOP "Setup could not write all settings. Check your Windows account permissions." /SD IDOK
    Abort
done:
SectionEnd

Function un.onInit
    SetRegView 64
    SetShellVarContext current
    !insertmacro CheckRunning
FunctionEnd

Section "Uninstall"
    SetRegView 64
    DeleteRegValue HKCU "${RUNKEY}" "SnipIT"
    DeleteRegKey HKCU "${APPKEY}"
    DeleteRegKey HKCU "${UNKEY}"
    Delete "$SMPROGRAMS\SnipIT.lnk"
    Delete "$DESKTOP\SnipIT.lnk"
    Delete "$INSTDIR\SnipIT.exe"
    Delete "$INSTDIR\LICENSE"
    Delete "$INSTDIR\SnipIT-source.zip"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
SectionEnd

