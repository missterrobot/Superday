import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Flickable {
    id: page
    property string title: ""
    property string blurb: ""
    default property alias pageBody: body.data
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    contentWidth: width
    contentHeight: column.implicitHeight + Theme.pagePad
    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

    ColumnLayout {
        id: column
        width: page.width - Theme.pagePad * 2
        x: Theme.pagePad
        y: Theme.pagePad
        spacing: Theme.sectionGap

        Label {
            text: page.title
            color: Theme.text
            font.pixelSize: Theme.fontTitle
            font.bold: true
            Layout.fillWidth: true
        }
        Label {
            visible: page.blurb.length > 0
            text: page.blurb
            color: Theme.muted
            font.pixelSize: Theme.fontBody
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
        ColumnLayout {
            id: body
            Layout.fillWidth: true
            spacing: Theme.sectionGap
        }
    }
}
