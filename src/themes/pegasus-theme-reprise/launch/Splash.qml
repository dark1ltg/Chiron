import QtQuick 2.15
import QtQuick.Window 2.15
import "../core"
import "../ui"

// Runs as its own process, launched from Pegasus's `game-start` script: it holds
// the screen from the moment Pegasus tears its window down until the game maps
// one, and again on the way back. It opens on plain ground, which is also what
// the theme's launch animation ends on, and fades the poster up from there.
Window {
    id: win

    // The watcher script finds the window by this title.
    title: "pegasus-launch-splash"
    visible: true
    visibility: Window.FullScreen
    color: Theme.ground

    // box, tile, logo, title — passed after `--`, so read from the tail.
    readonly property var argv: Qt.application.arguments
    function arg(i) {
        var at = argv.length - 4 + i;
        return at >= 0 && at < argv.length ? argv[at] : "";
    }
    function url(path) { return path === "" ? "" : "file://" + path; }
    function dirOf(path) {
        var cut = path.lastIndexOf("/");
        return cut > 0 ? path.substring(0, cut) : "";
    }

    // The hero is not passed in; it sits beside the art that is, and is tried
    // by extension in the order the watcher itself uses.
    readonly property string mediaDir: dirOf(arg(0)) || dirOf(arg(1)) || dirOf(arg(2))
    readonly property var heroExts: ["png", "jpg", "jpeg", "webp"]
    property int heroTry: 0
    readonly property bool heroExhausted: mediaDir === "" || heroTry >= heroExts.length
    // A miss on one extension must not start the fade on the box and then swap
    // it for the hero, so the box is held back until the search is over.
    readonly property bool settled: frame.ready && (frame.heroStatus === Image.Ready || heroExhausted)

    // The launcher script blocks until this line appears: the game process must
    // not start before the splash has actually painted, or the frontend's last
    // frame is torn down with nothing behind it.
    property bool announced: false
    onFrameSwapped: {
        if (!announced) {
            announced = true;
            console.log("SPLASH-READY");
        }
    }

    // The poster must still be plain ground while Pegasus tears its window
    // down behind this one and the compositor animates that, so decoded art
    // alone does not start the fade: the hold has to have run out as well.
    property bool held: false
    readonly property int holdMs: 600

    function maybeRise() {
        if (held && settled && !rise.running)
            rise.start();
    }
    onSettledChanged: maybeRise()

    Timer {
        interval: win.holdMs
        running: true
        onTriggered: {
            win.held = true;
            win.maybeRise();
        }
    }

    Binding {
        target: Theme
        property: "vscale"
        value: win.height / 1080
    }

    Item {
        id: content

        anchors.fill: parent

        LaunchFrame {
            id: frame

            anchors.fill: parent
            heroSource: win.heroExhausted ? "" : win.url(win.mediaDir + "/background." + win.heroExts[win.heroTry])
            boxSource: win.heroExhausted ? win.url(win.arg(0)) : ""
            logoSource: win.url(win.arg(2))
            title: win.arg(3)
            artOpacity: 0.0
            artScale: 1.03

            // Deferred: swapping the source from inside its own status change
            // is a binding loop.
            onHeroStatusChanged: {
                if (heroStatus === Image.Error && !win.heroExhausted)
                    Qt.callLater(function() { win.heroTry++; });
            }
        }

        CapsLabel {
            id: loading

            anchors.right: parent.right
            anchors.rightMargin: Theme.dp(Theme.edgeMargin)
            anchors.bottom: parent.bottom
            anchors.bottomMargin: frame.captionBottom + Theme.dp(6)
            text: "Loading"
            size: Theme.dp(20)
            opacity: 0.0

            SequentialAnimation on color {
                running: true
                loops: Animation.Infinite
                ColorAnimation { from: Theme.textMuted; to: Theme.textHint; duration: 900; easing.type: Easing.InOutSine }
                ColorAnimation { from: Theme.textHint; to: Theme.textMuted; duration: 900; easing.type: Easing.InOutSine }
            }
        }
    }

    SequentialAnimation {
        id: rise

        ParallelAnimation {
            NumberAnimation {
                target: frame
                property: "artOpacity"
                to: 1.0
                duration: 500
                easing.type: Easing.OutCubic
            }
            NumberAnimation {
                target: frame
                property: "artScale"
                to: 1.0
                duration: 500
                easing.type: Easing.OutCubic
            }
            SequentialAnimation {
                PauseAnimation { duration: 350 }
                NumberAnimation {
                    target: loading
                    property: "opacity"
                    to: 1.0
                    duration: Theme.durScene
                    easing.type: Easing.OutCubic
                }
            }
        }

        SequentialAnimation {
            loops: Animation.Infinite
            NumberAnimation { target: frame; property: "artScale"; from: 1.0; to: 1.015; duration: 3200; easing.type: Easing.InOutSine }
            NumberAnimation { target: frame; property: "artScale"; from: 1.015; to: 1.0; duration: 3200; easing.type: Easing.InOutSine }
        }
    }
}
