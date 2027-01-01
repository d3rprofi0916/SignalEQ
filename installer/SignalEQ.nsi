Target amd64-unicode
RequestExecutionLevel user
ManifestDPIAware true
SetCompressor /SOLID lzma
AllowSkipFiles off
!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "Win\COM.nsh"

!define START_LINK "$SMPROGRAMS\SignalEQ.lnk"
!define DESKTOP_LINK "$DESKTOP\SignalEQ.lnk"

!define APPDIR "$LOCALAPPDATA\Programs\SignalEQ"
!define APPKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\SignalEQ"
!define RUNKEY "Software\Microsoft\Windows\CurrentVersion\Run"
!searchparse /file "../src/version.h" "#define SIGNALEQ_MAJOR " Major
!searchparse /file "../src/version.h" "#define SIGNALEQ_MINOR " Minor
!searchparse /file "../src/version.h" "#define SIGNALEQ_PATCH " Patch
!define AppVersion "${Major}.${Minor}.${Patch}"
VIProductVersion "${AppVersion}.0"
VIFileVersion "${AppVersion}.0"
VIAddVersionKey /LANG=1033 "ProductName" "SignalEQ"
VIAddVersionKey /LANG=1033 "FileDescription" "SignalEQ Setup"
VIAddVersionKey /LANG=1033 "FileVersion" "${AppVersion}"
VIAddVersionKey /LANG=1033 "ProductVersion" "${AppVersion}"
VIAddVersionKey /LANG=1033 "LegalCopyright" "SignalEQ contributors"
Name "SignalEQ ${AppVersion}"
OutFile "../build/SignalEQ-Setup-x64.exe"
InstallDir "${APPDIR}"
BrandingText "SignalEQ ${AppVersion}"
!define MUI_ICON "../src/SignalEQ.ico"
!define MUI_UNICON "../src/SignalEQ.ico"
!define MUI_LANGDLL_WINDOWTITLE "SignalEQ"
!define MUI_LANGDLL_INFO "Setup language / Sprache des Installationsprogramms"
!define MUI_PAGE_CUSTOMFUNCTION_SHOW DescribeInstall
!define MUI_WELCOMEPAGE_TEXT "$(Welcome)"
!insertmacro MUI_PAGE_WELCOME
Page custom ShortcutPage SaveChoices
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\SignalEQ.exe"
!insertmacro MUI_PAGE_FINISH
!define MUI_UNCONFIRMPAGE_TEXT_TOP "$(Removal)"
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "German"

LangString Welcome ${LANG_ENGLISH} "Setup will install SignalEQ for your Windows account. You can choose shortcuts on the next page.$\r$\n$\r$\n${APPDIR}$\r$\n$\r$\nYour profiles and settings will be kept. If you previously used a portable copy, confirm the new startup path when you first open the installed app."
LangString Welcome ${LANG_GERMAN} "SignalEQ wird für dein Windows-Konto installiert. Auf der nächsten Seite kannst du Verknüpfungen auswählen.$\r$\n$\r$\n${APPDIR}$\r$\n$\r$\nProfile und Einstellungen bleiben erhalten. Falls du die portable Ausgabe genutzt hast, bestätige beim ersten Start der installierten App den neuen Autostartpfad."
LangString ShortcutTitle ${LANG_ENGLISH} "Shortcuts"
LangString ShortcutTitle ${LANG_GERMAN} "Verknüpfungen"
LangString ShortcutPrompt ${LANG_ENGLISH} "Where would you like to open SignalEQ from?"
LangString ShortcutPrompt ${LANG_GERMAN} "Von wo aus möchtest du SignalEQ starten?"
LangString StartLabel ${LANG_ENGLISH} "Start menu"
LangString StartLabel ${LANG_GERMAN} "Startmenü"
LangString DesktopLabel ${LANG_ENGLISH} "Desktop"
LangString DesktopLabel ${LANG_GERMAN} "Desktop"
LangString ShortcutHint ${LANG_ENGLISH} "You can leave both boxes unchecked. Clearing a box removes the corresponding shortcut for this installation."
LangString ShortcutHint ${LANG_GERMAN} "Du kannst beide Felder leer lassen. Wenn du einen Haken entfernst, wird die zugehörige Verknüpfung dieser Installation entfernt."
LangString LinkConflict ${LANG_ENGLISH} "A shortcut with the same name already exists at the disabled location. It will be left unchanged."
LangString LinkConflict ${LANG_GERMAN} "Am ausgegrauten Speicherort gibt es bereits eine gleichnamige Verknüpfung. Sie bleibt unverändert."
LangString UpdateTitle ${LANG_ENGLISH} "Update SignalEQ"
LangString UpdateTitle ${LANG_GERMAN} "SignalEQ aktualisieren"
LangString UpdateButton ${LANG_ENGLISH} "Update"
LangString UpdateButton ${LANG_GERMAN} "Aktualisieren"
LangString UpdateText ${LANG_ENGLISH} "This installer will replace the installed copy of SignalEQ in place.$\r$\n$\r$\nYour profiles, language, startup settings and audio routing will be kept.$\r$\n$\r$\nUse the latest installer. Setup does not check for updates online."
LangString UpdateText ${LANG_GERMAN} "Dieses Setup ersetzt die installierte Kopie von SignalEQ im bisherigen Ordner.$\r$\n$\r$\nProfile, Sprache, Autostart und Audiozuordnung bleiben erhalten.$\r$\n$\r$\nVerwende das neueste Setup. Es prüft nicht online auf Updates."
LangString Removal ${LANG_ENGLISH} "Remove SignalEQ? Profiles, settings and logs will be kept. For direct playback, set the source app back to Default in the Windows volume mixer."
LangString Removal ${LANG_GERMAN} "SignalEQ entfernen? Profile, Einstellungen und Logs bleiben erhalten. Für direkten Ton die Quell-App im Windows-Lautstärkemixer wieder auf Standard stellen."
LangString Busy ${LANG_ENGLISH} "Close SignalEQ using Exit in the tray menu and close any other setup windows. Then try again."
LangString Busy ${LANG_GERMAN} "SignalEQ im Tray über Beenden schließen und weitere Setup-Fenster schließen. Danach erneut versuchen."
LangString Conflict ${LANG_ENGLISH} "This folder does not belong to this installation. Check the files in ${APPDIR}."
LangString Conflict ${LANG_GERMAN} "Dieser Ordner gehört nicht zu dieser Installation. Bitte die Dateien in ${APPDIR} prüfen."
LangString Failed ${LANG_ENGLISH} "Setup could not finish. Check write access and available disk space, then try again."
LangString Failed ${LANG_GERMAN} "Setup konnte nicht abgeschlossen werden. Schreibrechte und Speicherplatz prüfen und erneut versuchen."

!macro StopWithError message
    MessageBox MB_OK|MB_ICONEXCLAMATION "$(${message})" /SD IDOK
    SetErrorLevel 2
    Abort
!macroend

; Share the single-instance lock with both installed and portable builds.
Var AppLock
!macro LockApp
    System::Call 'kernel32::CreateMutexW(p 0, i 0, w "Local\SpotifyEQ.Realtek.Win11") p .r0 ?e'
    Pop $1
    ${If} $0 == 0
    ${OrIf} $1 == 183
        !insertmacro StopWithError Busy
    ${EndIf}
    StrCpy $AppLock $0
!macroend

; Product identity is stable across releases. An update never invokes the old
; uninstaller, which would otherwise remove this installation's startup entry.
Var Updating
Function DescribeInstall
    ${If} $Updating == 1
        ${NSD_SetText} $mui.WelcomePage.Title "$(UpdateTitle)"
        ${NSD_SetText} $mui.WelcomePage.Text "$(UpdateText)"
    ${EndIf}
FunctionEnd

; A link can be absent, point to this installation, or be unrelated.
; Read its target without launching it or asking Windows to resolve it.
Var LinkPath
Var LinkState
!macro DefineLinkState prefix
Function ${prefix}GetLinkState
    StrCpy $LinkState 0
    ${IfNot} ${FileExists} "$LinkPath"
        Return
    ${EndIf}
    StrCpy $LinkState 2
    !insertmacro ComHlpr_CreateInProcInstance ${CLSID_ShellLink} ${IID_IShellLink} r0 ""
    ${If} $0 P<> 0
        ${IUnknown::QueryInterface} $0 '("${IID_IPersistFile}",.r1)'
        ${If} $1 P<> 0
            ${IPersistFile::Load} $1 '("$LinkPath",0).r2'
            ${If} $2 == 0
                ${IShellLink::GetPath} $0 '(.r3,${NSIS_MAX_STRLEN},0,4).r2'
                ${If} $2 == 0
                ${AndIf} $3 == "$INSTDIR\SignalEQ.exe"
                    StrCpy $LinkState 1
                ${EndIf}
            ${EndIf}
            ${IUnknown::Release} $1 ""
        ${EndIf}
        ${IUnknown::Release} $0 ""
    ${EndIf}
FunctionEnd
!macroend
!insertmacro DefineLinkState ""
!insertmacro DefineLinkState "un."

Var StartChoice
Var DesktopChoice
Var StartBox
Var DesktopBox

Function ShortcutPage
    !insertmacro MUI_HEADER_TEXT "$(ShortcutTitle)" "$(ShortcutPrompt)"
    nsDialogs::Create 1018
    Pop $0
    ${If} $0 == error
        !insertmacro StopWithError Failed
    ${EndIf}
    ${NSD_CreateCheckbox} 0 8u 100% 14u "$(StartLabel)"
    Pop $StartBox
    ${NSD_CreateCheckbox} 0 30u 100% 14u "$(DesktopLabel)"
    Pop $DesktopBox
    ${If} $StartChoice == 2
        EnableWindow $StartBox 0
    ${Else}
        ${NSD_SetState} $StartBox $StartChoice
    ${EndIf}
    ${If} $DesktopChoice == 2
        EnableWindow $DesktopBox 0
    ${Else}
        ${NSD_SetState} $DesktopBox $DesktopChoice
    ${EndIf}
    ${NSD_CreateLabel} 0 58u 100% 34u "$(ShortcutHint)"
    Pop $0
    ${If} $StartChoice == 2
    ${OrIf} $DesktopChoice == 2
        ${NSD_CreateLabel} 0 98u 100% 34u "$(LinkConflict)"
        Pop $0
    ${EndIf}
    ${If} $Updating == 1
        GetDlgItem $0 $HWNDPARENT 1
        ${NSD_SetText} $0 "$(UpdateButton)"
    ${EndIf}
    GetFunctionAddress $0 SaveChoices
    nsDialogs::OnBack $0
    nsDialogs::Show
FunctionEnd

Function SaveChoices
    ${If} $StartChoice != 2
        ${NSD_GetState} $StartBox $StartChoice
    ${EndIf}
    ${If} $DesktopChoice != 2
        ${NSD_GetState} $DesktopBox $DesktopChoice
    ${EndIf}
FunctionEnd

; Recheck before writing or deleting. Never replace a different shortcut.
!macro ApplyChoice prefix path choice
    StrCpy $LinkPath "${path}"
    Call ${prefix}GetLinkState
    ${If} $LinkState == 1
    ${AndIf} ${choice} == 0
        Delete "$LinkPath"
    ${ElseIf} $LinkState == 0
    ${AndIf} ${choice} == 1
        CreateShortcut "$LinkPath" "$INSTDIR\SignalEQ.exe"
    ${EndIf}
!macroend

Function .onInit
    SetShellVarContext current
    SetRegView 64
    StrCpy $INSTDIR "${APPDIR}"
    !insertmacro MUI_LANGDLL_DISPLAY
    !insertmacro LockApp
    ReadRegStr $0 HKCU "${APPKEY}" "InstallLocation"
    ${If} $0 == $INSTDIR
        StrCpy $Updating 1
    ${Else}
        ${If} $0 != ""
        ${OrIf} ${FileExists} "$INSTDIR\*.*"
            !insertmacro StopWithError Conflict
        ${EndIf}
    ${EndIf}
    ; The actual files are the defaults on updates, including older installs.
    StrCpy $LinkPath "${START_LINK}"
    Call GetLinkState
    StrCpy $StartChoice $LinkState
    ${If} $Updating != 1
    ${AndIf} $StartChoice == 0
        StrCpy $StartChoice 1
    ${EndIf}
    StrCpy $LinkPath "${DESKTOP_LINK}"
    Call GetLinkState
    StrCpy $DesktopChoice $LinkState
FunctionEnd

Function un.onInit
    SetShellVarContext current
    SetRegView 64
    ReadRegStr $0 HKCU "${APPKEY}" "InstallerLanguage"
    ${If} $0 != ""
        StrCpy $LANGUAGE $0
    ${EndIf}
    ReadRegStr $0 HKCU "${APPKEY}" "InstallLocation"
    ${If} $INSTDIR != "${APPDIR}"
    ${OrIf} $0 != $INSTDIR
        !insertmacro StopWithError Conflict
    ${EndIf}
    !insertmacro LockApp
FunctionEnd

Section "SignalEQ"
    ClearErrors
    SetOutPath "$INSTDIR"
    ; Stage the executable beside the target so a failed copy preserves the old binary.
    GetTempFileName $2 "$INSTDIR"
    ${If} ${Errors}
        !insertmacro StopWithError Failed
    ${EndIf}
    File /oname=$2 "../SignalEQ.exe"
    System::Call 'kernel32::MoveFileExW(w r2, w "$INSTDIR\SignalEQ.exe", i 9) i .r0'
    ${If} $0 == 0
        Delete "$2"
        !insertmacro StopWithError Failed
    ${EndIf}
    WriteUninstaller "$INSTDIR\Uninstall.exe"
    WriteRegStr HKCU "${APPKEY}" "DisplayName" "SignalEQ"
    WriteRegStr HKCU "${APPKEY}" "DisplayVersion" "${AppVersion}"
    WriteRegStr HKCU "${APPKEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${APPKEY}" "DisplayIcon" "$INSTDIR\SignalEQ.exe,0"
    WriteRegStr HKCU "${APPKEY}" "InstallerLanguage" "$LANGUAGE"
    WriteRegStr HKCU "${APPKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegStr HKCU "${APPKEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
    WriteRegDWORD HKCU "${APPKEY}" "NoModify" 1
    WriteRegDWORD HKCU "${APPKEY}" "NoRepair" 1
    !insertmacro ApplyChoice "" "${START_LINK}" $StartChoice
    !insertmacro ApplyChoice "" "${DESKTOP_LINK}" $DesktopChoice
    ${If} ${Errors}
        !insertmacro StopWithError Failed
    ${EndIf}
    ; Let the finish page launch the application.
    System::Call 'kernel32::CloseHandle(p $AppLock)'
SectionEnd

Section "Uninstall"
    ClearErrors
    Delete "$INSTDIR\SignalEQ.exe"
    ${If} ${Errors}
        !insertmacro StopWithError Failed
    ${EndIf}
    ReadRegStr $0 HKCU "${RUNKEY}" "SignalEQ"
    ${If} $0 == '"$INSTDIR\SignalEQ.exe" --startup'
    ${OrIf} $0 == '"$INSTDIR\SignalEQ.exe" --tray'
        DeleteRegValue HKCU "${RUNKEY}" "SignalEQ"
    ${EndIf}
    !insertmacro ApplyChoice "un." "${START_LINK}" 0
    !insertmacro ApplyChoice "un." "${DESKTOP_LINK}" 0
    DeleteRegKey HKCU "${APPKEY}"
    Delete "$INSTDIR\Uninstall.exe"
    ; No recursive deletion. User files and the shared AppData folder are preserved.
    RMDir "$INSTDIR"
SectionEnd
