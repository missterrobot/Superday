import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Superday

ColumnLayout {
    id: roles
    Layout.fillWidth: true
    spacing: 7
    readonly property var choices: (backend.tracker.view.applications || []).filter(a => !a.archived)
    property double selectedId: 0
    readonly property var selected: choices.find(a => a.id === selectedId) || ({})
    signal picked(var application)

    function reset() {
        const active = (backend.tracker.view.current || {}).id
        selectedId = choices.some(a => a.id === active) ? active : choices.length === 1 ? choices[0].id : 0
    }
    Label {
        text: roles.selected.id ? [roles.selected.company, roles.selected.title].filter(Boolean).join("   ·   ")
                                : "Choose the application for this interview"
        textFormat: Text.PlainText
        font.pixelSize: 13
        color: Theme.text
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }
    Flow {
        Layout.fillWidth: true
        visible: roles.choices.length > 1
        spacing: 6
        Repeater {
            model: roles.choices
            AppButton {
                id: roleButton
                objectName: "scheduleRole-" + entry.id
                required property var modelData
                readonly property var entry: modelData
                readonly property bool shared: roles.choices.some(a => a.id !== entry.id && a.company === entry.company)
                readonly property string label: (entry.company || "Opportunity")
                    + (shared || !entry.company ? "  ·  " + entry.title : "")
                    + (entry.cycle > 1 ? "  #" + entry.cycle : "")
                TextMetrics { id: metrics; font: roleButton.font; text: roleButton.label; elide: Text.ElideRight; elideWidth: 300 }
                text: metrics.elidedText
                selected: roles.selectedId === entry.id
                font.pixelSize: 12
                implicitHeight: 30
                onClicked: {
                    roles.selectedId = entry.id
                    roles.picked(entry)
                }
            }
        }
    }
}
