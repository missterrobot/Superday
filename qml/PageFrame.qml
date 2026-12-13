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
    contentHeight: column.implicitHeight + column.y + Theme.pagePad
    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

    ColumnLayout {
        id: column
        width: Math.max(0, Math.min(1120, page.width - Theme.pagePad * 2))
        x: (page.width - width) / 2
        y: 12
        spacing: 10

        PageHeading {
            title: page.title
            description: page.blurb
            Layout.fillWidth: true
        }
        ColumnLayout {
            id: body
            Layout.fillWidth: true
            spacing: Theme.sectionGap
        }
    }
}
