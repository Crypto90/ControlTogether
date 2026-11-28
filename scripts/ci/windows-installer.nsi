; SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
;
; The Windows installer of ControlTogether (called PSRemotePlayTogether before 0.9.0): the same folder the .zip holds, put where
; Windows keeps a user's own programs, with an entry in the Start menu and in the list of
; installed apps. scripts/ci/build-windows.sh builds it with makensis:
;
;   makensis -DVERSION=1.2.3 -DFILEVERSION=1.2.3.0 -DSOURCE=dist/ControlTogether \
;            -DICON=gui/chiaking.ico -DOUTFILE=dist/ControlTogether-1.2.3-windows-x64-setup.exe \
;            scripts/ci/windows-installer.nsi
;
; It installs for the user alone, into %LOCALAPPDATA%\Programs: no administrator is asked, and
; the app can still replace its own folder when it updates itself (gui/src/appupdater.cpp),
; which it could not under "Program Files". The uninstaller it leaves in the folder is carried
; over by the app on every such update.
;
; One thing needs the administrator once, and only if it is chosen: the controller driver friends
; play through (ViGEmBus' own signed setup, in drivers/ of the app's folder; gui/src/virtualpads.cpp).
; Windows asks whether it may change the computer, the rest goes without windows. It is offered
; only while the driver is missing, and never without the pages (/S: the app's update and the
; build's test); the Host page sets it up later at one click as well. The uninstaller leaves it:
; other programs may use it, and it has its own entry in the list of installed apps.
;
; The app's folder is the app's alone: an update, a newer installer and the uninstaller each
; replace or remove it as a whole. So the installer only takes a folder that is new, empty, or
; already holds the app.

Unicode true
; A 64-bit installer for a 64-bit app. (It also lets the build try the installer with the
; 64-bit Wine it already has; NSIS' usual 32-bit one would need a second Wine.)
Target amd64-unicode
ManifestDPIAware true
SetCompressor /SOLID lzma
RequestExecutionLevel user

!define APP "ControlTogether"
; The names from before 0.9.0, which stay where Windows and older apps look for them: the
; program (apps before 0.9.0 look for it when they update themselves), the entry in the list of
; installed apps (an install from then is found and updated where it is), the starts with the login
!define OLD "PSRemotePlayTogether"
!define EXE "PSRemotePlayTogether.exe"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${OLD}"
; The controller driver's service, there once it is installed
!define DRIVER_KEY "SYSTEM\CurrentControlSet\Services\ViGEmBus"

!ifndef VERSION
  !error "say which version: -DVERSION=1.2.3"
!endif
!ifndef FILEVERSION
  !define FILEVERSION "0.0.0.0"
!endif
!ifndef SOURCE
  !error "say where the app's folder is: -DSOURCE=dist/ControlTogether"
!endif
!ifndef OUTFILE
  !define OUTFILE "${APP}-${VERSION}-windows-x64-setup.exe"
!endif

Name "${APP}"
OutFile "${OUTFILE}"
InstallDir "$LOCALAPPDATA\Programs\${APP}"
; Where it was installed before, if it was: an install from before 0.9.0 stays in its folder
InstallDirRegKey HKCU "${UNINSTALL_KEY}" "InstallLocation"
BrandingText "${APP} ${VERSION}"

VIProductVersion "${FILEVERSION}"
VIAddVersionKey "ProductName" "${APP}"
VIAddVersionKey "FileDescription" "${APP} installer"
VIAddVersionKey "CompanyName" "GamerNova.net"
VIAddVersionKey "LegalCopyright" "AGPLv3. GamerNova.net; chiaki-ng by Street Pea; Chiaki by Florian Markl"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"

!include "MUI2.nsh"
!include "FileFunc.nsh"
!include "Sections.nsh"

!ifdef ICON
  !define MUI_ICON "${ICON}"
  !define MUI_UNICON "${ICON}"
!endif
!define MUI_ABORTWARNING

!define MUI_WELCOMEPAGE_TEXT "This puts ${APP} ${VERSION} on this computer, for you alone, and the app can update itself later.$\r$\n$\r$\nClose ${APP} first if it is running."
!insertmacro MUI_PAGE_WELCOME

; The licence says what one may do with the app and its source code. Nobody has to agree to it to use the app.
!define MUI_LICENSEPAGE_TEXT_TOP "${APP} is free software under the GNU Affero General Public License:"
!define MUI_LICENSEPAGE_TEXT_BOTTOM "You do not have to agree to it to use the app. It says what you may do with the app and its source code."
!define MUI_LICENSEPAGE_BUTTON "$(^NextBtn)"
; (paths on the computer that builds this are written with /: makensis runs on Linux here)
!insertmacro MUI_PAGE_LICENSE "${SOURCE}/LICENSE.txt"

; Only while the controller driver is missing
!define MUI_PAGE_CUSTOMFUNCTION_PRE ComponentsPre
!define MUI_COMPONENTSPAGE_TEXT_TOP "So that friends can play a game of this computer, each on their own controller, ${APP} needs a small controller driver. Windows asks once whether it may add it. You can also set it up later, on the Host page."
!define MUI_COMPONENTSPAGE_TEXT_COMPLIST "What to set up:"
!define MUI_COMPONENTSPAGE_NODESC
!insertmacro MUI_PAGE_COMPONENTS

!define MUI_DIRECTORYPAGE_TEXT_TOP "${APP} needs a folder of its own: a new one, an empty one, or the one it is already in. The folder is replaced as a whole when the app updates."
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES

!define MUI_FINISHPAGE_RUN "$INSTDIR\${EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "Start ${APP}"
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

; ---------------------------------------------------------------- what both sides check

; The app's program cannot be replaced or removed while it runs: opening it for writing tells.
; $R8 is 1 when the app is closed (or not there), 0 when it runs and the user gave up.
!macro WaitUntilClosed
  StrCpy $R8 1
  IfFileExists "$INSTDIR\${EXE}" 0 closed_done
  closed_try:
    ClearErrors
    FileOpen $R0 "$INSTDIR\${EXE}" a
    IfErrors closed_running
    FileClose $R0
    Goto closed_done
  closed_running:
    StrCpy $R8 0
    ; Nobody to ask when it runs without its windows
    IfSilent closed_done
    MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "${APP} is still running.$\r$\n$\r$\nClose it, then choose Retry." IDRETRY closed_again
    Goto closed_done
  closed_again:
    StrCpy $R8 1
    Goto closed_try
  closed_done:
!macroend

; $R9 is 1 when $INSTDIR can be the app's folder (new, empty, or the app is in it), 0 when
; something else is in it
Function FolderIsOurs
  StrCpy $R9 1
  IfFileExists "$INSTDIR\*.*" 0 ours
  IfFileExists "$INSTDIR\${EXE}" ours
  FindFirst $R0 $R1 "$INSTDIR\*.*"
  look:
    StrCmp $R1 "" close
    StrCmp $R1 "." next
    StrCmp $R1 ".." next
    StrCpy $R9 0
    Goto close
  next:
    FindNext $R0 $R1
    Goto look
  close:
    FindClose $R0
  ours:
FunctionEnd

; "Next" on the page for the folder stays grey while the folder holds something else
Function .onVerifyInstDir
  Call FolderIsOurs
  StrCmp $R9 1 +2
    Abort
FunctionEnd

; $R7 is 1 when the controller driver is not on this computer (uses $R6 too)
Function DriverMissing
  StrCpy $R7 0
  ClearErrors
  ReadRegStr $R6 HKLM "${DRIVER_KEY}" "ImagePath"
  IfErrors 0 +2
    StrCpy $R7 1
FunctionEnd

; ---------------------------------------------------------------- installing

Section "${APP}" SecApp
  SectionIn RO
  Call FolderIsOurs
  StrCmp $R9 1 folder_ok
    ; Reached only without the pages (/S with /D=): there the page could not say no
    SetErrorLevel 2
    DetailPrint "The folder holds other things; ${APP} needs a folder of its own."
    Abort "The folder holds other things; ${APP} needs a folder of its own."
  folder_ok:

  !insertmacro WaitUntilClosed
  StrCmp $R8 1 app_closed
    SetErrorLevel 3
    Abort "${APP} is still running."
  app_closed:

  ; A game computer's service (docs/game-computer.md) runs from this folder: it stops for the
  ; update, and starts again below where it starts with the login
  IfFileExists "$INSTDIR\psrpt-host.exe" 0 +3
    ExecWait '"$INSTDIR\psrpt-host.exe" stop'
    Sleep 500

  ; An older version goes first: what it had and the new one has not would otherwise stay
  IfFileExists "$INSTDIR\${EXE}" 0 +2
    RMDir /r "$INSTDIR"

  SetOutPath "$INSTDIR"
  File /r "${SOURCE}/*.*"
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  ; For this user only, like everything else here
  SetShellVarContext current
  CreateShortcut "$SMPROGRAMS\${APP}.lnk" "$INSTDIR\${EXE}"
  ; The entry under the old name, from an install before 0.9.0
  Delete "$SMPROGRAMS\${OLD}.lnk"

  ; The list of installed apps (Settings → Apps)
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "${APP}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "Publisher" "GamerNova.net"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\${EXE}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegStr HKCU "${UNINSTALL_KEY}" "URLInfoAbout" "https://github.com/Crypto90/ControlTogether"
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  IntFmt $0 "0x%08X" $0
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "EstimatedSize" "$0"

  ; The game computer's service again, if it starts with the login (controltogether-host install;
  ; its file keeps the name psrpt-host.exe of before 0.9.0)
  ReadRegStr $0 HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "${OLD} game computer"
  StrCmp $0 "" +2
    Exec '"$INSTDIR\psrpt-host.exe" run'
SectionEnd

Section "Controllers for friends (Windows asks once)" SecPads
  IfSilent pads_done
  Call DriverMissing
  StrCmp $R7 1 0 pads_done
  FindFirst $R0 $R1 "$INSTDIR\drivers\ViGEmBus_*.exe"
  StrCmp $R1 "" pads_close
  DetailPrint "Setting up the controllers for friends (Windows asks for permission)..."
  ; Its own setup without its windows, and without restarting by itself (as VirtualPads::SetUp)
  ExecShellWait "runas" "$INSTDIR\drivers\$R1" "/exenoui /qn /norestart" SW_HIDE
  Call DriverMissing
  StrCmp $R7 1 0 pads_set
    DetailPrint "The controllers are not set up. The Host page offers it again when you share this computer."
    Goto pads_close
  pads_set:
    DetailPrint "The controllers for friends are set up."
  pads_close:
  FindClose $R0
  pads_done:
SectionEnd

; The page with the controllers only while the driver is missing
Function ComponentsPre
  Call DriverMissing
  StrCmp $R7 1 pre_show
    !insertmacro UnselectSection ${SecPads}
    Abort
  pre_show:
FunctionEnd

; ---------------------------------------------------------------- removing

Section "Uninstall"
  !insertmacro WaitUntilClosed
  StrCmp $R8 1 un_closed
    SetErrorLevel 3
    Abort "${APP} is still running."
  un_closed:

  SetShellVarContext current
  Delete "$SMPROGRAMS\${APP}.lnk"
  Delete "$SMPROGRAMS\${OLD}.lnk"
  DeleteRegKey HKCU "${UNINSTALL_KEY}"
  ; Starting with the computer (Settings, General) ends with the app
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "${OLD}"
  ; So does a game computer's service (controltogether-host install); its paired apps stay in %APPDATA%
  IfFileExists "$INSTDIR\psrpt-host.exe" 0 +3
    ExecWait '"$INSTDIR\psrpt-host.exe" stop'
    Sleep 500
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "${OLD} game computer"

  ; The app's folder, and only if the app is in it. Settings, invites and logs are not in
  ; here and stay: installing again finds them.
  IfFileExists "$INSTDIR\${EXE}" 0 +2
    RMDir /r "$INSTDIR"
SectionEnd
