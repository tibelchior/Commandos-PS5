# Which of the two games a step is about: GAME=bel (Behind Enemy Lines, the default) or btcod (Beyond the
# Call of Duty). Sourced after pins.env by build.sh, the container steps and package-release.sh.
GAME=${GAME:-bel}
case $GAME in
    bel)   TITLE_ID=PPSA94100 TITLE_NAME='Commandos: Behind Enemy Lines'
           EXE=comandos.exe RUN_EXE=Comandos.exe ARCHIVE=WARGAME.DIR EXE_SHA=349fab97
           SUFFIX= RELEASE=Commandos-PS5 ;;               # SUFFIX keeps the two builds' folders apart
    btcod) TITLE_ID=PPSA94101 TITLE_NAME='Commandos: Beyond the Call of Duty'
           EXE=coman_mp.exe RUN_EXE=coman_mp.exe ARCHIVE=WAR_MP.DIR EXE_SHA=513df4d9
           SUFFIX=-btcod RELEASE=Commandos-BCD-PS5 ;;
    *) echo "error: GAME is bel or btcod, not '$GAME'" >&2; exit 1 ;;
esac
