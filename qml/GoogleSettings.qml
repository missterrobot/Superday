import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Superday

PageFrame {
    id: page
    title: "Superday account"
    readonly property var account: backend.account
    readonly property bool signedIn: !!account.email
    readonly property bool needsDrive: signedIn && (account.reconnect || (!account.syncEnabled && !account.needsLegacyKey))
    readonly property bool free: !account.busy && !service.busy && !backend.sessionOpen
    property bool showBackups: false
    property bool showConnections: false
    readonly property var service: backend.calendar
    readonly property bool available: !!backend.profileId && free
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
    component Rule: GlassEdge { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }

    GlassCard {
        Layout.fillWidth: true
        RowLayout {
            Layout.fillWidth: true
            Glyph { visible: page.signedIn; name: "google"; implicitWidth: 24; implicitHeight: 24 }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Heading { text: page.signedIn ? page.account.email : "Sign in to Superday" }
                Copy {
                    visible: !page.signedIn || (page.needsDrive && !page.account.waitingForGoogle && !page.account.syncStatus)
                    text: page.signedIn ? "Confirm this account once in your browser to start automatic sync."
                        : "Sync with Google Drive and read your primary calendar. If your cloud workspace is empty, Superday copies your local work on first sign-in."
                }
                Copy {
                    visible: page.signedIn && !!page.account.syncStatus
                    text: page.account.syncStatus
                    color: page.account.syncProblem ? Theme.warn : page.account.busy ? Theme.muted : Theme.good
                }
                Copy {
                    visible: page.signedIn && page.account.temporary
                    text: "Session only. Sign in again when you reopen Superday."
                    color: Theme.warn
                }
            }
            Action {
                visible: page.signedIn
                enabled: page.free
                text: "Sign out"
                onClicked: page.account.signOut()
            }
        }
        ActionButton {
            objectName: "accountLogin"
            visible: !page.signedIn && !page.account.waitingForGoogle
            enabled: page.free
            symbol: "google"
            prominent: true
            text: "Sign in with Google"
            onClicked: page.account.signIn()
        }
        ActionButton {
            objectName: "accountSync"
            visible: page.needsDrive && !page.account.waitingForGoogle
            enabled: page.free
            symbol: "refresh"
            prominent: true
            text: page.account.reconnect ? "Reconnect Google Drive" : "Sync with Google Drive"
            onClicked: page.account.signIn()
        }
        RowLayout {
            Layout.fillWidth: true
            visible: !!page.account.status || (page.account.busy && !page.account.syncEnabled)
            Copy { text: page.account.status; color: page.account.problem ? Theme.warn : Theme.muted }
            Action {
                objectName: "retryGoogleSignIn"
                visible: page.account.waitingForGoogle
                text: page.signedIn ? "Retry connection" : "Retry sign-in"
                onClicked: page.account.retrySignIn()
            }
            Action {
                visible: page.account.busy
                text: "Cancel"
                onClicked: page.account.cancel()
            }
        }
        Action {
            visible: page.account.needsLegacyKey
            enabled: page.free
            text: "Unlock older workspace…"
            onClicked: backup.show(false)
        }
        Action {
            visible: page.account.syncProblem && page.account.syncEnabled && !page.account.reconnect && !page.account.conflicts.length
            enabled: page.free
            text: "Retry sync"
            onClicked: page.account.syncNow()
        }
        ColumnLayout {
            visible: !!page.account.conflicts.length
            Layout.fillWidth: true
            Copy { text: "Select a version to keep. This replaces the synced workspace on all devices. Save a manual backup of this device first if you need both copies." }
            Action {
                text: "Keep this device’s version"
                enabled: page.free
                onClicked: resolve.ask("here", text)
            }
            Repeater {
                model: page.account.conflicts
                Action {
                    required property var modelData
                    text: "Use " + modelData.label
                    enabled: page.free
                    onClicked: resolve.ask(modelData.id, text)
                }
            }
        }
        RowLayout {
            visible: page.signedIn || !!backend.profileId
            Action {
                visible: page.account.connected && page.account.syncEnabled
                objectName: "toggleBackups"
                text: page.showBackups ? "Hide backups" : "Backups"
                quiet: true
                enabled: page.free
                onClicked: {
                    page.showBackups = !page.showBackups
                    if (page.showBackups) page.account.refresh()
                }
            }
            Action {
                text: page.showConnections ? "Hide Calendar & Gmail" : "Calendar & Gmail"
                quiet: true
                onClicked: page.showConnections = !page.showConnections
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            visible: page.showBackups && page.account.connected && page.account.syncEnabled
            Rule {}
            RowLayout {
                Layout.fillWidth: true
                Heading { text: "Manual backups" }
                ActionButton {
                    objectName: "saveBackup"
                    enabled: page.free
                    symbol: "cloud"
                    text: "Back up now"
                    onClicked: page.account.save()
                }
            }
            RowLayout {
                visible: page.account.backups.length > 0
                Layout.fillWidth: true
                SettingsPicker {
                    id: versions
                    enabled: page.free
                    Accessible.name: "Recent backups"
                    model: page.account.backups
                    textRole: "label"
                    currentIndex: model.length ? 0 : -1
                }
                Action {
                    objectName: "restoreBackup"
                    enabled: page.free && versions.currentIndex >= 0
                    text: "Restore…"
                    onClicked: backup.show(true)
                }
            }
        }
    }

    Dialog {
        id: resolve
        property string selected: ""
        function ask(key, description) { selected = key; title = description + "?"; open() }
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(435, parent.width - 42)
        modal: true
        standardButtons: Dialog.Cancel | Dialog.Ok
        contentItem: Copy { text: "Changes from other versions will not be merged. Synced devices will open the version you select." }
        onAccepted: Qt.callLater(function() { page.account.syncNow(resolve.selected) })
    }
    Connections {
        target: page.account
        function onLegacyBackupRequested(index) {
            if (page.visible && page.showBackups && index >= 0) backup.show(true, index)
        }
    }
    Dialog {
        id: backup
        property bool restoring: false
        property bool locked: false
        property int selected: -1
        function show(restore, olderIndex) {
            restoring = restore
            selected = olderIndex === undefined ? versions.currentIndex : olderIndex
            locked = !restore || olderIndex !== undefined
            open()
            if (locked) phrase.forceActiveFocus()
        }
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(450, parent.width - 42)
        modal: true
        padding: 22
        onClosed: phrase.clear()
        background: GlassEdge { color: Theme.panel; radius: Theme.radius; border.color: Theme.line }
        contentItem: ColumnLayout {
            spacing: 12
            Heading { text: backup.restoring ? "Restore workspace" : "Unlock older workspace" }
            Copy {
                visible: backup.restoring
                text: page.account.backups[backup.selected]?.label ?? ""
                color: Theme.text
            }
            Copy {
                visible: backup.restoring
                text: "Open this backup as a separate copy. Your current workspace stays on this device."
            }
            TextField {
                id: phrase
                visible: backup.locked
                Layout.fillWidth: true
                echoMode: TextInput.Password
                placeholderText: "Original passphrase"
            }
            RowLayout {
                Item { Layout.fillWidth: true }
                Action { text: "Cancel"; onClicked: backup.close() }
                Action {
                    objectName: "confirmBackup"
                    enabled: page.free && (!backup.locked || phrase.text.length >= 12)
                    text: backup.restoring ? "Restore copy" : "Unlock"
                    prominent: true
                    onClicked: {
                        const pass = backup.locked ? phrase.text : ""
                        backup.close()
                        if (backup.restoring) page.account.restore(backup.selected, pass)
                        else Qt.callLater(function() { page.account.unlockLegacy(pass) })
                    }
                }
            }
        }
    }

    GlassCard {
        Layout.fillWidth: true
        visible: page.showConnections && !backend.profileId
        title: "Choose a profile to link Calendar or Gmail"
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
        visible: page.showConnections && !!backend.profileId
        RowLayout {
            Heading { text: "Calendar & Gmail · " + backend.profileName }
            ActionButton {
                symbol: "google"
                enabled: page.available
                text: page.signedIn || page.service.accounts.length ? "Add account" : "Connect Calendar"
                onClicked: page.service.addAccount()
            }
        }
        ActionButton {
            visible: page.signedIn && !page.service.accounts.some(row => row.superday || row.email === page.account.email)
            text: page.account.calendarEnabled ? "Use my calendar" : "Allow Calendar"
            symbol: "google"
            enabled: page.available
            onClicked: page.service.useSuperdayCalendar()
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
                                : [row.modelData.superday ? "Superday account" : "", row.modelData.active ? "Active" : "",
                                   row.modelData.reconnect ? "Reconnect required" : "",
                                   row.modelData.write ? "Calendar read + create" : "Calendar read-only",
                                   row.modelData.send ? "Gmail send" : "",
                                   row.modelData.stored ? "" : "Temporary"].filter(Boolean).join("   ·   ")
                            color: row.modelData.active && row.modelData.email && !row.modelData.reconnect ? Theme.good : Theme.muted
                        }
                    }
                    Action {
                        visible: !row.modelData.active || row.modelData.reconnect || !row.modelData.superday
                        text: row.modelData.active ? "Reconnect" : "Use account"
                        prominent: row.modelData.active && row.modelData.reconnect
                        enabled: page.available && !!row.modelData.email
                        onClicked: {
                            if (row.modelData.active) page.service.signIn()
                            else page.service.useAccount(row.modelData.id)
                        }
                    }
                    Action {
                        text: row.modelData.superday ? "Turn off" : "Disconnect"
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
        visible: page.showConnections && !!page.service.email
        title: "Active account permissions"
        RowLayout {
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Heading { text: "Calendar" }
                Copy {
                    text: page.service.canCreate
                        ? "Read and create events on your primary calendar. Edits and deletions stay local."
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
                Copy { text: "Send only after your approval. No inbox access." }
            }
            Action {
                visible: !page.service.canSend
                text: "Enable Gmail sending"
                enabled: page.available && !page.service.reconnect
                onClicked: page.service.signIn(page.service.canCreate, true)
            }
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
        background: GlassEdge { color: Theme.panel; radius: Theme.radius; border.color: Theme.line }
        contentItem: ColumnLayout {
            spacing: 14
            Heading { text: confirm.account.superday ? "Turn off Calendar for this profile?" : "Disconnect " + (confirm.account.email || "this saved account") + "?" }
            Copy {
                text: confirm.account.superday ? "Superday sign-in, sync and saved interviews stay in place."
                    : "Disconnecting locally removes this sign-in from the current profile. Interviews and other accounts stay on this device."
                    + (revoke.visible ? " Revoking also affects other devices and may require you to reconnect Superday and Drive." : "")
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Action { text: "Cancel"; onClicked: confirm.close() }
                Action {
                    text: confirm.account.superday ? "Turn off Calendar" : "Disconnect locally"
                    enabled: page.available
                    onClicked: { confirm.close(); page.service.removeAccount(confirm.account.id) }
                }
                Action {
                    id: revoke
                    visible: !confirm.account.superday && !!confirm.account.active && !!confirm.account.email
                    text: "Revoke and disconnect"
                    textColor: Theme.danger
                    enabled: page.available
                    onClicked: { confirm.close(); page.service.removeAccount(confirm.account.id, true) }
                }
            }
        }
    }
}
