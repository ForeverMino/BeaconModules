import QtQuick
import QtQuick.Controls.Basic
import BeaconModules
import "qml/Notes"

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