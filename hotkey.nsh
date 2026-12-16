; Hotkey setting is one DWORD: (virtual-key << 8) | modifiers.
; Keep the allowed values in sync with src/hotkey.hpp.
!define HOTKEY_DEFAULT 0x5A06
Var HotkeyValue
Var ModList
Var KeyList

Function LoadHotkey
    ClearErrors
    ReadRegDWORD $HotkeyValue HKCU "${APPKEY}" "Hotkey"
    IfErrors fallback
    IntOp $0 $HotkeyValue >> 8
    IntOp $1 $HotkeyValue & 0xFF
    ${If} $1 != 6
    ${AndIf} $1 != 3
    ${AndIf} $1 != 5
    ${AndIf} $1 != 7
        Goto fallback
    ${EndIf}
    ${If} $0 >= 65
    ${AndIf} $0 <= 90
        Return
    ${EndIf}
    ${If} $0 >= 48
    ${AndIf} $0 <= 57
        Return
    ${EndIf}
    ${If} $0 >= 112
    ${AndIf} $0 <= 122
        Return
    ${EndIf}
fallback:
    StrCpy $HotkeyValue ${HOTKEY_DEFAULT}
    ClearErrors
FunctionEnd

!macro AddHotkeyChoice LIST LABEL VALUE SELECTED
    SendMessage ${LIST} ${CB_ADDSTRING} 0 "STR:${LABEL}" $R8
    SendMessage ${LIST} ${CB_SETITEMDATA} $R8 ${VALUE}
    ${If} ${VALUE} == ${SELECTED}
        ${NSD_CB_SetSelectionIndex} ${LIST} $R8
    ${EndIf}
!macroend

Function HotkeyDefault
    Pop $0
    ${NSD_CB_SetSelectionIndex} $ModList 0
    ${NSD_CB_SetSelectionIndex} $KeyList 25
FunctionEnd

Function HotkeyShow
    !insertmacro MUI_HEADER_TEXT "Choose a capture shortcut" "Your hotkey opens the capture overlay from any app."
    nsDialogs::Create 1018
    Pop $Page
    ${If} $Page == error
        MessageBox MB_OK|MB_ICONSTOP "Setup could not open the shortcut page."
        Quit
    ${EndIf}
    ${NSD_CreateLabel} 0 2u 100% 24u "Choose a modifier combination and a key, then continue. The default is Ctrl+Shift+Z."
    Pop $0
    ${NSD_CreateLabel} 0 36u 120u 12u "Modifiers"
    Pop $0
    ${NSD_CreateLabel} 137u 36u 70u 12u "Key"
    Pop $0
    ${NSD_CreateDropList} 0 51u 126u 78u ""
    Pop $ModList
    ${NSD_CreateDropList} 137u 51u 59u 103u ""
    Pop $KeyList
    ${NSD_CreateButton} 208u 50u 82u 15u "Use default"
    Pop $0
    ${NSD_OnClick} $0 HotkeyDefault

    IntOp $0 $HotkeyValue & 0xFF
    IntOp $1 $HotkeyValue >> 8
    !insertmacro AddHotkeyChoice $ModList "Ctrl+Shift" 6 $0
    !insertmacro AddHotkeyChoice $ModList "Ctrl+Alt" 3 $0
    !insertmacro AddHotkeyChoice $ModList "Alt+Shift" 5 $0
    !insertmacro AddHotkeyChoice $ModList "Ctrl+Alt+Shift" 7 $0

    StrCpy $2 "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
    StrCpy $3 0
    ${DoWhile} $3 < 36
        StrCpy $4 $2 1 $3
        ${If} $3 < 26
            IntOp $5 $3 + 65
        ${Else}
            IntOp $5 $3 + 22
        ${EndIf}
        !insertmacro AddHotkeyChoice $KeyList "$4" $5 $1
        IntOp $3 $3 + 1
    ${Loop}
    StrCpy $3 1
    ${DoWhile} $3 <= 11
        IntOp $5 $3 + 111
        !insertmacro AddHotkeyChoice $KeyList "F$3" $5 $1
        IntOp $3 $3 + 1
    ${Loop}

    ${NSD_CreateLabel} 0 81u 96% 28u "Setup checks whether Windows can register the shortcut. You can always open a new snip from the SnipIT tray icon."
    Pop $0
    ${NSD_CreateLabel} 0 116u 96% 25u "Use Ctrl+Shift if Ctrl+Alt interferes with typing special characters on your keyboard."
    Pop $0
    nsDialogs::Show
FunctionEnd

Function HotkeyLeave
    ${NSD_CB_GetSelectionIndex} $ModList $0
    ${NSD_CB_GetSelectionIndex} $KeyList $1
    ${If} $0 < 0
    ${OrIf} $1 < 0
        MessageBox MB_OK|MB_ICONEXCLAMATION "Select both modifiers and a key."
        Abort
    ${EndIf}
    SendMessage $ModList ${CB_GETITEMDATA} $0 0 $2
    SendMessage $KeyList ${CB_GETITEMDATA} $1 0 $1
    ${If} $2 < 0
    ${OrIf} $1 < 0
        MessageBox MB_OK|MB_ICONEXCLAMATION "Select a valid shortcut."
        Abort
    ${EndIf}
    ${NSD_GetText} $ModList $4
    ${NSD_GetText} $KeyList $5
    IntOp $0 $1 << 8
    IntOp $HotkeyValue $0 | $2
    IntOp $2 $2 | 0x4000
    System::Call 'user32::RegisterHotKey(p 0, i 0x534E, i r2, i r1)i.r3'
    ${If} $3 == 0
        MessageBox MB_YESNO|MB_ICONEXCLAMATION|MB_DEFBUTTON2 "$4+$5 is unavailable. Windows or another app may be using it.$\r$\n$\r$\nKeep it and install anyway? You can still capture from the tray icon. Select No to choose a different shortcut." IDYES keep
        Abort
keep:
        StrCpy $HotkeyFinish "Your chosen shortcut ($4+$5) was unavailable during setup. Use the SnipIT tray icon to capture or retry the shortcut."
    ${Else}
        System::Call 'user32::UnregisterHotKey(p 0, i 0x534E)'
        StrCpy $HotkeyFinish "Press $4+$5 or click the SnipIT tray icon to open the capture overlay."
    ${EndIf}
FunctionEnd

