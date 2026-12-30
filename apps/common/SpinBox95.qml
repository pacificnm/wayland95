import QtQuick

// A Win95 spin box: a number field with small up/down arrow buttons.
// Type a number, click the arrows, or use the Up/Down keys.
FocusScope {
    id: spin

    property int value: 0
    property int from: 0
    property int to: 99
    signal valueModified(int value)

    implicitWidth: 60
    implicitHeight: 21

    function setValue(v) {
        v = Math.max(from, Math.min(to, Math.round(v)));
        if (v !== value) {
            value = v;
            valueModified(v);
        }
        field.text = String(value);
    }
    onValueChanged: if (!field.input.activeFocus) field.text = String(value)

    TextField95 {
        id: field
        width: parent.width - arrows.width
        height: parent.height
        text: String(spin.value)
        focus: true
        input.validator: IntValidator { bottom: spin.from; top: spin.to }
        input.horizontalAlignment: TextInput.AlignRight
        onAccepted: spin.setValue(parseInt(text) || spin.from)
        Connections {
            target: field.input
            function onActiveFocusChanged() {
                if (!field.input.activeFocus)
                    spin.setValue(parseInt(field.text) || spin.from);
            }
        }
        Keys.onUpPressed: spin.setValue(spin.value + 1)
        Keys.onDownPressed: spin.setValue(spin.value - 1)
    }

    SpinArrows95 {
        id: arrows
        anchors.right: parent.right
        height: parent.height
        onStepped: (by) => spin.setValue(spin.value + by)
    }
}
