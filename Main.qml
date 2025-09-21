import FlowForge

import QtQuick
import QtQuick.Controls

ApplicationWindow {
    id: win
    visible: true
    width: 420; height: 680
    title: "FlowForge"

    // 1) фон задаём через background, а не отдельным Rectangle внутри
    background: Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0;  color: "#63D07A" }
            GradientStop { position: 0.42; color: "#1EB9C9" }
            GradientStop { position: 1.0;  color: "#1E62D0" }
        }
    }

    // ---- адаптивные ограничения ----
    readonly property real btnFrac: 0.56
    readonly property real btnMin: 200
    readonly property real btnMax: 360
    readonly property real btnSize: Math.max(btnMin, Math.min(btnMax, Math.min(width, height) * btnFrac))

    readonly property real fontMin: 18
    readonly property real fontMax: 46
    readonly property real fontPx:  Math.round(Math.max(fontMin, Math.min(fontMax, btnSize * 0.13)))

    // === Поле для JSON-конфига над кнопкой ===
    TextArea {
        id: cfgEditor
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
            margins: 16
        }
        height: Math.min(parent.height * 0.45, 300)
        wrapMode: TextArea.NoWrap
        selectByMouse: true
        readOnly: false
        font.family: "Monospace"
        font.pixelSize: 14
        placeholderText: ""
        // двусторонняя связка с App.configText
        text: App.configText
        onTextChanged: App.configText = text
    }

    // ===== круглая кнопка =====
    Item {
        id: enableBtn
        anchors.top: cfgEditor.bottom
        anchors.topMargin: 24
        anchors.horizontalCenter: parent.horizontalCenter
        width: btnSize; height: btnSize

        // тень
        Rectangle {
            anchors.centerIn: parent
            width: enableBtn.width * 1.08
            height: enableBtn.height * 1.08
            radius: width / 2
            color: "#2a000000"
        }
        // кнопка
        Rectangle {
            anchors.centerIn: parent
            width: enableBtn.width
            height: enableBtn.height
            radius: width / 2
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#4DC7FF" }
                GradientStop { position: 1.0; color: "#1E64D2" }
            }
            border.width: 1
            border.color: "#55ffffff"
        }
        // блик
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenterOffset: -enableBtn.height * 0.2
            width: enableBtn.width * 0.82
            height: enableBtn.height * 0.82
            radius: width / 2
            color: "#18ffffff"
        }

        // текст — добавим контур для читаемости
        Text {
            anchors.centerIn: parent
            width: parent.width * 0.82
            text: App.vpnEnabled ? "Disable\nFlowForge" : "Enable\nFlowForge"
            color: "white"
            style: Text.Outline
            styleColor: "#55000000"
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.WordWrap
            font.pixelSize: fontPx
        }

        property bool pressed: false
        transform: Scale { id: pressScale; origin.x: width/2; origin.y: height/2; xScale: 1.0; yScale: 1.0 }
        states: State { name: "down"; when: enableBtn.pressed
            PropertyChanges { target: pressScale; xScale: 0.98; yScale: 0.98 } }
        transitions: Transition { NumberAnimation { properties: "xScale,yScale"; duration: 120; easing.type: Easing.OutQuad } }

        TapHandler {
            acceptedButtons: Qt.LeftButton
            onPressedChanged: enableBtn.pressed = pressed
            onTapped: App.toggleEnable()
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }

        focus: true
        Keys.onReturnPressed: App.toggleEnable()
        Keys.onEnterPressed:  App.toggleEnable()
        Keys.onSpacePressed:  App.toggleEnable()
        Accessible.role: Accessible.Button
        Accessible.name: App.vpnEnabled ? "Disable FlowForge" : "Enable FlowForge"
    }
}
