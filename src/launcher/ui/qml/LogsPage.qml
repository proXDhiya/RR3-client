import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ColumnLayout {
    spacing: 12
    property string session: ""
    property string file: "errors.log"

    Label { text: qsTr("Logs"); font.pixelSize: 26; font.bold: true }

    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 12

        ListView {
            id: list
            Layout.preferredWidth: 240
            Layout.fillHeight: true
            clip: true
            model: backend.sessions
            delegate: ItemDelegate {
                required property var modelData
                width: ListView.view.width
                text: modelData.name + (modelData.errors > 0 ? qsTr("  (%1 errors)").arg(modelData.errors) : "")
                highlighted: modelData.name === session
                onClicked: session = modelData.name
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            TabBar {
                Layout.fillWidth: true
                TabButton { text: qsTr("Errors"); onClicked: file = "errors.log" }
                TabButton { text: qsTr("Everything"); onClicked: file = "console.log" }
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                TextArea {
                    readOnly: true
                    wrapMode: TextEdit.NoWrap
                    font.family: "monospace"
                    font.pixelSize: 12
                    text: session ? backend.readLog(session, file) : qsTr("Choose a session.")
                }
            }
        }
    }
}
