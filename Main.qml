import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import BeaconModules
import "qml/Notes"
import "qml/components"


ColumnLayout
{
    anchors.fill: parent
    spacing: 0
    property int activeModuleIndex: 0

    RowLayout
    {
        Text: "BEACON MODULES"

        BButton
        {
            text: "Notes"
            iconName: "notes"
            onClicked: activeModuleIndex = 0
        }

        BButton
        {
            text: "Tasks"
            iconName: "check"
            onClicked: activeModuleIndex = 1
        }
    }

    ApplicationWindow
    {

        id: root
        width: 1170
        height: 700
        minimumWidth: 200
        minimumHeight: 250
        visible: true
        title: qsTr("Beacon Modules")
        color: Theme.background

        NotesView { anchors.fill: parent }

    }
}