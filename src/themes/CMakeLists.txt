# Builtin default theme stays in themes.qrc (Qt resource).
# Extra gallery themes are installed as filesystem data and discovered via
# <prefix>/share/chiron/themes (including inside the AppImage squashfs).
# They are also mirrored into the build tree so `cmake --build` runs without
# install still find them by walking up to build/share/chiron.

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

set(CHIRON_BUILD_THEMES_ROOT "${CMAKE_BINARY_DIR}/share/chiron/themes")

foreach(theme IN LISTS CHIRON_BUNDLED_FILESYSTEM_THEMES)
    set(theme_src "${CMAKE_CURRENT_SOURCE_DIR}/${theme}")
    if(NOT EXISTS "${theme_src}/theme.cfg" OR NOT EXISTS "${theme_src}/theme.qml")
        message(FATAL_ERROR "Bundled theme missing theme.cfg/theme.qml: ${theme}")
    endif()

    # Uninstalled / developer runs
    file(COPY "${theme_src}/"
        DESTINATION "${CHIRON_BUILD_THEMES_ROOT}/${theme}"
        PATTERN ".git" EXCLUDE
        PATTERN ".github" EXCLUDE
        PATTERN ".gitignore" EXCLUDE
        PATTERN ".gitattributes" EXCLUDE
        PATTERN ".DS_Store" EXCLUDE
        PATTERN "tools" EXCLUDE
    )

    # cmake --install / AppImage AppDir
    install(
        DIRECTORY "${theme_src}/"
        DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/chiron/themes/${theme}"
        PATTERN ".git" EXCLUDE
        PATTERN ".github" EXCLUDE
        PATTERN ".gitignore" EXCLUDE
        PATTERN ".gitattributes" EXCLUDE
        PATTERN ".DS_Store" EXCLUDE
        PATTERN "tools" EXCLUDE
    )
endforeach()

install(
    FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/README.md"
        "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
    DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/chiron/themes"
)
