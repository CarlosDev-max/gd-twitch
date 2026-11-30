; Asistente de instalación de GD Twitch (NSIS).
; Se compila con:
;   makensis -INPUTCHARSET UTF8 -DVERSION=0.2.0 -DMOD_FILE=<.geode> -DAPP_DIR=<carpeta de la app> -DOUTFILE=<salida.exe> installer/gd-twitch.nsi
; Modo silencioso (para pruebas):  setup.exe /S [/NOAPP] [/GAME="C:\...\Geometry Dash"] [/D=C:\destino]

Unicode True
!include "MUI2.nsh"
!include "FileFunc.nsh"
!include "WordFunc.nsh"
!include "LogicLib.nsh"
!include "Sections.nsh"

!ifndef VERSION | MOD_FILE | APP_DIR | OUTFILE
  !error "Faltan -DVERSION, -DMOD_FILE, -DAPP_DIR u -DOUTFILE"
!endif

!define NAME "GD Twitch"
!define MOD_NAME "carlos.gd-twitch.geode"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\GDTwitch"
!define OWN_KEY "Software\GDTwitch"

Name "${NAME}"
OutFile "${OUTFILE}"
InstallDir "$LOCALAPPDATA\Programs\GDTwitch"
RequestExecutionLevel user   ; no pide permisos de administrador
SetCompressor /SOLID lzma

Var GameDir

!define MUI_ABORTWARNING
!define MUI_ICON "icono.ico"
!define MUI_UNICON "icono.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "lateral.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "lateral.bmp"
BrandingText "GD Twitch ${VERSION}"
!define MUI_WELCOMEPAGE_TEXT "Este asistente instala el mod GD Twitch en Geometry Dash y, si querés, la app opcional.$\r$\n$\r$\nAntes de seguir, cerrá Geometry Dash. Geode ya tiene que estar instalado."
!insertmacro MUI_PAGE_WELCOME
; makensis trabaja desde la carpeta de este archivo
!insertmacro MUI_PAGE_LICENSE "../LICENSE"
!insertmacro MUI_PAGE_COMPONENTS

!define MUI_PAGE_HEADER_TEXT "Carpeta de Geometry Dash"
!define MUI_PAGE_HEADER_SUBTEXT "Donde está GeometryDash.exe"
!define MUI_DIRECTORYPAGE_TEXT_TOP "Si la carpeta no es la correcta, tocá Examinar. En Steam: clic derecho en el juego, Administrar, Ver archivos locales."
!define MUI_DIRECTORYPAGE_TEXT_DESTINATION "Carpeta del juego"
!define MUI_DIRECTORYPAGE_VARIABLE $GameDir
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE LeaveGamePage
!insertmacro MUI_PAGE_DIRECTORY

!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_TEXT "Listo. Abrí el juego, tocá el botón violeta del chat en el menú principal y poné tu canal.$\r$\n$\r$\nSi instalaste la app, seguí los pasos que muestra al abrirse."
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_TEXT "Abrir la app de GD Twitch"
!define MUI_FINISHPAGE_RUN_FUNCTION RunApp
!define MUI_PAGE_CUSTOMFUNCTION_SHOW ShowFinish
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "SpanishInternational"

VIProductVersion "${VERSION}.0"
VIAddVersionKey /LANG=${LANG_SPANISHINTERNATIONAL} "ProductName" "${NAME}"
VIAddVersionKey /LANG=${LANG_SPANISHINTERNATIONAL} "FileDescription" "Instalador de ${NAME}"
VIAddVersionKey /LANG=${LANG_SPANISHINTERNATIONAL} "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=${LANG_SPANISHINTERNATIONAL} "ProductVersion" "${VERSION}"
VIAddVersionKey /LANG=${LANG_SPANISHINTERNATIONAL} "LegalCopyright" "MIT"

Section "Mod para Geometry Dash" SecMod
  SectionIn RO
  ; en modo silencioso no hubo página que validara la carpeta
  Call CheckGame
  Pop $0
  ${If} $0 != ""
    DetailPrint "$0"
    SetErrorLevel 2
    Abort "$0"
  ${EndIf}
  CreateDirectory "$GameDir\geode\mods"
  SetOutPath "$GameDir\geode\mods"
  ClearErrors
  File "/oname=${MOD_NAME}" "${MOD_FILE}"
  ${If} ${Errors}
    SetErrorLevel 3
    Abort "No se pudo copiar el mod. Cerrá el juego y probá de nuevo."
  ${EndIf}

  CreateDirectory "$INSTDIR"
  SetOutPath "$INSTDIR"
  WriteUninstaller "$INSTDIR\desinstalar.exe"
  WriteRegStr HKCU "${OWN_KEY}" "GameDir" "$GameDir"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "${NAME}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "Publisher" "Carlos"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\desinstalar.exe"'
  WriteRegStr HKCU "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\desinstalar.exe" /S'
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
SectionEnd

Section "App opcional" SecApp
  Push "GDTwitch.exe"
  Call IsRunning
  Pop $0
  ${If} $0 == 1
    SetErrorLevel 4
    Abort "Cerrá la app de GD Twitch y volvé a ejecutar el instalador."
  ${EndIf}
  ; solo se borra una carpeta "app" que sea nuestra (versión anterior)
  ${If} ${FileExists} "$INSTDIR\app\GDTwitch.exe"
    RMDir /r "$INSTDIR\app"
  ${EndIf}
  SetOutPath "$INSTDIR\app"
  File /r "${APP_DIR}/*.*"
  CreateDirectory "$SMPROGRAMS\${NAME}"
  CreateShortcut "$SMPROGRAMS\${NAME}\${NAME}.lnk" "$INSTDIR\app\GDTwitch.exe"
SectionEnd

Section /o "Acceso directo" SecDesktop
  ${If} ${SectionIsSelected} ${SecApp}
    CreateShortcut "$DESKTOP\${NAME}.lnk" "$INSTDIR\app\GDTwitch.exe"
  ${EndIf}
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecMod} "Chat en el juego, efectos y level requests. Funciona solo."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecApp} "Para responder en el chat y recibir canjes sin texto con tu cuenta de Twitch."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "Pone un acceso a la app en el escritorio."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Function .onInit
  ${GetParameters} $R0
  ClearErrors
  ${GetOptions} $R0 "/NOAPP" $R1
  ${IfNot} ${Errors}
    !insertmacro UnselectSection ${SecApp}
  ${EndIf}
  ClearErrors
  ${GetOptions} $R0 "/GAME=" $GameDir
  ${If} ${Errors}
  ${OrIf} $GameDir == ""
    ReadRegStr $GameDir HKCU "${OWN_KEY}" "GameDir"
    ${IfNot} ${FileExists} "$GameDir\GeometryDash.exe"
      Call FindGame
    ${EndIf}
  ${EndIf}
FunctionEnd

; Busca el juego en las bibliotecas de Steam
Function FindGame
  StrCpy $GameDir "$PROGRAMFILES32\Steam\steamapps\common\Geometry Dash"
  ReadRegStr $0 HKCU "Software\Valve\Steam" "SteamPath"
  ${If} $0 == ""
    Return
  ${EndIf}
  ${WordReplace} "$0" "/" "\" "+" $0
  ${If} ${FileExists} "$0\steamapps\common\Geometry Dash\GeometryDash.exe"
    StrCpy $GameDir "$0\steamapps\common\Geometry Dash"
    Return
  ${EndIf}
  ClearErrors
  FileOpen $1 "$0\steamapps\libraryfolders.vdf" r
  ${If} ${Errors}
    Return
  ${EndIf}
  ${Do}
    ClearErrors
    FileRead $1 $2
    ${If} ${Errors}
      ${ExitDo}
    ${EndIf}
    ; la línea es:  "path"  "D:\\Biblioteca"
    ${WordFind} "$2" '"' "+2" $3
    ${If} $3 == "path"
      ${WordFind} "$2" '"' "+4" $4
      ${WordReplace} "$4" "\\" "\" "+" $4
      ${If} ${FileExists} "$4\steamapps\common\Geometry Dash\GeometryDash.exe"
        StrCpy $GameDir "$4\steamapps\common\Geometry Dash"
        ${ExitDo}
      ${EndIf}
    ${EndIf}
  ${Loop}
  FileClose $1
FunctionEnd

; Recibe el nombre de un .exe y devuelve 1 si está abierto
Function IsRunning
  Exch $0
  Push $1
  Push $2
  nsExec::ExecToStack '"$SYSDIR\cmd.exe" /c ""$SYSDIR\tasklist.exe" /NH /FI "IMAGENAME eq $0" | "$SYSDIR\find.exe" /I "$0""'
  Pop $1   ; find devuelve 0 solo si encontró el proceso
  Pop $2
  ${If} $1 == "0"
    StrCpy $0 1
  ${Else}
    StrCpy $0 0
  ${EndIf}
  Pop $2
  Pop $1
  Exch $0
FunctionEnd

; Deja en la pila un mensaje de error, o vacío si la carpeta sirve
Function CheckGame
  ${IfNot} ${FileExists} "$GameDir\GeometryDash.exe"
    Push "En esa carpeta no está GeometryDash.exe."
    Return
  ${EndIf}
  ${IfNot} ${FileExists} "$GameDir\Geode.dll"
    Push "Geode no está instalado en esa carpeta. Instalalo desde https://geode-sdk.org y probá de nuevo."
    Return
  ${EndIf}
  Push "GeometryDash.exe"
  Call IsRunning
  Pop $0
  ${If} $0 == 1
    Push "Cerrá Geometry Dash antes de instalar."
    Return
  ${EndIf}
  Push ""
FunctionEnd

Function LeaveGamePage
  Call CheckGame
  Pop $0
  ${If} $0 != ""
    MessageBox MB_OK|MB_ICONEXCLAMATION "$0"
    Abort
  ${EndIf}
FunctionEnd

Function ShowFinish
  ${IfNot} ${SectionIsSelected} ${SecApp}
    ShowWindow $mui.FinishPage.Run ${SW_HIDE}
    ${NSD_Uncheck} $mui.FinishPage.Run
  ${EndIf}
FunctionEnd

Function RunApp
  Exec '"$INSTDIR\app\GDTwitch.exe"'
FunctionEnd

Section "Uninstall"
  ReadRegStr $GameDir HKCU "${OWN_KEY}" "GameDir"
  ${If} $GameDir != ""
    ClearErrors
    Delete "$GameDir\geode\mods\${MOD_NAME}"
    ${If} ${Errors}
      SetErrorLevel 3
      Abort "No se pudo borrar el mod. Cerrá el juego y probá de nuevo."
    ${EndIf}
  ${EndIf}
  ${If} ${FileExists} "$INSTDIR\app\GDTwitch.exe"
    ClearErrors
    Delete "$INSTDIR\app\GDTwitch.exe"
    ${If} ${Errors}
      SetErrorLevel 4
      Abort "Cerrá la app de GD Twitch y probá de nuevo."
    ${EndIf}
    RMDir /r "$INSTDIR\app"
  ${EndIf}
  Delete "$SMPROGRAMS\${NAME}\${NAME}.lnk"
  RMDir "$SMPROGRAMS\${NAME}"
  Delete "$DESKTOP\${NAME}.lnk"
  ; lo anota la app si se activa "abrir al iniciar Windows"
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "GDTwitch"
  MessageBox MB_YESNO|MB_DEFBUTTON2 "¿Borrar también los ajustes y la sesión guardada de la app?" /SD IDNO IDNO keep
    RMDir /r "$APPDATA\GD Twitch"
  keep:
  Delete "$INSTDIR\desinstalar.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKCU "${UNINSTALL_KEY}"
  DeleteRegKey HKCU "${OWN_KEY}"
SectionEnd
