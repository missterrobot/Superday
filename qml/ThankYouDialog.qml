import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Superday

Dialog {
    id: mail
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(660, parent.width-44)
    height: Math.min(content.implicitHeight+44, parent.height-40)
    modal: true
    padding: 22
    closePolicy: sending ? Popup.NoAutoClose : Popup.CloseOnEscape
    background: GlassEdge { color: Theme.panel; radius: 15; border.color: Theme.line }

    readonly property var service: backend.calendar
    readonly property var tracker: backend.tracker
    property var task: ({})
    property var preview: ({})
    property var options: []
    property double profile: 0
    property string feedback: ""
    property bool authenticating: false
    property bool checking: false
    property bool sent: false
    property bool composing: false
    property bool custom: false
    readonly property bool reviewing: !!preview.attempt
    readonly property bool sending: !!task.id && service.sending===task.id
    readonly property bool editing: !reviewing && !sent && !checking
    // Give a double-click on Review time to finish before enabling Send.
    Timer { id: armSend; interval: 500 }

    function show(item) {
        mail.task=item
        profile=backend.profileId
        sent=item.state==="Sent via Gmail"
        checking=item.state==="Check Gmail"
        authenticating=composing=false
        preview={}
        feedback=""
        address.text=item.to===undefined || item.to===null ? item.email || "" : item.to
        subject.text=item.subject || ""
        message.text=item.body || ""
        topic.text=""
        custom=!!item.savedDraft
        options=editing ? tracker.thankYouTopics(item.interview_id) : []
        open()
        scroll.contentY=0
    }
    function applyTopic() {
        const detail=topic.text.trim().replace(/[.,!?]+$/, "")
        if (!detail) return
        const generated=tracker.thankYouBody(task.id,detail)
        if (!generated) { feedback="Reopen the pending thank-you."; return }
        if (!custom) message.text=generated
        else {
            const cursor=message.cursorPosition
            message.insert(cursor,detail)
            message.cursorPosition=cursor+detail.length
        }
        composing=false
        feedback=""
        message.forceActiveFocus()
    }
    function save(copy) {
        if (tracker.saveDraft(task.id,subject.text,message.text,copy,address.text)) close()
        else feedback=backend.status
    }
    function review() {
        feedback=""
        authenticating=false
        const result=service.reviewMail(task.id,address.text,subject.text,message.text)
        if (!result.attempt) { feedback=service.status; return }
        address.text=result.to
        subject.text=result.subject
        armSend.restart()
        preview=result
        scroll.contentY=0
    }
    function resolve(wasSent) {
        if (service.resolveMail(task.id,wasSent)) close()
        else feedback=service.status
    }
    onClosed: {
        service.discardMailReview()
        if (authenticating && service.busy && !service.sending) service.cancel()
        preview={}; options=[]; task={}
        message.text=""; address.text=""; subject.text=""; topic.text=""
        feedback=""
    }
    Connections {
        target: mail.service
        function onMailFinished(id, status, accepted, uncertain) {
            if (!mail.visible || id!==mail.task.id) return
            const updated=(mail.tracker.view.tasks || []).find(t=>!t.key && t.id===id)
            if (updated) mail.task=updated
            mail.sent=accepted
            mail.checking=uncertain
            mail.preview={}
            mail.feedback=uncertain ? "" : status
            scroll.contentY=0
        }
    }
    Connections {
        target: backend
        function onSessionChanged() { if (backend.sessionOpen) mail.close() }
        function onDataChanged() { if (mail.visible && backend.profileId!==mail.profile) mail.close() }
    }
    Connections {
        target: mail.tracker
        function onChanged() {
            if (mail.visible && (mail.task.app_id!==mail.tracker.view.current?.id || !mail.tracker.view.unlocked))
                mail.close()
        }
    }
    component Copy: Label {
        Layout.fillWidth:true; Layout.minimumWidth:0
        wrapMode:Text.Wrap; textFormat:Text.PlainText
        color:Theme.muted; font.pixelSize:13
    }
    component Field: TextField {
        Layout.minimumWidth:0; Layout.fillWidth:true
        font.pixelSize:14; implicitHeight:36; selectByMouse:true
        background: GlassEdge { color:Theme.surface; radius:6; border.color:parent.activeFocus ? Theme.accent : Theme.line }
    }
    component Action: AppButton {
        font.pixelSize:12; implicitHeight:32; leftPadding:10; rightPadding:10
    }
    component Rule: GlassEdge { Layout.fillWidth:true; implicitHeight:1; color:Theme.line }

    contentItem: ColumnLayout {
        id: content
        spacing: mail.parent && mail.parent.height < 610 ? 8 : 13
        RowLayout {
            ColumnLayout {
                spacing:4
                Copy {
                    font.pixelSize:22; font.weight:Font.DemiBold; color: Theme.text
                    text: mail.sent ? "Sent via Gmail" : mail.checking ? "Check Gmail Sent" : mail.sending ? "Sending…"
                        : mail.reviewing ? "Review before sending" : "Thank-you email"
                }
                Copy { text: [mail.task.company,mail.task.round,mail.task.name].filter(Boolean).join("   ·   ") }
            }
            Label {
                color: mail.service.canSend ? Theme.good : Theme.muted
                font.pixelSize:12
                text: mail.service.canSend ? "Gmail connected" : "Local draft"
            }
        }
        Rule {}
        Flickable {
            id: scroll
            Layout.fillWidth:true; Layout.fillHeight:true
            implicitHeight: form.implicitHeight+6
            contentHeight: form.implicitHeight+6
            contentWidth: width
            boundsBehavior:Flickable.StopAtBounds
            clip:true
            ScrollBar.vertical: ScrollBar {}
            ColumnLayout {
                id: form
                width: scroll.width - (scroll.height < implicitHeight ? 14 : 0)
                spacing:12
                RowLayout {
                    visible: !!sender.text
                    Copy { text:"From"; Layout.minimumWidth:60; Layout.maximumWidth:60 }
                    Copy {
                        id: sender; color: Theme.text
                        text: mail.preview.from || (mail.sent || mail.checking ? mail.task.sentFrom : mail.service.email) || ""
                    }
                }
                RowLayout {
                    Copy { text:"To"; Layout.minimumWidth:60; Layout.maximumWidth:60 }
                    Field { id:address; objectName:"thankYouTo"; visible:mail.editing; placeholderText:"Interviewer’s email address"; maximumLength:254 }
                    Copy { visible:!mail.editing; text:mail.preview.to || address.text; font.weight:Font.DemiBold; color:Theme.accent }
                }
                RowLayout {
                    Copy { text:"Subject"; Layout.minimumWidth:60; Layout.maximumWidth:60 }
                    Field { id:subject; objectName:"thankYouSubject"; visible:mail.editing; placeholderText:"Subject"; maximumLength:240 }
                    Copy { visible:!mail.editing; text:mail.preview.subject || subject.text; color:Theme.text }
                }
                ColumnLayout {
                    Layout.fillWidth:true; spacing:8; visible:mail.editing
                    RowLayout {
                        Layout.fillWidth:true
                        Action {
                            text:mail.composing ? "Hide topics" : "Personalize"
                            selected:mail.composing
                            onClicked:{ mail.composing=!mail.composing; if (mail.composing) topic.forceActiveFocus() }
                        }
                        Copy { text: mail.options.length ? "From this interview  ·  "+mail.options.length+(mail.options.length===1 ? " suggested topic" : " suggested topics") : "Add one detail you discussed." }
                    }
                    ColumnLayout {
                        Layout.fillWidth:true; visible:mail.composing; spacing:6
                        Repeater {
                            model:mail.options
                            Action {
                                id: topicChoice
                                required property var modelData
                                required property int index
                                objectName:"thankYouTopic-"+index
                                Layout.fillWidth:true; Layout.minimumWidth:0
                                alignLeft:true
                                selected:topic.text===modelData.topic
                                TextMetrics { id: measure; text:topicChoice.modelData.topic+"    ·    "+topicChoice.modelData.source; font:topicChoice.font; elide:Text.ElideRight; elideWidth:Math.max(100,form.width-28) }
                                text:measure.elidedText
                                onClicked:topic.text=modelData.topic
                            }
                        }
                        RowLayout {
                            Field { id:topic; placeholderText:"how the team evaluates secondary deals"; maximumLength:165 }
                            Action { text:mail.custom ? "Insert at cursor" : "Use topic"; enabled:!!topic.text.trim(); onClicked:mail.applyTopic() }
                        }
                    }
                }
                TextArea {
                    id:message
                    objectName:"thankYouMessage"
                    visible:mail.editing
                    Layout.fillWidth:true; Layout.minimumWidth:0; Layout.minimumHeight:190
                    font.pixelSize:14; color:Theme.text; padding:14
                    textFormat:TextEdit.PlainText; wrapMode:TextEdit.Wrap; selectByMouse:true
                    onTextChanged: if (activeFocus && mail.visible) mail.custom=true
                    background: GlassEdge { radius:9; color:Theme.surface; border.color:message.activeFocus ? Theme.accent : Theme.line }
                }
                Rectangle {
                    visible:!mail.editing
                    Layout.fillWidth:true
                    implicitHeight:letter.implicitHeight+32
                    radius:9; color:Theme.surface
                    TextEdit {
                        id:letter
                        x:16; y:16; width:parent.width-32
                        text:mail.preview.body || message.text
                        selectByMouse:true; readOnly:true; textFormat:TextEdit.PlainText; wrapMode:TextEdit.Wrap
                        font.pixelSize:15; color:Theme.text
                    }
                }
                Copy {
                    visible:mail.editing && !mail.service.canSend
                    text: "Enable Gmail to send from Superday. Google will ask for send-only access alongside your Calendar permissions. Superday cannot read your inbox. You can also copy this draft."
                }
                Copy {
                    visible: mail.checking
                    color: Theme.warn
                    text: "Google may have received this message. Check the Sent folder in the account above. If it’s missing, wait for Gmail to sync before reopening the draft."
                }
                Copy {
                    visible: mail.sent
                    text: mail.task.sentAt ? "Accepted by Gmail on "+Qt.formatDateTime(new Date(mail.task.sentAt*1000),"MMM d, yyyy  ·  h:mm AP") : "Recorded as sent. This is not a delivery or read receipt."
                }
            }
        }
        Copy {
            visible: !!text
            text: mail.feedback || (mail.authenticating ? (mail.service.canSend
                ? "Gmail connected. Review your message before sending." : mail.service.status) : "")
            color: mail.sent || (!mail.feedback && mail.service.canSend) ? Theme.good : Theme.warn
        }
        Copy { visible:mail.authenticating && !!text; text:mail.service.warning; color:Theme.warn }
        Copy {
            visible: mail.reviewing && !mail.sending
            text: "Only the email shown above will be sent to this one recipient. No attachments."
            color:Theme.accent
        }
        Rule {}
        RowLayout {
            Layout.fillWidth:true
            visible: !mail.sending
            Action { text: mail.editing ? "Cancel" : "Close"; quiet:true; onClicked:mail.close() }
            Item { Layout.fillWidth:true }
            Action { visible:mail.editing; text:"Save and copy body"; onClicked:mail.save(true) }
            Action { visible:mail.editing; text:"Save draft"; onClicked:mail.save(false) }
            Action {
                visible:mail.editing
                enabled:!mail.service.busy
                text: mail.service.canSend ? "Review email" : "Enable Gmail"
                prominent:true
                onClicked:{
                    if (mail.service.canSend) mail.review()
                    else {
                        mail.feedback=""
                        mail.authenticating=true
                        mail.service.signIn(mail.service.canCreate,true)
                    }
                }
            }
            Action {
                visible:mail.reviewing; text:"Back to editing"
                onClicked:{ mail.service.discardMailReview(); mail.preview={}; mail.feedback="" }
            }
            Action {
                visible:mail.reviewing; enabled:!armSend.running && !mail.service.busy && mail.service.canSend
                text:"Send via Gmail"; prominent:true
                onClicked:{
                    if (!mail.service.sendReviewed(mail.preview.attempt)) {
                        mail.feedback=mail.service.status
                        mail.preview={}
                    }
                }
            }
            Action { visible: mail.checking; text:"Checked, not sent · Reopen"; enabled:!mail.service.busy; onClicked:mail.resolve(false) }
            Action { visible: mail.checking; text:"I found it in Sent"; enabled:!mail.service.busy; onClicked:mail.resolve(true) }
        }
    }
}
