import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Dialogs

ScrollView {
    contentWidth: availableWidth
    ColumnLayout {
        width: parent.width
        spacing: 16

        Label { text: qsTr("Settings"); font.pixelSize: 26; font.bold: true }

        GroupBox {
            title: qsTr("Game data")
            Layout.fillWidth: true
            RowLayout {
                anchors.fill: parent
                Label {
                    text: backend.settings.gameFolder || qsTr("Not chosen")
                    elide: Text.ElideMiddle
                    Layout.fillWidth: true
                }
                Button { text: qsTr("Choose..."); onClicked: folderDialog.open() }
            }
            FolderDialog {
                id: folderDialog
                onAccepted: backend.setSetting("gameFolder", selectedFolder.toString())
            }
        }

        GroupBox {
            title: qsTr("Picture")
            Layout.fillWidth: true
            GridLayout {
                anchors.fill: parent
                columns: 2
                Label { text: qsTr("Frame rate cap") }
                ComboBox {
                    model: [qsTr("No cap"), "30", "60", "120", "144"]
                    readonly property var values: [0, 30, 60, 120, 144]
                    currentIndex: Math.max(0, values.indexOf(backend.settings.fpsCap))
                    onActivated: backend.setSetting("fpsCap", values[currentIndex])
                }
                Label { text: qsTr("Wait for the screen (vsync)") }
                Switch { checked: backend.settings.vsync; onToggled: backend.setSetting("vsync", checked) }
            }
        }

        GroupBox {
            title: qsTr("Sound")
            Layout.fillWidth: true
            GridLayout {
                anchors.fill: parent
                columns: 3
                Label { text: qsTr("Volume") }
                Slider {
                    id: volume
                    from: 0; to: 100; stepSize: 5
                    value: backend.settings.volume
                    Layout.fillWidth: true
                    onMoved: backend.setSetting("volume", value)
                }
                Label { text: Math.round(volume.value) + " %" }
                Label { text: qsTr("Mute") }
                Switch { checked: backend.settings.mute; onToggled: backend.setSetting("mute", checked) }
                Item {}
            }
        }

        GroupBox {
            title: qsTr("Logs")
            Layout.fillWidth: true
            RowLayout {
                anchors.fill: parent
                Label { text: qsTr("Sessions kept"); Layout.fillWidth: true }
                SpinBox {
                    from: 1; to: 200
                    value: backend.settings.sessionsKept
                    onValueModified: backend.setSetting("sessionsKept", value)
                }
            }
        }
        Label {
            text: qsTr("Settings apply the next time the game starts.")
            opacity: 0.6
        }
    }
}
