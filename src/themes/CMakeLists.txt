# Builtin default theme stays in themes.qrc (Qt resource).
# Extra gallery themes are installed as filesystem data and discovered via
# <prefix>/share/chiron/themes (including inside the AppImage squashfs).

include(GNUInstallDirs)

set(CHIRON_BUNDLED_FILESYSTEM_THEMES
    RetroidFlix
    clearOS
    EasyLaunch
    gameOS-fire-sKye
    Ludens-Pegasus
    PlayHub
    Vapour-Pegasus
    pegasus-theme-9999999-in-1-poly
    pegasus-theme-clean-covers
    pegasus-theme-flixnet
    pegasus-theme-refiOS
    pegasus-theme-reprise
)

foreach(theme IN LISTS CHIRON_BUNDLED_FILESYSTEM_THEMES)
    set(theme_src "${CMAKE_CURRENT_SOURCE_DIR}/${theme}")
    if(NOT EXISTS "${theme_src}/theme.cfg" OR NOT EXISTS "${theme_src}/theme.qml")
        message(FATAL_ERROR "Bundled theme missing theme.cfg/theme.qml: ${theme}")
    endif()
    install(
        DIRECTORY "${theme_src}/"
        DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/chiron/themes/${theme}"
        PATTERN ".git" EXCLUDE
        PATTERN ".github" EXCLUDE
        PATTERN ".gitignore" EXCLUDE
        PATTERN ".gitattributes" EXCLUDE
        PATTERN ".DS_Store" EXCLUDE
    )
endforeach()
