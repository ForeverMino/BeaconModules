import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import BeaconModules

FocusScope {
    id: root

    // Prevent ambient LayoutMirroring from inverting the internal box layout
    LayoutMirroring.enabled: false
    LayoutMirroring.childrenInherit: true

    property alias text: input.text
    property alias cursorPosition: input.cursorPosition
    property string placeholderText: ""
    property var validator: null
    property var inputMethodHints: null
    property alias echoMode: input.echoMode
    property var horizontalAlignment: null
    property bool fullWidth: true
    property string suffix: ""
    property bool isNumeric: suffix.length > 0
    property bool isInteger: false
    // qmllint disable missing-property
    readonly property bool isRtl: Qt.application.layoutDirection === Qt.RightToLeft
    // qmllint enable missing-property

    function selectAll() {
        input.selectAll()
    }

    // Forward signals
    signal editingFinished()
    signal accepted()
    signal textEdited()

    Layout.fillWidth: fullWidth
    implicitWidth: 200 + Theme.shadowOffset
    implicitHeight: 44 + Theme.shadowOffset

    // Built-in Validators
    RegularExpressionValidator {
        id: doubleValidator
        regularExpression: /^[0-9]*\.?[0-9]*$/
    }

    RegularExpressionValidator {
        id: intValidator
        regularExpression: /^[0-9]*$/
    }

    // Hard drop shadow
    Rectangle {
        x: Theme.shadowOffset
        y: Theme.shadowOffset
        width: Math.max(0, root.width - Theme.shadowOffset)
        height: Math.max(0, root.height - Theme.shadowOffset)
        radius: Theme.radius
        color: Theme.shadow
    }

    // Input surface
    Rectangle {
        id: surface
        LayoutMirroring.enabled: false
        LayoutMirroring.childrenInherit: true

        width: Math.max(0, root.width - Theme.shadowOffset)
        height: Math.max(0, root.height - Theme.shadowOffset)
        radius: Theme.radius
        color: Theme.surface
        border.color: input.activeFocus ? Theme.accent : (Theme.isDarkMode ? "#0A0B0D" : Theme.border)
        border.width: Theme.borderWidth

        Behavior on color { ColorAnimation { duration: 200; easing.type: Easing.OutCubic } }
        Behavior on border.color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }

        Rectangle {
            visible: Theme.isDarkMode && !input.activeFocus
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: Theme.borderWidth + 1
            anchors.rightMargin: Theme.borderWidth + 1
            anchors.topMargin: Theme.borderWidth
            height: 1
            color: "#F2EFEA"
            opacity: 0.16
        }

        Rectangle {
            visible: Theme.isDarkMode && !input.activeFocus
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.leftMargin: Theme.borderWidth
            anchors.topMargin: Theme.borderWidth + 1
            anchors.bottomMargin: Theme.borderWidth + 1
            width: 1
            color: "#F2EFEA"
            opacity: 0.10
        }

        // Suffix label (always docked on visual RIGHT)
        Text {
            id: suffixLabel
            LayoutMirroring.enabled: false
            visible: root.suffix.length > 0
            text: root.suffix.toUpperCase()
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            font.family: Theme.fontHeading
            font.bold: true
            font.pixelSize: 11
            color: Theme.textSecondary

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.IBeamCursor
                onClicked: input.forceActiveFocus()
            }
        }

        // Dedicated custom placeholder item with smooth fade + gentle horizontal slide when typing
        Text {
            id: placeholderLabel
            LayoutMirroring.enabled: false
            readonly property bool shouldShowPlaceholder: input.text.length === 0 && !input.inputMethodComposing
            opacity: shouldShowPlaceholder ? (input.activeFocus ? 0.52 : 0.82) : 0.0
            visible: opacity > 0.01
            enabled: false
            text: root.placeholderText
            color: Theme.textSecondary
            font.family: Theme.fontBody
            font.pixelSize: 14
            verticalAlignment: Text.AlignVCenter
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            anchors.leftMargin: 12
            anchors.right: suffixLabel.visible ? suffixLabel.left : parent.right
            anchors.rightMargin: suffixLabel.visible ? 10 : 12

            Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

            transform: Translate {
                x: placeholderLabel.shouldShowPlaceholder ? 0 : (root.isRtl ? -4 : 4)
                Behavior on x { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
            }

            // Match TextField horizontal alignment cleanly
            horizontalAlignment: root.horizontalAlignment !== null
                                 ? root.horizontalAlignment
                                 : ((root.isNumeric || root.suffix.length > 0)
                                    ? Text.AlignLeft
                                    : (root.isRtl ? Text.AlignRight : Text.AlignLeft))
            elide: Text.ElideRight
        }

        TextField {
            id: input
            focus: true
            LayoutMirroring.enabled: false
            anchors.left: parent.left
            anchors.right: suffixLabel.visible ? suffixLabel.left : parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            padding: 0
            leftPadding: 12
            rightPadding: suffixLabel.visible ? 10 : 12
            topPadding: 0
            bottomPadding: 0
            verticalAlignment: TextInput.AlignVCenter

            // If numeric or has suffix: ALWAYS visual LEFT!
            // If normal text: visual RIGHT for RTL, visual LEFT for LTR!
            horizontalAlignment: root.horizontalAlignment !== null
                                 ? root.horizontalAlignment
                                 : ((root.isNumeric || root.suffix.length > 0)
                                    ? TextInput.AlignLeft
                                    : (root.isRtl ? TextInput.AlignRight : TextInput.AlignLeft))

            // Enforce numeric validator if isNumeric or suffix
            validator: root.validator !== null
                       ? root.validator
                       : ((root.isNumeric || root.suffix.length > 0)
                          ? (root.isInteger ? intValidator : doubleValidator)
                          : null)

            // Enforce mobile numpad keyboard hints
            inputMethodHints: root.inputMethodHints !== null
                              ? root.inputMethodHints
                              : ((root.isNumeric || root.suffix.length > 0)
                                 ? (root.isInteger ? Qt.ImhDigitsOnly : Qt.ImhFormattedNumbersOnly)
                                 : Qt.ImhNone)

            color: Theme.textPrimary
            selectionColor: Theme.accent
            selectedTextColor: "#FFFFFF"
            placeholderText: ""
            background: null
            font.family: Theme.fontBody
            font.pixelSize: 14
            selectByMouse: true
            cursorDelegate: Component { Item { width: 0; height: 0; visible: false } }

            BSmoothCaret {
                target: input
            }

            onEditingFinished: root.editingFinished()
            onAccepted: root.accepted()
            onTextEdited: root.textEdited()
        }
    }
}
