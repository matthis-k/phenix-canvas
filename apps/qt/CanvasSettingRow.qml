import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "SettingsSpacing.js" as SettingGap

// One setting of a tool with the control that suits its kind: toggle, choice,
// list, number, pressure range or color.
ColumnLayout {
    id:parameter
    required property var services
    required property string toolId
    required property var values
    // All settings of the tool: one can decide whether another applies.
    required property var siblings
    required property var modelData
    required property int index
    // Set on the last of the basic controls when more follow.
    property bool divided:false
    property var value:values[modelData.key]
    property var kind:modelData.kind
    Layout.fillWidth:true
    spacing:SettingGap.related
    Layout.bottomMargin:SettingGap.setting
    readonly property bool marked:(modelData.marks||[]).length>0
    readonly property bool angle:modelData.slider_style==="angle"
    readonly property bool valueInHeader:angle||marked
    visible:parameter.services.parameterVisible(parameter.modelData,parameter.values,parameter.siblings)
    RowLayout {
        visible:!parameter.services.isToggle(parameter.modelData)
        Layout.fillWidth:true
        spacing:SettingGap.inline
        Label {
            objectName:"full-label-"+parameter.modelData.key
            text:parameter.modelData.label
            Layout.minimumWidth:0
            Layout.fillWidth:true
            wrapMode:Text.Wrap
            font.weight:Font.Medium
            color:parameter.services.uiOnSurface
        }
        CanvasParameterHelp {services:parameter.services;description:parameter.modelData.description||"";descriptor:parameter.modelData;toolId:parameter.toolId;values:parameter.values}
        CanvasPaletteSelector {
            services:parameter.services
            visible:parameter.kind.type==="color"
            objectName:"full-color-palette-"+parameter.modelData.key
        }
        CanvasRailButton {
            services:parameter.services
            id:fullPalette
            visible:parameter.kind.type==="color"
            objectName:"full-palette-"+parameter.modelData.key
            glyph:parameter.services.glyphSet.add
            label:qsTr("More color options")
            implicitWidth:parameter.services.touchTarget;implicitHeight:parameter.services.touchTarget
            onClicked:parameter.services.openParameter(parameter.toolId,parameter.modelData,fullPalette,true)
        }
        Item {
            id:headerValueSlot
            objectName:"full-header-value-box-"+parameter.modelData.key
            visible:parameter.kind.type==="number"&&parameter.valueInHeader
            Layout.preferredWidth:Math.max(84, fullInput.implicitWidth)
            Layout.preferredHeight:fullInput.implicitHeight
            Layout.minimumHeight:fullInput.implicitHeight
        }
        Label {
            visible:parameter.kind.type==="range"
            text:parameter.kind.type==="range"?parameter.services.parameterLabel(parameter.modelData,parameter.value):""
            color:parameter.services.uiOnSurface; font.pixelSize:12
        }
    }
    RowLayout {
        visible:parameter.services.isToggle(parameter.modelData)
        Layout.fillWidth:true
        Label {
            Layout.fillWidth:true
            wrapMode:Text.WordWrap
            text:parameter.modelData.label
            color:parameter.services.uiOnSurface
        }
        CanvasParameterHelp {services:parameter.services;description:parameter.modelData.description||"";descriptor:parameter.modelData;toolId:parameter.toolId;values:parameter.values}
        Switch {
            objectName:"full-toggle-"+parameter.modelData.key
            checked:parameter.value===true
            Accessible.name:parameter.modelData.label
            onToggled:parameter.services.applyParameter(parameter.toolId,parameter.modelData.key,checked)
        }
    }
    Button {
        id:fullChoice
        objectName:"full-choice-"+parameter.modelData.key
        Layout.fillWidth:true
        visible:parameter.kind.type==="choice" && !parameter.services.isToggle(parameter.modelData) && !parameter.kind.icons
        text:parameter.services.parameterLabel(parameter.modelData,parameter.value)
        Accessible.name:parameter.modelData.label+": "+text
        contentItem:RowLayout {
            CanvasChoiceIcon{theme:parameter.services;visible:!!parameter.kind.icons;presentation:parameter.services.choiceIcon(parameter.modelData,parameter.value)}
            Label{Layout.fillWidth:true;elide:Text.ElideRight;text:fullChoice.text}
            CanvasToolIcon{theme:parameter.services;svg:parameter.services.glyphSet.smallDown}
        }
        // The existing parameter popup excludes canvas input across its entire extent.
        onClicked:parameter.services.openParameter(parameter.toolId,parameter.modelData,fullChoice,true)
    }
    GridLayout {
        objectName:"full-choice-grid-"+parameter.modelData.key
        visible:parameter.kind.type==="choice" && !!parameter.kind.icons
        Layout.fillWidth:true
        columns:SettingGap.choiceColumns((parameter.kind.choices||[]).length,width)
        columnSpacing:SettingGap.inline
        rowSpacing:SettingGap.inline
        uniformCellHeights:true
        Repeater {
            model:parameter.kind.icons?parameter.kind.choices:[]
            delegate:CanvasOptionCard {
                services:parameter.services
                required property var modelData
                required property int index
                objectName:"full-icon-choice-"+parameter.modelData.key+"-"+index
                text:modelData[0]
                presentation:parameter.kind.icons[index]
                checked:JSON.stringify(parameter.value)===JSON.stringify(modelData[1])
                onClicked:parameter.services.applyParameter(parameter.toolId,parameter.modelData.key,modelData[1])
            }
        }
    }
    CanvasSettingField {
        services:parameter.services
        id:numberListInput
        visible:parameter.kind.type==="number_list"
        objectName:"full-list-"+parameter.modelData.key
        Layout.fillWidth:true
        placeholderText:"Comma-separated values"
        selectByMouse:true
        Accessible.name:parameter.modelData.label
        readonly property string formatted:parameter.kind.type==="number_list" && parameter.value ? Array.from(parameter.value).join(", ") : ""
        Binding {target:numberListInput;property:"text";value:numberListInput.formatted;when:!numberListInput.activeFocus;restoreMode:Binding.RestoreNone}
        function submit(){
            if(!visible)return
            let parts=text.trim().length?text.split(/[,;\s]+/).filter(v=>v.length>0):[]
            let values=parts.map(v=>Number(v))
            if(values.length<=Number(parameter.kind.max_count)&&values.every(v=>Number.isFinite(v)&&v>=Number(parameter.kind.min)&&v<=Number(parameter.kind.max)))
                parameter.services.applyParameter(parameter.toolId,parameter.modelData.key,values)
            text=formatted
        }
        onAccepted:submit()
        onEditingFinished:submit()
    }
    RowLayout {
        visible:parameter.kind.type==="number"
        Layout.fillWidth:true
        spacing:SettingGap.inline
        Loader {
            active:parameter.modelData.slider_style==="angle"
            visible:active
            Layout.preferredWidth:parameter.services.touchTarget
            Layout.preferredHeight:parameter.services.touchTarget
            sourceComponent:GuideAngleDial {
                objectName:"full-inline-angle-"+parameter.modelData.key
                compact:true
                services:parameter.services
                descriptor:parameter.modelData
                value:Number(parameter.value)||0
                onEdited:next=>parameter.services.queueParameter(parameter.toolId,parameter.modelData.key,next)
                onFinished:parameter.services.flushParameter(parameter.toolId,parameter.modelData.key)
            }
        }
        Item { visible:parameter.modelData.slider_style==="angle"; Layout.fillWidth:true }
        CanvasStylusSlider {
            id:numeric
            visible:parameter.modelData.slider_style!=="angle"
            onPenMoved:t=>parameter.services.queueParameter(parameter.toolId,parameter.modelData.key,actual(t))
            onPenFinished:parameter.services.flushParameter(parameter.toolId,parameter.modelData.key)
            objectName:"full-slider-"+parameter.modelData.key
            Layout.fillWidth:true
            Layout.minimumWidth:60;Layout.preferredHeight:48
            leftPadding:7;rightPadding:7
            background:CanvasSemanticTrack {
                services:parameter.services
                objectName:"preview-track-"+parameter.modelData.key
                x:numeric.leftPadding+5;y:(numeric.height-height)/2
                width:numeric.availableWidth-10;height:36
                descriptor:parameter.modelData
                fraction:numeric.displayPosition;mirrored:numeric.mirrored;tickGroup:"full";focused:numeric.visualFocus
            }
            handle:Rectangle {
                x:numeric.leftPadding+(numeric.mirrored?1-numeric.displayPosition:numeric.displayPosition)*(numeric.availableWidth-width)
                y:(numeric.height-height)/2
                width:10;height:40;radius:3;color:"transparent"
            }
            focusPolicy:Qt.NoFocus
            Accessible.name:parameter.modelData.label
            property real lo:Number(parameter.kind.min ?? 0)
            property real hi:Number(parameter.kind.max ?? 1)
            readonly property real displayPosition:pressed?normalized(actual(value)):position
            function actual(t){return parameter.services.sliderValue(parameter.modelData,t)}
            function normalized(v){return parameter.services.sliderFraction(parameter.modelData,v)}
            from:0;to:1
            enabled:hi>lo
            value:normalized(Number(parameter.value)||0)
            function commitValue(){parameter.services.applyParameter(parameter.toolId,parameter.modelData.key,actual(value))}
            onMoved:parameter.services.queueParameter(parameter.toolId,parameter.modelData.key,actual(value))
            onPressedChanged:if(!pressed){
                parameter.services.flushParameter(parameter.toolId,parameter.modelData.key)
                if(visible&&Math.abs(actual(value)-Number(parameter.value))>0.000001)commitValue()
            }
        }
        Item {
            id:inlineValueSlot
            objectName:"full-value-box-"+parameter.modelData.key
            visible:!parameter.valueInHeader
            Layout.preferredWidth:Math.max(84, fullInput.implicitWidth)
            Layout.preferredHeight:fullInput.implicitHeight
            Layout.minimumHeight:fullInput.implicitHeight
        }
        CanvasSettingField {
            services:parameter.services
            id:fullInput
            // One editor, one draft, even when the presentation changes.
            parent:parameter.valueInHeader?headerValueSlot:inlineValueSlot
            anchors.fill:parent
            objectName:"full-input-"+parameter.modelData.key
            horizontalAlignment:Text.AlignRight
            inputMethodHints:Qt.ImhFormattedNumbersOnly
            unit:parameter.modelData.percentage?"%":parameter.angle?"°":""
            widthSample:parameter.modelData.percentage?"100.00":"−123.45"
            Accessible.name:parameter.modelData.label+(unit==="%"?" (percent)":unit==="°"?" (degrees)":"")
            readonly property string formatted:String(Number((Number(parameter.value)*(parameter.modelData.percentage?100:1)).toPrecision(5)))
            Binding {target:fullInput;property:"text";value:fullInput.formatted;when:!fullInput.activeFocus;restoreMode:Binding.RestoreNone}
            function submit(){
                if(!visible)return
                let v=text.trim().length?Number(text)/(parameter.modelData.percentage?100:1):NaN
                if(Number.isFinite(v)&&v>=numeric.lo&&v<=numeric.hi&&(!parameter.modelData.integer||Math.round(v)===v))
                    parameter.services.applyParameter(parameter.toolId,parameter.modelData.key,v)
                text=formatted
            }
            onAccepted:submit()
            onEditingFinished:submit()
        }
        CanvasRailButton {
            services:parameter.services
            id:fullAngleDial
            objectName:"full-angle-dial-"+parameter.modelData.key
            visible:parameter.modelData.slider_style==="angle"
            Layout.preferredWidth:parameter.services.touchTarget
            Layout.preferredHeight:parameter.services.touchTarget
            glyph:"M 12 3 A 9 9 0 1 1 11.99 3 M 12 12 V 4 M 12 12 L 18 17"
            label:qsTr("Open guide angle dial")
            onClicked:parameter.services.openParameter(parameter.toolId,parameter.modelData,fullAngleDial,true)
        }
    }
    Item {
        visible:parameter.kind.type==="number" && parameter.modelData.slider_style!=="angle" && (parameter.modelData.marks||[]).length>0
        objectName:"full-marks-"+parameter.modelData.key
        Layout.fillWidth:true
        Layout.preferredHeight:24
        Repeater {
            model:parameter.modelData.marks||[]
            delegate:Item {
                required property var modelData
                readonly property real position:numeric.normalized(Number(modelData[0]))
                x:numeric.leftPadding+5+position*(numeric.availableWidth-10)
                width:0;height:24
                Rectangle {x:-0.5;width:1;height:5;color:parameter.services.uiOnSurfaceVariant}
                Label {
                    y:6
                    x:Math.max(-parent.x,Math.min(-implicitWidth/2,parent.parent.width-parent.x-implicitWidth))
                    text:modelData[1]
                    // Keep all physical marks, thinning only captions in a narrow pane.
                    visible:parameter.modelData.slider_style!=="angle"||numeric.availableWidth>=350||Math.abs(Number(modelData[0]))%90===0
                    font.pixelSize:10;color:parameter.services.uiOnSurfaceVariant
                }
            }
        }
    }
    RowLayout {
        visible:parameter.kind.type==="range"
        Layout.fillWidth:true
        CanvasRange {
                id:rangeControl
                visible:parameter.kind.type==="range"
                services:parameter.services
                descriptor:parameter.modelData
                pair:parameter.value
                objectName:"full-range-"+parameter.modelData.key
                Layout.fillWidth:true
                Layout.preferredHeight:48
                onEdited:next=>parameter.services.queueParameter(parameter.toolId,parameter.modelData.key,next)
                onFinished:parameter.services.flushParameter(parameter.toolId,parameter.modelData.key)
            }
    }
    Flow {
        id:fullColorRow
        visible:parameter.kind.type==="color"
        Layout.fillWidth:true
        spacing:3
        objectName:"full-color-swatches-"+parameter.modelData.key
        readonly property var swatches:parameter.kind.type==="color"?parameter.services.paletteEntries(parameter.modelData):[]
        Repeater {
            model:fullColorRow.swatches
            delegate:ToolButton {
                id:fullSwatch
                required property var modelData
                required property int index
                objectName:"full-swatch-"+parameter.modelData.key+"-"+index
                width:parameter.services.touchTarget;height:parameter.services.touchTarget;focusPolicy:Qt.TabFocus
                Accessible.name:modelData[0]
                Accessible.checkable:true;Accessible.checked:selected
                readonly property bool selected:parameter.services.hex(modelData[1])===parameter.services.hex(parameter.value)
                background:Rectangle {
                    anchors.centerIn:parent;width:34;height:34;radius:5
                    color:parameter.services.rgb(fullSwatch.modelData[1])
                    border.color:fullSwatch.selected||fullSwatch.visualFocus?parameter.services.uiPrimary:parameter.services.uiOutline
                    border.width:fullSwatch.selected||fullSwatch.visualFocus?2:1
                }
                contentItem:Item {
                    CanvasToolIcon {
                        theme:parameter.services
                        anchors.centerIn:parent
                        visible:fullSwatch.selected
                        svg:parameter.services.glyphSet.check
                        ink:Number(fullSwatch.modelData[1][0])+Number(fullSwatch.modelData[1][1])+Number(fullSwatch.modelData[1][2])>480?"#182433":"white"
                    }
                }
                onClicked:parameter.services.applyParameter(parameter.toolId,parameter.modelData.key,modelData[1])
            }
        }
    }
    Rectangle {
        objectName:"brushBasicSettingsDivider-"+parameter.modelData.key
        visible:parameter.divided
        Layout.fillWidth:true
        Layout.topMargin:SettingGap.setting
        Layout.preferredHeight:1
        color:parameter.services.uiOutline
    }
}
