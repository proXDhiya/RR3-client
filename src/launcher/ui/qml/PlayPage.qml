import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ColumnLayout {
    spacing: 16

    Label { text: qsTr("Play"); font.pixelSize: 26; font.bold: true }

    Pane {
        Layout.fillWidth: true
        Material.elevation: 2
        Material.background: "#1d2330"
        ColumnLayout {
            anchors.fill: parent
            spacing: 10
            Label { text: qsTr("Profile"); opacity: 0.7 }
            ComboBox {
                id: chooser
                Layout.fillWidth: true
                model: backend.profiles
                textRole: "name"
                currentIndex: {
                    for (let i = 0; i < backend.profiles.length; ++i)
                        if (backend.profiles[i].name === backend.current) return i
                    return -1
                }
                onActivated: backend.choose(backend.profiles[currentIndex].name)
                displayText: currentIndex < 0 ? qsTr("No profile yet: add one in Profiles") : currentText
            }
            Label {
                text: {
                    if (backend.current.length === 0) return qsTr("Choose a profile, or add one in Profiles.")
                    switch (backend.compatibility) {
                    case 1: return qsTr("Compatible: the server supports your game %1.").arg(backend.gameVersion)
                    case 2: return qsTr("Incompatible version: the server supports %1, your game is %2.")
                                .arg(backend.serverVersions.join(", ")).arg(backend.gameVersion)
                    case 3: return qsTr("Offline profile: the game plays without a server.")
                    default: return qsTr("Checking the server...")
                    }
                }
                color: backend.compatibility === 2 ? "#ff8a80" : (backend.compatibility === 1 ? "#a5d6a7" : "#d0d4dc")
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            Label {
                visible: backend.gameProblem.length > 0
                text: backend.gameProblem
                color: "#ff8a80"
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
        }
    }

    Item { Layout.fillHeight: true }

    Button {
        text: qsTr("Play")
        highlighted: true
        font.pixelSize: 20
        Layout.preferredWidth: 220
        Layout.preferredHeight: 60
        Layout.alignment: Qt.AlignRight
        enabled: !backend.busy && backend.compatibility !== 2 && backend.gameProblem.length === 0 && backend.current.length > 0
        onClicked: backend.play()
    }
}
