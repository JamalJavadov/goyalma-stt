Unicode true
ManifestDPIAware true
RequestExecutionLevel user
SetCompressor zlib
CRCCheck force
Name "GöyAlma Speech to Text"
Caption "GöyAlma Speech to Text 1.4.0"
BrandingText "GöyAlma  ·  itsgoyalma.com"
OutFile "..\build\GoyAlma-Speech-to-Text-1.4.0-Windows-Setup.exe"
InstallDir "$LOCALAPPDATA\Programs\GoyAlma Speech to Text"
VIProductVersion "1.4.0.0"
VIAddVersionKey /LANG=1068 "ProductName" "GöyAlma Speech to Text"
VIAddVersionKey /LANG=1068 "CompanyName" "GöyAlma"
VIAddVersionKey /LANG=1068 "FileDescription" "GöyAlma Speech to Text quraşdırıcısı"
VIAddVersionKey /LANG=1068 "FileVersion" "1.4.0"
VIAddVersionKey /LANG=1068 "LegalCopyright" "© 2026 GöyAlma"
!include "MUI2.nsh"
!include "x64.nsh"
!define MUI_ICON "icon.ico"
!define MUI_UNICON "icon.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "setup.bmp"
!define MUI_WELCOMEPAGE_TITLE "GöyAlma Speech to Text"
!define MUI_WELCOMEPAGE_TEXT "Azərbaycan dilində danış, mətnə çevir.$\r$\n$\r$\nSəs bu kompüterdə emal olunur. Dil modeli quraşdırıcıya daxildir.$\r$\n$\r$\nWindows 10 və ya 11, x64, AVX2, ən azı 8 GB RAM və 2 GB boş disk sahəsi tövsiyə olunur.$\r$\n$\r$\nProqram açıqdırsa, əvvəlcə saatın yanındakı ikonun menyusundan bağla."
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_TITLE "GöyAlma hazırdır"
!define MUI_FINISHPAGE_TEXT "Kursoru mətn sahəsinə qoy, Alt + Space bas və danış. Bitirmək üçün Space bas. Mətn avtomatik yazılmasa, Ctrl + V ilə yapışdır.$\r$\n$\r$\nSaatın yanındakı göy alma ikonuna klik də yazını başladır. İkon görünmürsə, gizli ikonlar menyusuna bax."
!define MUI_FINISHPAGE_RUN "$INSTDIR\GoyAlmaSTT.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Proqramı indi aç"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGEEX "..\build\lang" "Azerbaijani"
!define ENTRY "Software\Microsoft\Windows\CurrentVersion\Uninstall\GoyAlmaSTT"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "64 bitlik Windows tələb olunur." /SD IDOK
    Abort
  ${EndIf}
  System::Call 'kernel32::IsProcessorFeaturePresent(i 40)i.r0'
  ${If} $0 == 0
    MessageBox MB_ICONSTOP "AVX2 dəstəkli prosessor və Windows 10 2004 və ya daha yeni versiya tələb olunur." /SD IDOK
    Abort
  ${EndIf}
FunctionEnd

Section
  SetShellVarContext current
  SetOutPath "$INSTDIR"
  File "..\build\win\app\GoyAlmaSTT.exe"
  File "..\LICENSE"
  File "..\Apache-2.0.txt"
  File "..\Whisper-LICENSE"
  File "..\README.md"
  File "Localization-LICENSE"
  File /oname=whisper.cpp-LICENSE "..\build\engine\LICENSE"
  SetCompress off
  File "..\build\model.bin"
  SetCompress auto
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\GöyAlma Speech to Text.lnk" "$INSTDIR\GoyAlmaSTT.exe"
  CreateShortcut "$DESKTOP\GöyAlma Speech to Text.lnk" "$INSTDIR\GoyAlmaSTT.exe"
  WriteRegStr HKCU "${ENTRY}" "DisplayName" "GöyAlma Speech to Text"
  WriteRegStr HKCU "${ENTRY}" "DisplayVersion" "1.4.0"
  WriteRegStr HKCU "${ENTRY}" "Publisher" "GöyAlma"
  WriteRegStr HKCU "${ENTRY}" "DisplayIcon" "$INSTDIR\GoyAlmaSTT.exe"
  WriteRegStr HKCU "${ENTRY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "${ENTRY}" "NoModify" 1
  WriteRegDWORD HKCU "${ENTRY}" "NoRepair" 1
SectionEnd

Section "Uninstall"
  SetShellVarContext current
  Delete "$INSTDIR\GoyAlmaSTT.exe"
  Delete "$INSTDIR\model.bin"
  Delete "$INSTDIR\LICENSE"
  Delete "$INSTDIR\Apache-2.0.txt"
  Delete "$INSTDIR\Whisper-LICENSE"
  Delete "$INSTDIR\whisper.cpp-LICENSE"
  Delete "$INSTDIR\Localization-LICENSE"
  Delete "$INSTDIR\README.md"
  Delete "$SMPROGRAMS\GöyAlma Speech to Text.lnk"
  Delete "$DESKTOP\GöyAlma Speech to Text.lnk"
  DeleteRegKey HKCU "${ENTRY}"
  DeleteRegKey HKCU "Software\GoyAlmaSTT"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
SectionEnd
