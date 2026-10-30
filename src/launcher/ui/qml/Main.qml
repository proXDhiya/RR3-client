// The launcher: choose a profile and play, add servers and sign in, settings, the last sessions' logs.
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Dialogs

ApplicationWindow {
    id: root
    width: 980
    height: 620
    minimumWidth: 820
    minimumHeight: 520
    visible: true
    title: qsTr("RR3 Client")
    Material.theme: Material.Dark
    Material.accent: "#ff7a1a"
    Material.primary: "#1d2330"
    color: "#141821"

    property int page: 0

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // the side bar
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 210
            color: "#1b2030"
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 16
                spacing: 6
                Label {
                    text: qsTr("RR3 Client")
                    font.pixelSize: 22
                    font.bold: true
                    Layout.bottomMargin: 18
                }
                Repeater {
                    model: [qsTr("Play"), qsTr("Profiles"), qsTr("Settings"), qsTr("Logs")]
                    delegate: ItemDelegate {
                        required property int index
                        required property string modelData
                        Layout.fillWidth: true
                        text: modelData
                        highlighted: root.page === index
                        onClicked: {
                            root.page = index
                            if (index === 3) backend.refreshSessions()
                        }
                    }
                }
                Item { Layout.fillHeight: true }
                Label {
                    text: backend.gameVersion ? qsTr("Game %1").arg(backend.gameVersion) : qsTr("No game data")
                    opacity: 0.6
                    font.pixelSize: 12
                }
            }
        }

        // the pages
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 24
            spacing: 12

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: root.page

                PlayPage {}
                ProfilesPage {}
                SettingsPage {}
                LogsPage {}
            }

            // what the launcher has to say
            Label {
                Layout.fillWidth: true
                text: backend.status
                wrapMode: Text.Wrap
                visible: text.length > 0
                color: "#ffcf9e"
            }
        }
    }
}
