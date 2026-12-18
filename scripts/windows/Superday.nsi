Unicode true
RequestExecutionLevel user
Name "Superday"
Icon "..\..\assets\superday.ico"
UninstallIcon "..\..\assets\superday.ico"
OutFile "${OUTPUT}"
InstallDir "$LOCALAPPDATA\Programs\Superday"
SetCompressor zlib
!include "LogicLib.nsh"
!include "FileFunc.nsh"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Superday"
Page components
Page instfiles
UninstPage uninstConfirm
UninstPage instfiles

Function .onInit
    ${GetParameters} $0
    ${GetOptions} $0 "/CPUONLY" $1
    ${IfNot} ${Errors}
        SectionSetFlags 1 0
    ${EndIf}
FunctionEnd

Section "Superday with CPU transcription"
    SectionIn RO
    SetOutPath "$INSTDIR"
    File /r "${APP}\*"
    WriteUninstaller "$INSTDIR\Uninstall.exe"
    ${GetParameters} $0
    ${GetOptions} $0 "/PORTABLE" $1
    ${If} ${Errors}
        CreateShortcut "$SMPROGRAMS\Superday.lnk" "$INSTDIR\superday.exe"
        WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "Superday"
        WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\superday.exe,0"
        WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
        WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
    ${EndIf}
    Delete "$INSTDIR\superday-accelerator.exe"
    Delete "$INSTDIR\vulkan-1.dll"
SectionEnd

Section "Hardware acceleration for transcription (optional)"
    SetOutPath "$INSTDIR"
    File "${HELPER}"
    File "${LOADER}"
SectionEnd

Section "Uninstall"
    ReadRegStr $0 HKCU "${UNINSTALL_KEY}" "InstallLocation"
    ${If} $0 == $INSTDIR
        Delete "$SMPROGRAMS\Superday.lnk"
        DeleteRegKey HKCU "${UNINSTALL_KEY}"
    ${EndIf}
    !include "${MANIFEST}"
    Delete "$INSTDIR\superday-accelerator.exe"
    Delete "$INSTDIR\vulkan-1.dll"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
SectionEnd
