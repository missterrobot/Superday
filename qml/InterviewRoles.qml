import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Superday

ColumnLayout {
    id: roles
    Layout.fillWidth: true
    spacing: 7
    property bool optional: false
    property double pickedId: 0
    property double pickedJob: 0
    readonly property var active: (backend.tracker.view.applications || []).filter(a => !a.archived)
    readonly property var choices: active.concat(backend.jobs.filter(j => !active.some(a => a.job_id===j.id))
        .map(j => ({id:0, job_id:j.id, company:j.company, title:j.title})))
    readonly property string typed: firm.text.trim().replace(/\s+/g, " ")
    readonly property string query: typed.toLowerCase()
    readonly property var matches: choices.filter(a => !query || (a.company+" "+a.title).toLowerCase().includes(query))
    readonly property var exact: choices.filter(a => !!query && a.company.trim().toLowerCase() === query)
    readonly property var selected: choices.find(a => pickedJob && a.id === pickedId && a.job_id === pickedJob)
                                    || (exact.length===1 ? exact[0] : ({}))
    readonly property double selectedId: selected.id || 0
    readonly property bool creating: !!typed && !selected.job_id && !exact.length
    readonly property bool valid: !!selected.job_id || creating || (optional && !typed)
    readonly property var newFirm: selectedId ? ({}) : selected.job_id ? ({jobId:selected.job_id})
                                    : creating ? ({company:typed,title:role.text.trim()}) : ({})
    readonly property string label: selected.company || selected.title || typed
    signal picked(var application)
    function reset(id) {
        const activeId = id === undefined ? (backend.tracker.view.current || {}).id : id
        const initial = active.find(a => a.id===activeId) || (!optional && active.length===1 ? active[0] : ({}))
        choose(initial)
    }
    function choose(a) {
        pickedId = a.id || 0
        pickedJob = a.job_id || 0
        firm.text = a.company || a.title || ""
        firm.cursorPosition = 0
        role.text = ""
        picked(a)
    }
    function focusName() { firm.forceActiveFocus(); firm.selectAll() }
    RowLayout {
        Layout.fillWidth: true
        TextField {
            id: firm
            objectName: "entryFirm"
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            font.pixelSize: 14
            implicitHeight: 37
            maximumLength: 160
            placeholderText: roles.optional ? "Link a firm or type a new one  ·  optional" : "Find a firm or type a new name"
            selectByMouse: true
            onTextEdited: {
                const previous = roles.pickedJob
                roles.pickedId = 0
                roles.pickedJob = 0
                if (roles.exact.length === 1) roles.picked(roles.exact[0])
                else if (previous) roles.picked({})
            }
            onAccepted: if (roles.matches.length===1 && !roles.creating) roles.choose(roles.matches[0])
        }
        AppButton {
            visible: !!firm.text
            text: "Clear"; quiet: true; font.pixelSize: 12; implicitHeight: 32
            onClicked: { roles.choose({}); roles.focusName() }
        }
    }
    Flow {
        Layout.fillWidth: true
        visible: choicesList.count > 0
        spacing: 5
        Repeater {
            id: choicesList
            model: (roles.pickedJob && roles.exact.length < 2 ? roles.choices : roles.matches).slice(0,5)
            AppButton {
                id: roleButton
                required property var modelData
                readonly property var entry: modelData
                objectName: "scheduleRole-" + (entry.id || "job-"+entry.job_id)
                readonly property bool shared: roles.choices.some(a => (a.id !== entry.id || a.job_id !== entry.job_id) && a.company === entry.company)
                readonly property string label: (entry.company || "Opportunity")
                    + ((shared || !entry.company) && !!entry.title ? "  ·  " + entry.title : "")
                    + (entry.cycle > 1 ? "  #" + entry.cycle : "")
                TextMetrics { id: metrics; font: roleButton.font; text: roleButton.label; elide: Text.ElideRight; elideWidth: 265 }
                text: metrics.elidedText
                selected: roles.selectedId === entry.id && roles.selected.job_id === entry.job_id
                font.pixelSize: 12
                implicitHeight: 28
                onClicked: roles.choose(entry)
            }
        }
    }
    Label {
        text: roles.creating ? "New opportunity  ·  " + roles.typed
            : !roles.valid && !!roles.typed ? "Choose a role above."
            : roles.selected.job_id && !roles.selectedId ? "Track this saved role with the event"
            : roles.selected.title || ""
        visible: !!text
        textFormat: Text.PlainText
        font.pixelSize: 12
        color: roles.creating ? Theme.good : Theme.muted
        elide: Text.ElideRight
        Layout.fillWidth: true
    }
    TextField {
        id: role
        objectName: "entryNewRole"
        visible: roles.creating
        placeholderText: "Role or opportunity title  ·  optional"
        maximumLength: 160
        Layout.fillWidth: true
        font.pixelSize: 13
        implicitHeight: 34
    }
}
