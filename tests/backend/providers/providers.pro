TEMPLATE = subdirs

SUBDIRS += \
    pegasus \
    pegasus_media \
    emulationstation \
    favorites \
    gamedatacache \
    logiqx \
    playtime \

win32: SUBDIRS += \
    launchbox \
    playnite \
