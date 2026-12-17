import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Superday

PageFrame {
    id: page
    title: "Google"
    blurb: backend.profileId ? "Accounts for " + backend.profileName : "Calendar and Gmail"
    readonly property var service: backend.calendar
    readonly property bool available: !!backend.profileId && !backend.sessionOpen && !service.busy
    readonly property bool hasClient: service.accounts.some(a => !!a.email)
    signal createProfile()

    component Copy: Label {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: Theme.muted
        font.pixelSize: 13
    }
    component Heading: Copy {
        color: Theme.text
        font.pixelSize: Theme.fontSection
        font.weight: Font.DemiBold
    }
    component Action: AppButton {
        font.pixelSize: 13
        implicitHeight: 33
    }
    component Rule: Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }

    GlassCard {
        Layout.fillWidth: true
        visible: !backend.profileId
        title: "Choose a candidate profile"
        Copy { text: "Google accounts belong to a profile. You can create one with just a name." }
        Action {
            enabled: !backend.sessionOpen
            text: backend.profiles.length ? "Choose profile" : "Create profile"
            onClicked: {
                if (backend.profiles.length) backend.page = "profile"
                else page.createProfile()
            }
        }
    }

    GlassCard {
        Layout.fillWidth: true
        visible: !!backend.profileId
        RowLayout {
            Heading { text: "Linked accounts" }
            Action {
                visible: page.hasClient
                text: "Test users ↗"
                onClicked: Qt.openUrlExternally("https://console.cloud.google.com/auth/audience")
            }
            Action {
                visible: page.hasClient
                enabled: page.available
                text: "Add Google account"
                prominent: true
                onClicked: page.service.addAccount()
            }
        }
        Copy {
            text: page.hasClient
                ? "Calendar and Gmail use the active account. Adding an account makes it active."
                : "Choose a Google Desktop app client JSON, then sign in through your browser. Superday starts with read-only Calendar access."
        }
        Action {
            visible: !page.hasClient
            enabled: page.available
            text: "Select JSON and sign in"
            prominent: true
            onClicked: page.service.addAccount(true)
        }
        Repeater {
            model: page.service.accounts
            ColumnLayout {
                id: row
                required property var modelData
                Layout.fillWidth: true
                spacing: 9
                Rule {}
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Rectangle {
                        width: 7; height: 7; radius: 4
                        color: !row.modelData.email || row.modelData.reconnect ? Theme.warn
                             : row.modelData.active ? Theme.good : Theme.muted
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3
                        Heading { text: row.modelData.email || "Saved sign-in unavailable" }
                        Copy {
                            text: !row.modelData.email ? "Unlock the system keyring and reopen Superday."
                                : [row.modelData.active ? "Active" : "",
                                   row.modelData.reconnect ? "Reconnect required" : "",
                                   row.modelData.write ? "Calendar read + create" : "Calendar read-only",
                                   row.modelData.send ? "Gmail send" : "",
                                   row.modelData.stored ? "" : "Temporary"].filter(Boolean).join("   ·   ")
                            color: row.modelData.active && row.modelData.email && !row.modelData.reconnect ? Theme.good : Theme.muted
                        }
                    }
                    Action {
                        text: row.modelData.active ? "Reconnect" : "Use account"
                        prominent: row.modelData.active && row.modelData.reconnect
                        enabled: page.available && !!row.modelData.email
                        onClicked: {
                            if (row.modelData.active) page.service.signIn()
                            else page.service.useAccount(row.modelData.id)
                        }
                    }
                    Action {
                        text: "Disconnect"
                        quiet: true
                        enabled: page.available
                        onClicked: {
                            confirm.account = row.modelData
                            confirm.open()
                        }
                    }
                }
            }
        }
        Copy {
            visible: backend.sessionOpen || !!page.service.warning
            text: backend.sessionOpen ? "End the live session to change Google accounts." : page.service.warning
            color: Theme.warn
        }
        RowLayout {
            visible: !!page.service.status || page.service.canCancelLogin
            Copy { text: page.service.status; color: Theme.accent }
            Action {
                visible: page.service.canCancelLogin
                text: "Cancel sign-in"
                onClicked: page.service.cancel()
            }
        }
    }

    GlassCard {
        Layout.fillWidth: true
        visible: !!page.service.email
        title: "Active account permissions"
        RowLayout {
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Heading { text: "Calendar" }
                Copy {
                    text: page.service.canCreate
                        ? "Superday can read and create events on your primary calendar. Edits and deletions stay local."
                        : "Create private events from Superday. Google’s permission also allows changes and deletions on calendars you own."
                }
            }
            Action {
                visible: !page.service.canCreate
                text: "Enable event creation"
                enabled: page.available && !page.service.reconnect
                onClicked: page.service.signIn(true)
            }
        }
        Rule {}
        RowLayout {
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Heading { text: "Gmail" }
                Copy { text: "Send thank-you emails only after you review and approve each message. Superday cannot read your inbox." }
            }
            Action {
                visible: !page.service.canSend
                text: "Enable Gmail sending"
                enabled: page.available && !page.service.reconnect
                onClicked: page.service.signIn(page.service.canCreate, true)
            }
        }
    }

    GlassCard {
        Layout.fillWidth: true
        visible: !!backend.profileId
        RowLayout {
            Heading { text: "Google Cloud setup" }
            Action {
                visible: page.hasClient
                text: "Use another client JSON"
                enabled: page.available
                onClicked: page.service.addAccount(true)
            }
        }
        Copy {
            text: page.hasClient
                ? "Superday reuses your saved desktop client. If the project is in Testing, add each new address under Audience → Test users before signing in."
                : "Create a project, enable the Calendar API and download a Desktop app client JSON. For a project in Testing, add your address to Audience → Test users."
        }
        Copy { text: "Enable the Gmail API for optional sending. Superday saves sign-ins in your system keyring." }
        Flow {
            Layout.fillWidth: true
            spacing: 6
            Action { visible: !page.hasClient; text: "Create project ↗"; onClicked: Qt.openUrlExternally("https://console.cloud.google.com/projectcreate") }
            Action { visible: !page.hasClient; text: "Test users ↗"; onClicked: Qt.openUrlExternally("https://console.cloud.google.com/auth/audience") }
            Action { text: "Desktop clients ↗"; onClicked: Qt.openUrlExternally("https://console.cloud.google.com/auth/clients") }
            Action { text: "Calendar API ↗"; onClicked: Qt.openUrlExternally("https://console.cloud.google.com/apis/library/calendar-json.googleapis.com") }
            Action { text: "Gmail API ↗"; onClicked: Qt.openUrlExternally("https://console.cloud.google.com/apis/library/gmail.googleapis.com") }
        }
    }

    Dialog {
        id: confirm
        property var account: ({})
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        width: Math.min(545, parent.width - 48)
        padding: 22
        background: Rectangle { color: Theme.panel; radius: Theme.radius; border.color: Theme.line }
        contentItem: ColumnLayout {
            spacing: 14
            Heading { text: "Disconnect " + (confirm.account.email || "this saved account") + "?" }
            Copy {
                text: "Disconnecting locally removes this sign-in from the current profile. Interviews and other accounts stay on this device."
                    + (revoke.visible ? " Revoking also removes this app’s Google access for this account on other devices." : "")
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Action { text: "Cancel"; onClicked: confirm.close() }
                Action {
                    text: "Disconnect locally"
                    enabled: page.available
                    onClicked: { confirm.close(); page.service.removeAccount(confirm.account.id) }
                }
                Action {
                    id: revoke
                    visible: !!confirm.account.active && !!confirm.account.email
                    text: "Revoke and disconnect"
                    textColor: Theme.danger
                    enabled: page.available
                    onClicked: { confirm.close(); page.service.removeAccount(confirm.account.id, true) }
                }
            }
        }
    }
}
