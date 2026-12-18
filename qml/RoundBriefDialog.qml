import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Superday

Dialog {
    id: brief
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(924,parent.width-48)
    height: Math.min(780,parent.height-44)
    modal: true
    padding: 22
    closePolicy: sharing || editing ? Popup.NoAutoClose : Popup.CloseOnEscape
    background: GlassEdge { color: Theme.surface; radius: 16; border.color: Theme.line }

    readonly property var service: backend.debrief
    readonly property var dataView: service.briefing ? service.view : ({})
    readonly property var calls: dataView.calls || []
    readonly property var returning: dataView.returning || []
    readonly property var historyQuestions: dataView.practice || []
    readonly property var coverage: dataView.coverage || ({})
    readonly property var gaps: historyQuestions.filter(row=>coverage[row.text]?.rank!==2)
    readonly property string gapSummary: ["Technical","Behavioral","Role"].map(kind=>{
        const count=gaps.filter(row=>row.category===kind).length
        return count ? count+" "+kind.toLowerCase() : ""
    }).filter(Boolean).join("   ·   ")
    readonly property var priorities: dataView.priorities || []
    readonly property var duties: dataView.role || []
    readonly property bool sharing: service.briefing && !!service.preview
    readonly property bool editing: !!candidate.text
    property var candidate: ({})
    property bool ask: false
    property bool onlyGaps: false
    property int tab: 0
    signal reviewCall(double id)
    signal openPreparation()
    signal showSource(double session, double segment)

    function show(target) {
        if (!service.openBrief(target)) return false
        switchTo(0)
        open()
        return true
    }
    function date(seconds) {
        return seconds ? Qt.formatDateTime(new Date(seconds*1000),"MMM d, h:mm ap") : ""
    }
    function pick(row) {
        candidate=row
        ask=row.side==="ask"
    }
    function clearDraft() { candidate={} }
    function goToCall(id) { close(); reviewCall(id) }
    function source(row) { return [row.speaker, row.label].filter(Boolean).join("  ·  ") }
    function switchTo(value, gapsOnly=false) { onlyGaps=gapsOnly; tab=value; scroll.contentY=0 }
    onSharingChanged: if (sharing) Qt.callLater(function() { draft.cursorPosition=0; draftPane.contentItem.contentY=0 })
    onClosed: {
        if (service.briefing) service.close()
        clearDraft()
    }
    Connections {
        target: brief.service
        function onChanged() {
            if (brief.visible && !brief.service.briefing) brief.close()
        }
        function onViewChanged() {
            if (!brief.visible) return
            brief.clearDraft()
            if (brief.service.suggestions.length && !brief.onlyGaps) brief.switchTo(2)
        }
    }

    component Copy: Label {
        Layout.fillWidth:true; Layout.minimumWidth:0
        textFormat:Text.PlainText; wrapMode:Text.Wrap
        color:Theme.muted; font.pixelSize:13
    }
    component Title: Copy { color:Theme.text; font.pixelSize:16; font.weight:Font.DemiBold }
    component Tag: Copy { color:Theme.accent; font.pixelSize:12; font.weight:Font.DemiBold }
    component Rule: GlassEdge { Layout.fillWidth:true; implicitHeight:1; color:Theme.line }
    component Action: AppButton { implicitHeight:32; font.pixelSize:12; leftPadding:11; rightPadding:11 }
    component Card: Rectangle {
        default property alias content: inner.data
        color:Theme.panel
        radius:11
        Layout.fillWidth:true
        implicitHeight:inner.implicitHeight+32
        ColumnLayout {
            id:inner
            width:parent.width-36
            x:18; y:16
            spacing:9
        }
    }
    component Cite: ColumnLayout {
        id: cite
        required property var row
        Layout.fillWidth:true; spacing:4
        RowLayout {
            Layout.fillWidth:true
            Tag {
                color: cite.row.kind==="Keep" ? Theme.good : Theme.accent
                text: [cite.row.kind, cite.row.speaker || cite.row.label].filter(Boolean).join("   ·   ")
            }
            Action {
                visible:!!cite.row.segment
                text:"Source  ›"; quiet:true; implicitHeight:23
                onClicked:brief.showSource(cite.row.session,cite.row.segment)
            }
        }
        Copy { text: cite.row.text || ""; color:Theme.text; font.pixelSize:14 }
        Copy { visible: !!cite.row.quote; text:"“"+(cite.row.quote || "")+"”" }
    }
    component Question: Card {
        id:q
        required property var row
        readonly property bool forThem: row.side==="ask"
        readonly property var saved: brief.coverage[q.row.text]
        RowLayout {
            Layout.fillWidth:true
            Tag {
                color: q.forThem ? Theme.good : Theme.live
                text: q.forThem ? "Ask the team" : [q.row.round ? "Asked in "+q.row.round : "Practice",q.row.category].filter(Boolean).join("   ·   ")
            }
            Action {
                visible: !q.forThem && !!q.saved
                text:q.saved?.rank===2 ? "Open prepared answer" : q.saved?.rank===1 ? "Review draft" : "Write answer"
                onClicked: { const id=q.saved.id; brief.close(); backend.tracker.openTalk(id) }
            }
            Action {
                text:q.forThem ? "Add to My questions" : q.saved ? "Adapt" : "Add to Talk Track"
                selected:!q.saved
                enabled:!brief.service.busy
                onClicked:brief.pick(q.row)
            }
        }
        Title { text:q.row.text; font.pixelSize:15; font.weight:Font.Medium }
        Copy { visible:!!q.row.hint; text:q.row.hint || "" }
        Copy {
            visible:!!q.row.source
            text:q.row.source ? [q.row.source.round,q.row.source.kind,"“"+q.row.source.text+"”"].join("   ·   ") : ""
        }
        RowLayout {
            visible:!!q.row.segment
            Copy { text:brief.source(q.row) }
            Action { text:"Source  ›"; quiet:true; implicitHeight:24; onClicked:brief.showSource(q.row.session,q.row.segment) }
        }
    }

    contentItem: ColumnLayout {
        spacing:12
        RowLayout {
            Layout.fillWidth:true
            ColumnLayout {
                Layout.fillWidth:true
                spacing:5
                Tag {
                    text:brief.sharing ? "REVIEW BEFORE SHARING" : brief.editing ? "REVIEW BEFORE SAVING"
                            : [brief.dataView.company,brief.dataView.title].filter(Boolean).join("   ·   ")
                }
                Title {
                    text:brief.sharing ? "Send to ChatGPT?" : brief.editing ? (brief.ask ? "My questions" : "Talk Track")
                         : (brief.dataView.round || "Interview")+"   ·   Interview brief"
                    font.pixelSize:22
                }
                Copy {
                    visible:!brief.sharing && !brief.editing && !!text
                    text:[brief.date(brief.dataView.when), (brief.dataView.people || []).join(", "),
                          brief.returning.length ? brief.returning.length+" returning" : ""].filter(Boolean).join("   ·   ")
                }
            }
            Action {
                visible:!brief.sharing && !brief.editing
                text:"Preparation"; quiet:true
                onClicked:{ brief.close(); brief.openPreparation() }
            }
            Action {
                visible:!brief.sharing && !brief.editing
                text:"Close"; onClicked: brief.close()
            }
        }
        Rule {}
        RowLayout {
            visible: !brief.sharing && !brief.editing
            Layout.fillWidth:true
            Repeater {
                model:["Priorities","Past rounds  ·  "+brief.calls.length,"Practice questions"]
                Action {
                    required property int index
                    required property string modelData
                    text:modelData; selected:brief.tab===index; quiet:!selected
                    onClicked:brief.switchTo(index)
                }
            }
            Item { Layout.fillWidth:true }
            Action { text:"Talk Track  ›"; visible:brief.width>=620; quiet:true; onClicked:{ brief.close(); backend.tracker.openTalk(0) } }
        }
        ColumnLayout {
            visible:brief.sharing || brief.editing
            Layout.fillWidth:true; Layout.fillHeight:true; spacing:14
            RowLayout {
                visible:brief.editing
                Action { text:"They may ask me"; selected:!brief.ask; onClicked:brief.ask=false }
                Action { text:"I’ll ask the team"; selected:brief.ask; onClicked:brief.ask=true }
            }
            Copy {
                color:Theme.warn
                text:brief.sharing
                    ? "Review the exact excerpts below. They may include private interview details. Only this text and preparation instructions will be sent, once, to the account shown below."
                    : "Only the question you approve is copied to ordinary local preparation storage. Remove any private details first. Existing answers and notes stay intact."
            }
            ScrollView {
                id:draftPane
                Layout.fillWidth:true; Layout.fillHeight:true
                clip:true
                ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
                TextArea {
                    id:draft
                    objectName:"briefDraft"
                    readOnly:brief.sharing
                    text:brief.sharing ? brief.service.preview : (brief.candidate.text || "")
                    wrapMode:TextEdit.Wrap; textFormat:TextEdit.PlainText
                    selectByMouse:true; font.pixelSize:15; padding:16
                    background:GlassEdge { color:Theme.panel; radius:9; border.color:Theme.line }
                }
            }
            Copy { visible:brief.editing && !brief.ask && !backend.resumeId; text:"Select a resume before adding a Talk Track question." }
            RowLayout {
                Action { text:"Back"; onClicked:brief.sharing ? brief.service.cancel() : brief.clearDraft() }
                Item { Layout.fillWidth:true }
                Action {
                    prominent:true
                    text:brief.sharing ? "Send once to ChatGPT" : brief.ask ? "Save to My questions" : "Save to Talk Track"
                    enabled:brief.sharing || (!!draft.text.trim() && (brief.ask || !!backend.resumeId))
                    onClicked: {
                        if (brief.sharing) brief.service.approveCloud()
                        else if (brief.service.saveQuestion(draft.text,brief.ask)) brief.clearDraft()
                    }
                }
            }
        }
        Flickable {
            id:scroll
            visible:!brief.sharing && !brief.editing
            Layout.fillHeight:true; Layout.fillWidth:true
            clip:true; boundsBehavior:Flickable.StopAtBounds
            contentWidth:width; contentHeight:sections.implicitHeight+6
            ScrollBar.vertical:ScrollBar {}
            ColumnLayout {
                id:sections
                width:scroll.width-14
                spacing:14
                ColumnLayout {
                    visible:brief.tab===0
                    Layout.fillWidth:true
                    spacing:13
                    RowLayout {
                        ColumnLayout {
                            Title { text:"What to prepare for"; font.pixelSize:18 }
                            Copy {
                                visible:brief.historyQuestions.length>0
                                text:brief.gaps.length ? "Earlier questions without approved Talk Track answers   ·   "+brief.gapSummary
                                                      : "All recognized questions have approved Talk Track answers."
                            }
                        }
                        Action { visible:!!brief.gaps.length; text:"Review gaps  ›"; selected:true; onClicked:brief.switchTo(2,true) }
                    }
                    Copy {
                        visible:!brief.priorities.length
                        text:brief.calls.length ? "Save a takeaway or review a past call to bring more detail into this brief."
                             : "No earlier calls for this application. Start with the role and add interview notes as you go."
                    }
                    Repeater {
                        model:brief.priorities
                        Card {
                            id:priority
                            required property var modelData
                            required property int index
                            RowLayout {
                                Tag { text: (priority.index+1)+"     "+priority.modelData.title }
                                Action {
                                    text:priority.modelData.round+"  ›"; implicitHeight:24; quiet:true
                                    onClicked:brief.goToCall(priority.modelData.meeting)
                                }
                            }
                            Copy { text:priority.modelData.text; font.pixelSize:15; color:Theme.text }
                            Copy { visible:!!priority.modelData.quote; text:(priority.modelData.kind==="Practice" ? "" : "You   ")+"“"+(priority.modelData.quote || "")+"”" }
                            Copy { visible:!!priority.modelData.action; text:priority.modelData.action || ""; color:Theme.live }
                            RowLayout {
                                visible:!!brief.source(priority.modelData) || !!priority.modelData.segment
                                Copy { text:[brief.source(priority.modelData),priority.modelData.answerLabel].filter(Boolean).join("   →   "); font.pixelSize:12 }
                                Action {
                                    visible:!!priority.modelData.segment
                                    text:"Source  ›"; quiet:true; implicitHeight:22
                                    onClicked:brief.showSource(priority.modelData.session,priority.modelData.segment)
                                }
                            }
                        }
                    }
                    Card {
                        visible:brief.duties.length>0
                        Tag { text:"From the job description"; color:Theme.live }
                        Repeater {
                            model:brief.duties
                            Copy { required property var modelData; text:modelData.text; color:Theme.text }
                        }
                    }
                    Copy {
                        visible:!brief.duties.length
                        text:"Add a job description in Preparation to tailor questions to this role."
                    }
                }
                ColumnLayout {
                    visible:brief.tab===1
                    Layout.fillWidth:true; spacing:14
                    Repeater {
                        model:brief.tab===1 ? brief.returning : []
                        Card {
                            id:returningCard
                            required property var modelData
                            color:Theme.accentSurface
                            Tag { text:"Meeting again   ·   "+returningCard.modelData.name }
                            Repeater {
                                model:returningCard.modelData.history
                                RowLayout {
                                    id:encounter
                                    required property var modelData
                                    Layout.fillWidth:true
                                    Copy {
                                        text:encounter.modelData.question
                                            ? "“"+encounter.modelData.question.text+"”"
                                            : encounter.modelData.panel ? "On the panel. No individually labeled question." : "Listed on this call. No individually labeled question."
                                        color:Theme.text
                                    }
                                    Action {
                                        text:encounter.modelData.round+"  ›"; quiet:true
                                        onClicked:brief.goToCall(encounter.modelData.id)
                                    }
                                }
                            }
                        }
                    }
                    Copy {
                        text:brief.calls.length ? "Contacts are grouped by call. An individual speaker is shown only when labeled in the transcript."
                             : "Completed interviews for this application will appear here."
                    }
                    Repeater {
                        model:brief.tab===1 ? brief.calls : []
                        Card {
                            id:past
                            required property var modelData
                            property bool expanded:false
                            RowLayout {
                                Layout.fillWidth:true
                                Title { text:past.modelData.round+"   ·   "+brief.date(past.modelData.ended) }
                                Action { text:"Review call"; onClicked:brief.goToCall(past.modelData.id) }
                            }
                            Copy {
                                visible:!!text
                                text:past.modelData.people.join("    /    ")
                                color:Theme.live; font.pixelSize:14
                            }
                            Copy {
                                color:past.modelData.stale ? Theme.warn : Theme.muted
                                text:past.modelData.stale ? "The evidence changed. Refresh the debrief to update coaching."
                                    : !past.modelData.complete ? "Incomplete two-sided recording. No assessment of your answers."
                                    : !past.modelData.reviewed ? "Open Review call → Debrief for feedback on your answers."
                                    : "Two-sided recording   ·   Feedback comes from this call’s debrief."
                            }
                            Repeater {
                                model:past.modelData.feedback
                                Cite { required property var modelData; row:modelData }
                            }
                            Repeater {
                                model:past.modelData.focus
                                Cite { required property var modelData; row:modelData }
                            }
                            Action {
                                visible:past.modelData.prompts.length>0
                                text:past.expanded ? "Hide questions" : "Questions asked  ·  "+past.modelData.prompts.length
                                selected:past.expanded
                                onClicked:past.expanded=!past.expanded
                            }
                            Repeater {
                                model:past.expanded ? past.modelData.prompts : []
                                Cite { required property var modelData; row:modelData }
                            }
                        }
                    }
                }
                ColumnLayout {
                    visible:brief.tab===2
                    Layout.fillWidth:true; spacing:13
                    Card {
                        visible:!brief.onlyGaps
                        Tag { text:"New questions for "+(brief.dataView.round || "this round") }
                        Copy {
                            text:brief.dataView.sourceCount
                                ? "Use role requirements and earlier interview excerpts. Suggestions stay here until you close the brief. Save the questions you want to keep."
                                : "Add interview notes or a job description before generating questions."
                        }
                        RowLayout {
                            visible:!!brief.dataView.sourceCount
                            enabled:!brief.service.busy
                            Action { text:"Generate locally"; prominent:true; onClicked:brief.service.local() }
                            Action { text:"Preview for ChatGPT"; onClicked:brief.service.previewCloud() }
                        }
                    }
                    Repeater {
                        model:brief.tab===2 && !brief.onlyGaps ? brief.service.suggestions.filter(r=>r.side==="practice") : []
                        Question { required property var modelData; row:modelData }
                    }
                    Repeater {
                        model:brief.tab===2 && !brief.onlyGaps ? brief.service.suggestions.filter(r=>r.side==="ask") : []
                        Question { required property var modelData; row:modelData }
                    }
                    RowLayout {
                        visible:!!brief.historyQuestions.length
                        Layout.topMargin:8
                        Title { text:brief.onlyGaps ? "Questions without approved answers" : "Rehearse previous questions" }
                        Action { visible:brief.onlyGaps; text:"Show all questions"; onClicked:brief.switchTo(2) }
                    }
                    Repeater {
                        model:brief.tab!==2 ? [] : brief.onlyGaps ? brief.gaps
                            : brief.gaps.concat(brief.historyQuestions.filter(q=>brief.coverage[q.text]?.rank===2))
                        Question { required property var modelData; row:modelData }
                    }
                }
            }
        }
        RowLayout {
            visible:brief.service.busy || !!brief.service.status
            Layout.fillWidth:true
            Copy { text:brief.service.status; color:Theme.accent }
            Action { visible:brief.service.busy; text:"Cancel"; onClicked:brief.service.cancel() }
        }
    }
}
