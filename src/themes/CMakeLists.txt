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
set(CHIRON_THEME_STAMPS)

foreach(theme IN LISTS CHIRON_BUNDLED_FILESYSTEM_THEMES)
    set(theme_src "${CMAKE_CURRENT_SOURCE_DIR}/${theme}")
    if(NOT EXISTS "${theme_src}/theme.cfg" OR NOT EXISTS "${theme_src}/theme.qml")
        message(FATAL_ERROR "Bundled theme missing theme.cfg/theme.qml: ${theme}")
    endif()

    set(theme_dst "${CHIRON_BUILD_THEMES_ROOT}/${theme}")
    set(theme_stamp "${theme_dst}/.chiron-theme-stamp")

    # Rebuild-tree sync on every build when theme sources change (not configure-only).
    file(GLOB_RECURSE theme_source_files CONFIGURE_DEPENDS "${theme_src}/*")
    add_custom_command(
        OUTPUT "${theme_stamp}"
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${theme_dst}"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${theme_src}" "${theme_dst}"
        COMMAND "${CMAKE_COMMAND}" -E rm -rf
            "${theme_dst}/.git"
            "${theme_dst}/.github"
            "${theme_dst}/tools"
            "${theme_dst}/.gitignore"
            "${theme_dst}/.gitattributes"
            "${theme_dst}/.DS_Store"
        COMMAND "${CMAKE_COMMAND}" -E touch "${theme_stamp}"
        DEPENDS ${theme_source_files}
        COMMENT "Syncing bundled theme ${theme} into build tree"
        VERBATIM
    )
    list(APPEND CHIRON_THEME_STAMPS "${theme_stamp}")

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

add_custom_target(chiron_sync_bundled_themes ALL DEPENDS ${CHIRON_THEME_STAMPS})

install(
    FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/README.md"
        "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
    DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/chiron/themes"
)
