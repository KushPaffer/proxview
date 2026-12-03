import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Connecting to Proxmox in three steps: the certificate, the read-only API
// token, and optionally the SSH key for temperatures, graphics, and services.
Item {
    id: page
    signal close()

    Material.roundedScale: theme.radius

    property string fingerprint: backend.fingerprint
    property bool fingerprintConfirmed: backend.fingerprint !== ""
    property string error: ""

    Connections {
        target: backend
        function onProbeChanged() {
            if (backend.probedFingerprint === "")
                return
            page.fingerprint = backend.probedFingerprint
            page.fingerprintConfirmed = backend.probedFingerprint === backend.fingerprint
        }
    }

    function save() {
        if (!page.fingerprintConfirmed) {
            page.error = qsTr("Confirm the certificate first.")
            return
        }
        page.error = backend.save(hostField.text, parseInt(portField.text) || 8006, tokenField.text,
                                  secretField.text, page.fingerprint, sshSwitch.checked)
        if (page.error === "") {
            secretField.text = ""
            page.close()
        }
    }

    component Step: Text {
        color: "#f2f2f2"
        font.pixelSize: 15
        font.weight: Font.DemiBold
        Layout.topMargin: 10
    }
    component Hint: Text {
        color: "#8a8a93"
        font.pixelSize: 12
        wrapMode: Text.WordWrap
        textFormat: Text.StyledText
        linkColor: theme.accent
        Layout.fillWidth: true
        onLinkActivated: link => Qt.openUrlExternally(link)
    }

    ScrollView {
        id: scroll
        anchors.fill: parent
        contentWidth: availableWidth

        ColumnLayout {
            width: Math.min(720, scroll.availableWidth - 48)
            x: (scroll.availableWidth - width) / 2
            spacing: 10

            Text {
                text: backend.configured ? qsTr("Connection") : qsTr("Connect your Proxmox server")
                color: "#f2f2f2"
                font.pixelSize: 22
                font.weight: Font.DemiBold
                Layout.topMargin: 24
            }
            Hint {
                text: qsTr("ProxView only reads. The token gets the PVEAuditor role, which can't start, stop, or change anything, and the SSH key can run exactly one read-only script.")
            }

            Step { text: qsTr("1 · Server and certificate") }
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                TextField {
                    id: hostField
                    Layout.fillWidth: true
                    placeholderText: qsTr("Address, e.g. 192.168.1.10")
                    text: backend.host
                    onTextChanged: page.fingerprintConfirmed = page.fingerprint !== "" && text === backend.host && page.fingerprint === backend.fingerprint
                }
                TextField {
                    id: portField
                    Layout.preferredWidth: 90
                    placeholderText: qsTr("Port")
                    text: String(backend.port)
                    validator: IntValidator { bottom: 1; top: 65535 }
                }
                Button {
                    text: qsTr("Fetch certificate")
                    enabled: hostField.text !== "" && !backend.probing
                    onClicked: backend.probe(hostField.text, parseInt(portField.text) || 8006)
                }
            }
            Hint {
                visible: backend.probeError !== ""
                color: "#ff6b6b"
                text: qsTr("No connection: %1").arg(backend.probeError)
            }
            Rectangle {
                visible: page.fingerprint !== ""
                Layout.fillWidth: true
                implicitHeight: fpColumn.implicitHeight + 24
                color: "#1c1c22"
                radius: Math.min(6, theme.radius)
                ColumnLayout {
                    id: fpColumn
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 12 }
                    spacing: 6
                    Text {
                        text: qsTr("Certificate fingerprint (SHA-256)")
                        color: "#8a8a93"
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                    Text {
                        Layout.fillWidth: true
                        text: page.fingerprint
                        color: "#e6e6ea"
                        font.family: "monospace"
                        font.pixelSize: 12
                        wrapMode: Text.WrapAnywhere
                    }
                    CheckBox {
                        text: qsTr("It matches Proxmox: Node › System › Certificates")
                        checked: page.fingerprintConfirmed
                        onToggled: page.fingerprintConfirmed = checked
                        Layout.leftMargin: -8
                    }
                }
            }

            Step { text: qsTr("2 · Read-only API token") }
            Hint {
                text: qsTr("In the Proxmox web UI: <b>Datacenter › Permissions › API Tokens › Add</b>, user <b>root@pam</b>, token ID <b>proxview</b>, keep <b>Privilege Separation</b> on. Then <b>Datacenter › Permissions › Add › API Token Permission</b>: path <b>/</b>, token <b>root@pam!proxview</b>, role <b>PVEAuditor</b>.")
            }
            TextField {
                id: tokenField
                Layout.fillWidth: true
                placeholderText: qsTr("Token ID")
                text: backend.tokenId !== "" ? backend.tokenId : "root@pam!proxview"
            }
            TextField {
                id: secretField
                Layout.fillWidth: true
                placeholderText: backend.hasSecret ? qsTr("Secret (stored, leave empty to keep it)") : qsTr("Secret")
                echoMode: TextInput.Password
            }

            Step { text: qsTr("3 · Temperatures, graphics, and services (SSH)") }
            Hint {
                text: qsTr("The API doesn't report temperatures, graphics load, or services. For those, ProxView logs in as its own user <b>proxview</b>, which has no password and whose key can only run <b>/usr/local/bin/proxview-stats</b>.")
            }
            Switch {
                id: sshSwitch
                text: qsTr("Read sensors over SSH")
                checked: backend.sshEnabled
                Layout.leftMargin: -8
                onToggled: if (checked && backend.publicKey === "") page.error = backend.prepareKey()
            }
            ColumnLayout {
                visible: sshSwitch.checked && backend.serverScript !== ""
                Layout.fillWidth: true
                spacing: 8
                Hint {
                    text: qsTr("Paste this once into the Proxmox shell (<b>Node › Shell</b>, as root). It creates the user, the script, and the key's entry, nothing else.")
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 180
                    color: "#121216"
                    border.color: "#24242a"
                    radius: Math.min(6, theme.radius)
                    ScrollView {
                        anchors { fill: parent; margins: 8 }
                        TextArea {
                            readOnly: true
                            selectByMouse: true
                            text: backend.serverScript
                            font.family: "monospace"
                            font.pixelSize: 11
                            color: "#c8c8cf"
                            background: null
                        }
                    }
                }
                RowLayout {
                    spacing: 10
                    Button {
                        text: copied.running ? qsTr("Copied") : qsTr("Copy setup block")
                        highlighted: true
                        onClicked: { backend.copy(backend.serverScript); copied.restart() }
                        Timer { id: copied; interval: 2000 }
                    }
                    Button {
                        flat: true
                        text: qsTr("Forget the server's SSH host key")
                        onClicked: backend.forgetHostKey()
                    }
                }
            }

            Step { text: qsTr("Display") }
            Switch {
                text: qsTr("Show temperatures in °F")
                checked: backend.fahrenheit
                Layout.leftMargin: -8
                // Applies at once; it is not part of the connection and needs no Save.
                onToggled: {
                    page.error = backend.setFahrenheit(checked)
                    if (page.error !== "")
                        checked = Qt.binding(() => backend.fahrenheit)
                }
            }

            Text {
                visible: page.error !== ""
                text: page.error
                color: "#ff6b6b"
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                Layout.topMargin: 6
            }
            RowLayout {
                Layout.topMargin: 6
                Layout.bottomMargin: 30
                spacing: 10
                Item { Layout.fillWidth: true }
                Button {
                    visible: backend.configured
                    flat: true
                    text: qsTr("Cancel")
                    onClicked: page.close()
                }
                Button {
                    text: qsTr("Save and connect")
                    highlighted: true
                    onClicked: page.save()
                }
            }
        }
    }
}
