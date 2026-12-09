import QtQuick 2.15
import "../core"

Item {
    id: overlay

    property var game: null
    readonly property bool running: sequence.running
    readonly property int gameTakeoverSlackMs: 1500
    readonly property int holdMs: 450
    readonly property int dipMs: 300

    signal finished()

    function begin(targetGame) {
        if (sequence.running)
            return;
        game = targetGame;

        frame.heroSource = targetGame.assets.background;
        frame.boxSource = targetGame.assets.boxFront;
        frame.logoSource = targetGame.assets.logo;
        frame.title = targetGame.title;
        frame.opacity = 0.0;
        frame.artOpacity = 1.0;
        frame.artScale = 1.06;

        sequence.start();
    }

    function reset() {
        frame.opacity = 0.0;
        frame.heroSource = "";
        frame.boxSource = "";
        frame.logoSource = "";
        frame.title = "";
        game = null;
    }

    LaunchFrame {
        id: frame

        anchors.fill: parent
        opacity: 0.0
        visible: opacity > 0.001
    }

    SequentialAnimation {
        id: sequence

        // The page fades on the same curve underneath: one crossfade into the poster.
        ParallelAnimation {
            NumberAnimation {
                target: frame
                property: "opacity"
                to: 1.0
                duration: Theme.durLaunch
                easing.type: Easing.InOutQuad
            }
            NumberAnimation {
                target: frame
                property: "artScale"
                to: 1.0
                duration: Theme.durLaunch
                easing.type: Easing.OutCubic
            }
        }

        PauseAnimation { duration: overlay.holdMs }

        // Down to plain ground before the handover: whatever the compositor
        // animates between this window and the splash is then black on black.
        NumberAnimation {
            target: frame
            property: "artOpacity"
            to: 0.0
            duration: overlay.dipMs
            easing.type: Easing.InOutQuad
        }

        // launch() blocks the event loop in Pegasus's game-start scripts, so the
        // ground frame must be on screen before it runs.
        PauseAnimation { duration: 120 }

        ScriptAction {
            script: {
                // Armed first: a throw in launch() would otherwise strand the overlay.
                resetTimer.restart();
                if (overlay.game)
                    overlay.game.launch();
            }
        }
    }

    Timer {
        id: resetTimer
        interval: overlay.gameTakeoverSlackMs
        onTriggered: {
            overlay.reset();
            overlay.finished();
        }
    }
}
