import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ColumnLayout {
    spacing: 14

    Label { text: qsTr("Profiles"); font.pixelSize: 26; font.bold: true }
    Label {
        text: qsTr("A profile is one account on one server, with its own save. Leave the server empty to play offline.")
        opacity: 0.7
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        TextField { id: name; placeholderText: qsTr("Name"); Layout.preferredWidth: 180 }
        TextField { id: server; placeholderText: qsTr("Server address (https://...)"); Layout.fillWidth: true }
        Button {
            text: qsTr("Add")
            enabled: name.text.length > 0 && !backend.busy
            onClicked: { backend.addProfile(name.text, server.text); name.text = ""; server.text = "" }
        }
    }

    // the sign-in in progress
    Pane {
        Layout.fillWidth: true
        visible: backend.signInCode.length > 0
        Material.background: "#2a2f3d"
        RowLayout {
            anchors.fill: parent
            spacing: 14
            ColumnLayout {
                Layout.fillWidth: true
                Label { text: qsTr("Confirm the sign-in in your browser with this code:"); wrapMode: Text.Wrap; Layout.fillWidth: true }
                Label { text: backend.signInCode; font.pixelSize: 28; font.bold: true; font.letterSpacing: 4; color: "#ffb26b" }
            }
            Button { text: qsTr("Open the page again"); onClicked: Qt.openUrlExternally(backend.signInUrl) }
            Button { text: qsTr("Cancel"); flat: true; onClicked: backend.cancelSignIn() }
        }
    }

    ListView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        spacing: 6
        model: backend.profiles
        delegate: Pane {
            required property var modelData
            width: ListView.view.width
            Material.background: modelData.name === backend.current ? "#263046" : "#1d2330"
            RowLayout {
                anchors.fill: parent
                spacing: 10
                ColumnLayout {
                    Layout.fillWidth: true
                    Label { text: modelData.name; font.bold: true; font.pixelSize: 16 }
                    Label {
                        text: modelData.server.length === 0 ? qsTr("Offline")
                              : modelData.server + (modelData.signedIn ? qsTr("  -  signed in") : qsTr("  -  not signed in"))
                        opacity: 0.7
                    }
                }
                Button { text: qsTr("Use"); flat: true; onClicked: backend.choose(modelData.name) }
                Button {
                    visible: modelData.server.length > 0
                    text: modelData.signedIn ? qsTr("Sign out") : qsTr("Sign in")
                    flat: true
                    enabled: !backend.busy
                    onClicked: modelData.signedIn ? backend.signOut(modelData.name) : backend.signIn(modelData.name)
                }
                Button {
                    text: qsTr("Remove")
                    flat: true
                    Material.foreground: "#ff8a80"
                    onClicked: confirm.open()
                    Dialog {
                        id: confirm
                        anchors.centerIn: Overlay.overlay
                        title: qsTr("Remove %1?").arg(modelData.name)
                        Label { text: qsTr("Its copy of the save on this PC goes with it. The server keeps its save.") }
                        standardButtons: Dialog.Ok | Dialog.Cancel
                        onAccepted: backend.removeProfile(modelData.name)
                    }
                }
            }
        }
    }
}
