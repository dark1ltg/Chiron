import QtQuick 2.15

Item {
    id: root

    property bool optionsOpen: false
    property bool launchAnimating: false
    property bool cancelPressedInOptions: false

    signal closeOptionsRequested()
    signal toggleOptionsRequested()
    signal cycleSortRequested()
    signal cycleCollectionRequested(int step)
    signal optionMoveRequested(int step)
    signal optionAdjustRequested(int step)
    signal selectionMoveRequested(int dx, int dy)
    property bool downHeld: false
    property bool downUsed: false
    property bool leftTriggerHeld: false
    property bool rightTriggerHeld: false
    readonly property bool mangoHeld: leftTriggerHeld && rightTriggerHeld

    signal launchRequested()

    function resetHeldKeys() {
        downHeld = false
        downUsed = false
        leftTriggerHeld = false
        rightTriggerHeld = false
    }
    onActiveFocusChanged: { if (!activeFocus) resetHeldKeys() }


    Keys.onPressed: {
        if (!optionsOpen && (api.keys.isPageUp(event) || api.keys.isPageDown(event))) {
            event.accepted = true
            if (api.keys.isPageUp(event)) leftTriggerHeld = true
            if (api.keys.isPageDown(event)) rightTriggerHeld = true
            return
        }

        if (launchAnimating) {
            event.accepted = true
            return
        }

        if (optionsOpen && api.keys.isCancel(event)) {
            event.accepted = true
            closeOptionsRequested()
            return
        }

        if (event.key === Qt.Key_Y || api.keys.isFilters(event)) {
            event.accepted = true
            toggleOptionsRequested()
            return
        }

        if (event.key === Qt.Key_X || api.keys.isDetails(event)) {
            event.accepted = true
            cycleSortRequested()
            return
        }

        if (!optionsOpen && api.keys.isPrevPage(event)) {
            event.accepted = true
            cycleCollectionRequested(-1)
            return
        }

        if (!optionsOpen && api.keys.isNextPage(event)) {
            event.accepted = true
            cycleCollectionRequested(1)
            return
        }

        if (optionsOpen) {
            if (event.key === Qt.Key_Up) {
                event.accepted = true
                optionMoveRequested(-1)
                return
            }
            if (event.key === Qt.Key_Down) {
                event.accepted = true
                optionMoveRequested(1)
                return
            }
            if (event.key === Qt.Key_Left) {
                event.accepted = true
                optionAdjustRequested(-1)
                return
            }
            if (event.key === Qt.Key_Right) {
                event.accepted = true
                optionAdjustRequested(1)
                return
            }
            return
        }

        if (event.key === Qt.Key_Left) {
            event.accepted = true
            selectionMoveRequested(-1, 0)
            return
        }
        if (event.key === Qt.Key_Right) {
            event.accepted = true
            selectionMoveRequested(1, 0)
            return
        }
        if (event.key === Qt.Key_Up) {
            event.accepted = true
            selectionMoveRequested(0, -1)
            return
        }
        if (event.key === Qt.Key_Down) {
            event.accepted = true
            selectionMoveRequested(0, 1)
            return
        }
    }

    Keys.onReleased: {
        if (api.keys.isPageUp(event) || api.keys.isPageDown(event)) {
            if (event.isAutoRepeat) { event.accepted = true; return }
            if (api.keys.isPageUp(event)) leftTriggerHeld = false
            if (api.keys.isPageDown(event)) rightTriggerHeld = false
            event.accepted = true
            return
        }

        if (api.keys.isAccept(event) || event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Select) {
            event.accepted = true
            if (launchAnimating || optionsOpen)
                return

            if (event.isAutoRepeat) return
            if (downHeld) downUsed = true
            launchRequested()
            return
        }

        if (launchAnimating) {
            event.accepted = true
            return
        }

        if (optionsOpen && api.keys.isCancel(event)) {
            event.accepted = true
        }
    }
}
