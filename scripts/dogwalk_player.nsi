!ifndef OUTDIR
  !define OUTDIR "..\dist\DogWalkPlayer"
!endif
!ifndef INSTALLER
  !define INSTALLER "..\dist\DogWalkPlayer-setup.exe"
!endif

Name "DogWalk"
OutFile "${INSTALLER}"
InstallDir "$LOCALAPPDATA\Blunder\DogWalkPlayer"
RequestExecutionLevel user
SetCompressor /SOLID lzma

Page directory
Page instfiles

Section "Install"
  SetOutPath "$INSTDIR"
  File /r "${OUTDIR}\*.*"
  CreateShortCut "$DESKTOP\DogWalk.lnk" "$INSTDIR\engine_player.exe" "" "$INSTDIR\engine_player.exe" 0
SectionEnd
