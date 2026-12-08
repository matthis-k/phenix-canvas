import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes
import "SidebarLayout.js" as SidebarLayout
import "SettingsSpacing.js" as SettingGap
import "ToolLabels.js" as ToolLabels

Rectangle {
    id: dock
    required property var services
    readonly property var adaptive:services.adaptive
    readonly property Item inspectorMount:settingsSlot
    readonly property Item utilityMount:sidebarUtilitySlot
    property Item compactAngleControl: null
    readonly property var familyLayouts:familyRail.layouts
    readonly property var settingsLayouts:settingsSlot.layouts
    component IconButton: CanvasRailButton {services:dock.adaptive}
    component PreviewTrack: CanvasStrokePreview {services:dock.adaptive}
    component ToolGlyph: CanvasToolIcon {theme:dock.adaptive}
    component ChoiceGlyph: CanvasChoiceIcon {}
    component SemanticTrack: CanvasSemanticTrack {services:dock.adaptive}
    component StylusSlider: CanvasStylusSlider {}
    component SidebarScrollView: CanvasScrollView {}
    component SidebarFlickable: CanvasFlickable {}
    objectName: "anchoredDock"
    z: 5
    x: adaptive.dockX>0.5?adaptive.width-width:0
    y:0
    readonly property bool fullHeight:true
    width:adaptive.compactRailWidth+adaptive.sidebarExtent+adaptive.sidebarResizeGutter
    height:adaptive.height
    color:adaptive.uiSurface
// Navigation taps do not own resize gestures. The dedicated grip owns
// its pointer from press through lift (including outside its hit target).
component SidebarGrip: MouseArea {
    id:grip
    property int polarity:1
    property string action:"Resize sidebar"
    property real startWidth:0
    property real startX:0
    property var samples:[]
    property real lastX:0
    property real floorWidth:0
    property bool canvasEdge:false
    // Once motion expires, a paused release falls back to the fitting stop.
    Timer {
        id:stopMotion
        interval:SidebarLayout.motionTimeout
        onTriggered:if(grip.tracking)grip.preview(grip.lastX,0)
    }
    // Position the ink independently from the wider input target.
    // Inner grips straddle their seam; the outer grip touches the canvas border.
    property real markerAnchor:0.5
    property color tint:dock.adaptive.uiFocus
    function pointerX(localX,localY) {
        return polarity*dock.adaptive.dockInward(mapToItem(dock.adaptive.contentItem,localX,localY).x)
    }
    function sample(x,time) {
        if(x===lastX)return
        samples=samples.filter(p=>time-p.time<=120).concat([{x:x,time:time}])
        lastX=x
    }
    height:56;width:22
    // Edge grips cross the center of the dock. A compact dial needs both
    // sides of its circle; give the dial's hit surface priority at overlap.
    containmentMask:QtObject {
        function contains(point: point): bool {
            if(point.x<0||point.x>=grip.width||point.y<0||point.y>=grip.height)return false
            if(grip.canvasEdge)return true
            const dial=dock.compactAngleControl
            if(!dial||!dial.visible)return true
            const p=dial.mapFromItem(grip,point.x,point.y)
            return p.x<0||p.x>=dial.width||p.y<0||p.y>=dial.height
        }
    }
    hoverEnabled:true
    preventStealing:true
    cursorShape:Qt.SplitHCursor
    activeFocusOnTab:true
    Accessible.role:Accessible.Slider
    Accessible.name:action
    Accessible.description:"Drag to resize. Use arrow keys to step between layouts."
    Keys.onLeftPressed:step(dock.adaptive.dockInward(-1)*polarity)
    Keys.onRightPressed:step(dock.adaptive.dockInward(1)*polarity)
    Keys.onEscapePressed:event=>{if(tracking)cancel();else event.accepted=false}
    function step(direction){
        if(dock.adaptive.sidebarResizing)return
        const stops=dock.adaptive.sidebarLayouts.map(v=>v.minimum)
            .filter(w=>w>=floorWidth&&w<=dock.adaptive.sidebarCapacity)
        if(direction<0)stops.reverse()
        const next=stops.find(w=>direction>0?w>dock.adaptive.sidebarExtent:w<dock.adaptive.sidebarExtent)
        if(next!==undefined){
            if(next===0)dock.adaptive.closeSidebarUtility()
            dock.adaptive.resizeSidebar(next)
        }
    }
    property bool tracking:false
    function begin(localX,localY){
        if(dock.adaptive.sidebarResizing)return
        forceActiveFocus()
        startWidth=dock.adaptive.sidebarExtent
        startX=pointerX(localX,localY)
        lastX=startX
        samples=[{x:startX,time:Date.now()}]
        tracking=true
        dock.adaptive.beginResize()
    }
    function requestedWidth(x) {
        return Math.max(floorWidth,startWidth+x-startX)
    }
    function preview(x,velocity) {
        dock.adaptive.previewResize(requestedWidth(x),velocity)
    }
    function advance(localX,localY){
        if(!tracking)return
        const x=pointerX(localX,localY)
        if(x===lastX)return
        const now=Date.now()
        sample(x,now)
        preview(x,SidebarLayout.velocity(samples,x,now))
        stopMotion.restart()
    }
    function end(localX,localY){
        if(!tracking)return
        tracking=false
        stopMotion.stop()
        const x=pointerX(localX,localY)
        // The release itself isn't evidence of motion after a pause.
        const v=SidebarLayout.velocity(samples,x,Date.now())
        dock.adaptive.finishSidebarResize(requestedWidth(x),v)
    }
    function cancel(){
        if(!tracking)return
        tracking=false
        stopMotion.stop()
        dock.adaptive.cancelResize()
    }
    onPressed:mouse=>begin(mouse.x,mouse.y)
    onPositionChanged:mouse=>{if(pressed)advance(mouse.x,mouse.y)}
    onReleased:mouse=>end(mouse.x,mouse.y)
    onCanceled:cancel()
    MultiPointTouchArea {
        anchors.fill:parent
        containmentMask:grip.containmentMask
        mouseEnabled:false
        maximumTouchPoints:1
        onPressed:points=>{if(points.length)grip.begin(points[0].x,points[0].y)}
        onUpdated:points=>{if(points.length)grip.advance(points[0].x,points[0].y)}
        onReleased:points=>{if(points.length)grip.end(points[0].x,points[0].y)}
        onCanceled:grip.cancel()
        onGestureStarted:gesture=>gesture.grab()
    }
    DragHandler {
        id:penDrag
        enabled:grip.canvasEdge
        target:null
        acceptedDevices:PointerDevice.Stylus|PointerDevice.Airbrush
        acceptedPointerTypes:PointerDevice.Pen|PointerDevice.Eraser
        yAxis.enabled:false
        property point lastPosition
        property bool ownsResize:false
        onActiveChanged:{
            if(active){
                if(grip.tracking)return
                const start=centroid.pressPosition
                lastPosition=centroid.position
                grip.begin(start.x,start.y)
                ownsResize=grip.tracking
                if(ownsResize)grip.advance(lastPosition.x,lastPosition.y)
            }else if(ownsResize){
                ownsResize=false
                grip.end(lastPosition.x,lastPosition.y)
            }
        }
        onCentroidChanged:if(active&&ownsResize){
            lastPosition=centroid.position
            grip.advance(lastPosition.x,lastPosition.y)
        }
    }
    Rectangle {
        objectName:grip.objectName+"Marker"
        anchors.verticalCenter:parent.verticalCenter
        x:Math.round((grip.width-width)*grip.markerAnchor)
        width:grip.tracking||grip.containsMouse||grip.activeFocus?5:3
        height:36;radius:width/2;color:grip.tint
        opacity:parent.tracking||parent.containsMouse||parent.activeFocus?1:0.72
    }
}
    Rectangle {
        x:adaptive.dockX>0.5?dock.width-width:0
        width:adaptive.compactRailWidth
        height:parent.height
        color:adaptive.uiContainer
    }
    Rectangle {
        visible:settingsSlot.visible
        x:dockContent.x+settingsSlot.x
        width:settingsSlot.panelWidth
        height:dock.height
        color:adaptive.uiSurface
    }
    GridLayout {
        id: dockContent
        anchors.fill:parent
        anchors.leftMargin:adaptive.dockX>0.5?adaptive.sidebarResizeGutter:0
        anchors.rightMargin:adaptive.dockX>0.5?0:adaptive.sidebarResizeGutter
        // System insets protect controls; chrome itself reaches the edge.
        anchors.topMargin:adaptive.safeMargin
        anchors.bottomMargin:adaptive.safeBottomMargin
        columns:3
        layoutDirection:adaptive.dockX>0.5?Qt.RightToLeft:Qt.LeftToRight
        columnSpacing:0;rowSpacing:3
        GridLayout {
            objectName:"mainToolRail"
            Layout.row:adaptive.sideDock?0:2
            Layout.column:0
            columns:adaptive.sideDock?1:9
            columnSpacing:2;rowSpacing:2
            Layout.alignment:Qt.AlignTop
            Layout.fillHeight:dock.fullHeight
            Layout.minimumWidth:adaptive.compactRailWidth
            Layout.preferredWidth:adaptive.compactRailWidth
            Layout.maximumWidth:adaptive.compactRailWidth
            IconButton {
                visible: true
                objectName:"notebooksActionsButton"
                stackedVariantLabel:true
                compactRootLabel:true
                implicitHeight:56
                padding:2
                label:qsTr("Notebook")
                glyph: adaptive.glyphs.notebook
                checked:adaptive.notebookOpen
                ToolTip.visible:Qt.platform.os!=="android"&&hovered&&!down&&!checked
                onClicked:adaptive.toggleNotebook()
            }
            IconButton {
                visible: true
                objectName: "allToolsButton"
                stackedVariantLabel:true
                compactRootLabel:true
                implicitHeight:56
                padding:2
                label:qsTr("Tools")
                glyph: adaptive.glyphs.allTools
                checked:adaptive.toolLibraryOpen
                ToolTip.visible:Qt.platform.os!=="android"&&hovered&&!down&&!checked
                onClicked:adaptive.toggleToolLibrary()
            }
            IconButton {
                objectName:"colorsSidebarButton"
                stackedVariantLabel:true
                compactRootLabel:true
                implicitHeight:56
                padding:2
                label:"Colors"
                glyph:adaptive.glyphs.palette
                checked:adaptive.colorsOpen
                onClicked:adaptive.toggleColors()
            }
            SidebarScrollView {
                id:rootRailScroll
                visible: true
                Layout.preferredWidth:adaptive.sideDock?adaptive.touchTarget+4:Math.min(Math.max(adaptive.touchTarget,adaptive.width-350),toolRow.implicitWidth)
                Layout.preferredHeight:adaptive.sideDock?Math.max(adaptive.touchTarget,toolRow.implicitHeight):adaptive.touchTarget
                Layout.minimumHeight:adaptive.touchTarget
                Layout.fillHeight:dock.fullHeight
                clip: true
                Binding {target:rootRailScroll.contentItem;property:"flickableDirection";value:adaptive.sideDock?Flickable.VerticalFlick:Flickable.HorizontalFlick}


                Grid {
                    id: toolRow
                    columns:adaptive.sideDock?1:Math.max(1,adaptive.dockTools().length)
                    spacing: 2
                    Repeater {
                        model: adaptive.dockTools()
                        delegate: Row {
                            id: toolSlot
                            required property var modelData
                            spacing: 0
                            IconButton {
                                id: dockToolButton
                                objectName: "dockTool-"+toolSlot.modelData.id
                                // The root uses the remembered tool's sharp vector
                                // glyph just like the child rail; the corner cue
                                // and group caption distinguish expandable families.
                                readonly property var branch:adaptive.branchState(adaptive.dockKey(toolSlot.modelData))
                                readonly property var remembered:adaptive.rememberedMember(toolSlot.modelData,branch)
                                readonly property var recalled:hasVariants&&!checked
                                    ? adaptive.recalledDockMember(toolSlot.modelData,branch) : null
                                glyph:remembered.icon||""
                                glyphColorSample:remembered.icon_color_sample||""
                                label: adaptive.dockMembers(toolSlot.modelData).length>1
                                    ? (toolSlot.modelData.group.compact_label||toolSlot.modelData.group.label)
                                    : ToolLabels.name(toolSlot.modelData)
                                padding:2
                                stackedVariantLabel:true
                                compactRootLabel:true
                                implicitHeight:56
                                checked: toolSlot.modelData.directShortcut ? adaptive.activeTool===toolSlot.modelData.id
                                    : adaptive.dockKey(adaptive.activeToolDescriptor)===adaptive.dockKey(toolSlot.modelData)
                                hasVariants:adaptive.dockMembers(toolSlot.modelData).length>1
                                toolColor:adaptive.toolColor(remembered.id,adaptive.colorRevision)
                                Accessible.description:(hasVariants
                                    ? (recalled
                                       ? qsTr("Tap to select %1 and show tools").arg(recalled.label)
                                       : qsTr("Tap to show or hide tools"))
                                    : qsTr("Tap to activate"))
                                    +(remembered.menu?qsTr("; hold for settings"):"")
                                    +(toolColor?qsTr("; color %1").arg(adaptive.hex(toolColor)):"")
                                onClicked: adaptive.selectDockRoot(toolSlot.modelData)
                                onPressAndHold: adaptive.toggleDockSettings(toolSlot.modelData,true,true)
                            }
                        }
                    }
                }
            }
            IconButton {
                visible:true;objectName:"fingerDrawButton";checkable:true;checked:adaptive.fingerDrawing
                glyph:adaptive.glyphs.panHand
                label:"Finger drawing";Accessible.role:Accessible.CheckBox
                onClicked:{adaptive.setFingerDrawing(checked);adaptive.returnFocus()}
            }
            IconButton {
                objectName:"appSettingsSidebarButton"
                label:"App settings"
                glyph:adaptive.glyphs.adjustments
                checked:adaptive.appSettingsOpen
                ToolTip.visible:Qt.platform.os!=="android"&&hovered&&!down&&!checked
                onClicked:adaptive.toggleAppSettings()
            }
            IconButton {visible:adaptive.width>=400;label:"Undo";enabled:adaptive.canUndo;glyph:adaptive.glyphs.undo;onClicked:{adaptive.undo();adaptive.returnFocus()}}
            IconButton {visible:adaptive.width>=400;label:"Redo";enabled:adaptive.canRedo;glyph:adaptive.glyphs.redo;onClicked:{adaptive.redo();adaptive.returnFocus()}}

        }
        SidebarScrollView {
            id:familyRail
            objectName:"toolFamilyRail"
            readonly property var layouts:[{mode:"family",minimum:adaptive.familyRailWidth}]
            Layout.row:adaptive.sideDock?0:1
            Layout.column:adaptive.sideDock?1:0
            visible:adaptive.familyVisible && adaptive.familyMembers.length>1
            Layout.alignment:Qt.AlignTop
            Layout.fillHeight:dock.fullHeight
            Layout.minimumWidth:adaptive.familyRailWidth
            Layout.preferredWidth:adaptive.familyRailWidth
            Layout.maximumWidth:adaptive.familyRailWidth
            Layout.preferredHeight:adaptive.touchTarget
            Layout.minimumHeight:adaptive.touchTarget
            clip:true
            contentWidth:familyTools.implicitWidth
            contentHeight:familyTools.implicitHeight
            Binding {target:familyRail.contentItem;property:"flickableDirection";value:adaptive.sideDock?Flickable.VerticalFlick:Flickable.HorizontalFlick}


            Grid {
                id:familyTools
                columns:adaptive.sideDock?1:Math.max(1,adaptive.familyMembers.length)
                spacing:2
                Repeater {
                    model:adaptive.familyMembers
                    delegate:IconButton {
                        required property var modelData
                        objectName:"familyTool-"+modelData.id
                        width:adaptive.familyTileWidth
                        height:adaptive.familyTileHeight
                        // Reserve predictable caption height inside the
                        // full rectangular selection/touch target.
                        padding:2
                        stackedVariantLabel:true
                        glyph:modelData.icon||""
                        glyphColorSample:modelData.icon_color_sample||""
                        label:adaptive.familyLabel(modelData)
                        checked:adaptive.activeFamilyMember(modelData)
                        toolColor:adaptive.toolColor(modelData.id,adaptive.colorRevision)
                        Accessible.description:"Tap to select; hold to toggle settings"
                        onClicked:adaptive.activateFamily(modelData)
                        onPressAndHold:adaptive.toggleDockSettings(adaptive.preferredVariant(modelData),false,true)
                    }
                }
            }
        }
        Item {
            id:settingsSlot
            objectName:"dockSettingsContainer"
            readonly property var layouts:[
                {mode:"quick",minimum:adaptive.contextualInspector
                    ? Math.max(compactPanel.railWidth,Math.min(276,adaptive.sidebarCapacity-adaptive.familyInset))
                    : compactPanel.railWidth},
                {mode:"full",minimum:adaptive.preferredSettingsWidth(adaptive.quickMenu)}
            ]
            Layout.row:0;Layout.column:2;Layout.fillHeight:true
            readonly property bool compactWanted:adaptive.settingsVisible && !adaptive.inspectorShown
            readonly property real panelWidth:Math.max(0,adaptive.sidebarExtent-(familyRail.visible?adaptive.familyRailWidth:0))
            visible:compactWanted||adaptive.inspectorShown
            Layout.minimumWidth:panelWidth;Layout.preferredWidth:panelWidth;Layout.maximumWidth:panelWidth
            GridLayout {
            id:compactPanel
            objectName:"compactSettingsPanel"
            anchors.fill:parent
            visible:settingsSlot.compactWanted
            columns:1
            columnSpacing:2;rowSpacing:2
            readonly property real railWidth:adaptive.compactRailWidth
            SidebarScrollView {
            id:quickScroll
            objectName:"quickSettingsScroll"
            Layout.row:adaptive.sideDock?1:0
            Layout.column:0
            Layout.preferredWidth:settingsSlot.panelWidth
            Layout.fillWidth:true
            Layout.preferredHeight:adaptive.touchTarget
            Layout.minimumHeight:adaptive.touchTarget
            Layout.fillHeight:dock.fullHeight
            contentWidth:availableWidth
            contentHeight:quickRow.implicitHeight
            clip: true


            Column {
                id: quickRow
                anchors.horizontalCenter:parent.horizontalCenter
                objectName:"quickSettingsFlow"
                spacing:SettingGap.setting
                function paletteSpace(){
                    let used=0
                    for(let child of children){
                        if(child===quickPalette)break
                        if(child.visible&&child.height>0)used+=child.height+spacing
                    }
                    return Math.max(adaptive.touchTarget*2,quickScroll.availableHeight-used)
                }
                PreviewTrack {
                    objectName:"compact-live-stroke"
                    sample:true;sampleHeight:adaptive.touchTarget;toolId:adaptive.activeTool;vertical:adaptive.sideDock
                    width:adaptive.sideDock?adaptive.touchTarget:112
                    height:adaptive.sideDock?76:adaptive.touchTarget
                    visible:rendered.length>0
                    // A hidden unsupported sample must still be probed
                    // when the tool changes, without occupying rail space.
                    previewEnabled:compactPanel.visible
                    values:adaptive.quickMenu.panel?adaptive.quickMenu.panel.values:({})
                }
                Repeater {
                    model: adaptive.quickParameters
                    delegate: Column {
                        id:quickEntry
                        required property var modelData
                        property var descriptor:modelData
                        property bool segmented:descriptor.kind.type==="choice" && !adaptive.isToggle(descriptor) && descriptor.kind.choices.length>=2 && descriptor.kind.choices.length<=3
                        readonly property bool angle:descriptor.kind.type==="number" && descriptor.slider_style==="angle"
                        readonly property bool fontSize:descriptor.slider_style==="font_size"
                        readonly property bool direct: descriptor.kind.type==="number" && !descriptor.integer &&
                            (fontSize || (adaptive.sideDock && (descriptor.key==="width" || descriptor.key==="opacity")))
                        width:segmented?(adaptive.sideDock?adaptive.touchTarget:adaptive.touchTarget*descriptor.kind.choices.length):adaptive.sideDock?adaptive.touchTarget:quickDockButton.implicitWidth
                        spacing:SettingGap.related
                        Rectangle {
                            objectName:"quick-segments-"+quickEntry.descriptor.key
                            visible:quickEntry.segmented
                            width:quickEntry.width
                            height:segmentLayout.implicitHeight+4
                            radius:8;color:adaptive.uiContainer;border.color:adaptive.uiOutline
                            Grid {
                                id:segmentLayout
                                x:2;y:2
                                columns:adaptive.sideDock?1:quickEntry.descriptor.kind.choices.length
                                spacing:0
                                Repeater {
                                    model:quickEntry.segmented?quickEntry.descriptor.kind.choices:[]
                                    delegate:ToolButton {
                                        id:segment
                                        required property var modelData
                                        required property int index
                                        objectName:"quick-segment-"+quickEntry.descriptor.key+"-"+index
                                        width:adaptive.sideDock?quickEntry.width-4:(quickEntry.width-4)/segmentLayout.columns
                                        height:adaptive.touchTarget
                                        // Selection is owned by the parameter value. Do not
                                        // allow a second click on the chosen segment to toggle it off.
                                        checkable:false
                                        checked:JSON.stringify(adaptive.quickValues[quickEntry.descriptor.key])===JSON.stringify(modelData[1])
                                        Accessible.checkable:true
                                        Accessible.checked:checked
                                        Accessible.name:quickEntry.descriptor.label+": "+modelData[0]
                                        focusPolicy:Qt.NoFocus
                                        background:Rectangle{
                                            radius:6;color:segment.checked?adaptive.uiSelected:"transparent"
                                            border.width:segment.checked?1:0;border.color:adaptive.uiFocus
                                        }
                                        contentItem:Column{
                                            spacing:1
                                            ChoiceGlyph{
                                                anchors.horizontalCenter:parent.horizontalCenter
                                                visible:!!quickEntry.descriptor.kind.icons
                                                presentation:adaptive.choiceIcon(quickEntry.descriptor,segment.modelData[1])
                                                width:22;height:22
                                            }
                                            Label{
                                                width:parent.width
                                                text:quickEntry.descriptor.compact?.choices?.[segment.index] || segment.modelData[0]
                                                color:adaptive.uiOnSurface;font.pixelSize:9
                                                wrapMode:Text.WordWrap;maximumLineCount:2;elide:Text.ElideRight
                                                horizontalAlignment:Text.AlignHCenter
                                            }
                                        }
                                        onClicked:adaptive.applyParameter(adaptive.activeTool,quickEntry.descriptor.key,modelData[1])
                                    }
                                }
                            }
                        }
                        ToolButton {
                        property var modelData:quickEntry.descriptor
                        id: quickDockButton
                        readonly property string shortCaption:modelData.compact?.label || modelData.label
                        readonly property string shortUnit:modelData.compact?.unit || ""
                        visible:!quickEntry.segmented
                        width:quickEntry.width
                        implicitHeight:quickEntry.angle?adaptive.touchTarget:quickEntry.direct?40:adaptive.touchTarget
                        focusPolicy:Qt.TabFocus
                        objectName: "quick-"+modelData.key
                        text: modelData.kind.type==="color" ? "" : toggle?shortCaption:adaptive.quickLabel(modelData)+shortUnit
                        readonly property bool toggle:adaptive.isToggle(modelData)
                        checked:toggle&&adaptive.quickValues[modelData.key]===true
                        Accessible.checkable:toggle
                        Accessible.checked:checked
                        Accessible.name:quickEntry.angle?qsTr("Open guide angle dial"):(modelData.label+": "+adaptive.quickLabel(modelData)+shortUnit)
                        icon.color: "transparent"
                        property bool iconChoice:!!modelData.kind.icons
                        implicitWidth:adaptive.sideDock||iconChoice?adaptive.touchTarget:modelData.kind.type==="color"?64:Math.max(60,Math.ceil(adaptive.measureLabel(text))+36)
                        contentItem: Item {
                            Row {
                                visible:!quickDockButton.iconChoice
                                anchors.horizontalCenter:parent.horizontalCenter
                                anchors.verticalCenter:parent.verticalCenter
                                anchors.verticalCenterOffset:quickEntry.direct&&adaptive.sideDock?4:0
                                spacing:SettingGap.related
                                ToolGlyph {svg: quickDockButton.modelData.icon || ""; visible: quickDockButton.modelData.kind.type!=="color" && !quickEntry.direct && !adaptive.sideDock}
                                Rectangle {visible: quickDockButton.modelData.kind.type==="color";width:26;height:26;radius:13;border.color:"#bcc5cf";color:adaptive.rgb(adaptive.quickValues[quickDockButton.modelData.key])}
                                Label {objectName:"quick-caption-"+quickDockButton.modelData.key;anchors.verticalCenter:parent.verticalCenter;visible:quickDockButton.modelData.kind.type!=="color";width:adaptive.sideDock?adaptive.touchTarget-8:Math.max(24,quickDockButton.implicitWidth-36);horizontalAlignment:Text.AlignHCenter;wrapMode:Text.WordWrap;maximumLineCount:2;elide:Text.ElideRight;text:quickDockButton.toggle?quickDockButton.text:(quickDockButton.modelData.kind.type==="number"?(quickDockButton.modelData.slider_style==="width"?qsTr("Size"):quickDockButton.modelData.slider_style==="opacity"?qsTr("Opacity"):quickEntry.angle?qsTr("Angle") + " ›":quickDockButton.shortCaption)+"\n":"")+(quickEntry.angle?Number((compactDial.item?.displayAngle ?? directSlider.current).toFixed(1))+"°":adaptive.quickLabel(quickDockButton.modelData,quickEntry.direct&&directSlider.pressed?directSlider.actual(directSlider.value):undefined)+quickDockButton.shortUnit);font.pixelSize:quickEntry.angle?10:quickEntry.direct?12:10;color:adaptive.uiOnSurface}
                                ToolGlyph {visible:quickDockButton.modelData.kind.type==="color" && !adaptive.sideDock;svg:adaptive.glyphs.smallDown}
                            }
                            ChoiceGlyph {
                                anchors.centerIn:parent
                                visible:quickDockButton.iconChoice
                                presentation:quickDockButton.iconChoice?adaptive.choiceIcon(quickDockButton.modelData,adaptive.quickValues[quickDockButton.modelData.key]):null
                            }
                        }
                        ToolTip.text:Accessible.name
                        ToolTip.visible:visible && hovered && !pressed && Qt.platform.os!=="android"
                        onClicked:{
                            if(toggle)adaptive.applyParameter(adaptive.activeTool,modelData.key,adaptive.quickValues[modelData.key]!==true)
                            else if(iconChoice)adaptive.cycleChoice(modelData,1)
                            else adaptive.openParameter(adaptive.activeTool,modelData,quickDockButton,false)
                        }
                        onPressAndHold:if(iconChoice)adaptive.openParameter(adaptive.activeTool,modelData,quickDockButton,false)
                        DragHandler {
                            enabled:quickDockButton.iconChoice
                            target:null
                            xAxis.enabled:adaptive.sideDock
                            yAxis.enabled:!adaptive.sideDock
                            property real distance:0
                            onActiveTranslationChanged:if(active)distance=adaptive.sideDock?activeTranslation.x:activeTranslation.y
                            onActiveChanged:{
                                if(active)distance=0
                                else if(Math.abs(distance)>12)adaptive.cycleChoice(quickDockButton.modelData,distance>0?1:-1)
                            }
                        }
                        }
                        Loader {
                            id:compactDial
                            active:quickEntry.angle
                            visible:active
                            width:Math.min(quickEntry.width,adaptive.touchTarget)
                            height:width
                            anchors.horizontalCenter:parent.horizontalCenter
                            sourceComponent:GuideAngleDial {
                                id:angleControl
                                Component.onCompleted:dock.compactAngleControl=angleControl
                                Component.onDestruction:if(dock.compactAngleControl===angleControl)dock.compactAngleControl=null
                                objectName:"direct-"+quickEntry.descriptor.key
                                compact:true
                                services:adaptive
                                descriptor:quickEntry.descriptor
                                value:Number(adaptive.quickValues[quickEntry.descriptor.key])||0
                                onEdited:next=>adaptive.queueParameter(adaptive.activeTool,quickEntry.descriptor.key,next)
                                onFinished:adaptive.flushParameter(adaptive.activeTool,quickEntry.descriptor.key)
                            }
                        }
                        StylusSlider {
                            id:directSlider
                            penInset:10
                            onPenMoved:t=>adaptive.queueParameter(adaptive.activeTool,quickEntry.descriptor.key,actual(t))
                            onPenFinished:adaptive.flushParameter(adaptive.activeTool,quickEntry.descriptor.key)
                            objectName:quickEntry.direct ? "direct-"+quickEntry.descriptor.key : ""
                            visible:quickEntry.direct
                            anchors.horizontalCenter:parent.horizontalCenter
                            width:adaptive.sideDock?adaptive.touchTarget:quickEntry.width
                            height:adaptive.sideDock?104:adaptive.touchTarget
                            padding:0
                            focusPolicy:Qt.TabFocus
                            orientation:adaptive.sideDock?Qt.Vertical:Qt.Horizontal
                            background:SemanticTrack {
                                objectName:"direct-preview-"+quickEntry.descriptor.key
                                x:adaptive.sideDock?(directSlider.width-width)/2:10
                                y:adaptive.sideDock?10:(directSlider.height-height)/2
                                width:adaptive.sideDock?30:directSlider.width-20
                                height:adaptive.sideDock?directSlider.height-20:30
                                descriptor:quickEntry.descriptor
                                vertical:adaptive.sideDock;mirrored:directSlider.mirrored;fraction:directSlider.displayPosition;tickGroup:"compact";focused:directSlider.visualFocus
                            }
                            handle:Rectangle {
                                x:adaptive.sideDock?(directSlider.width-width)/2:6+(directSlider.mirrored?1-directSlider.displayPosition:directSlider.displayPosition)*(directSlider.width-12-width)
                                y:adaptive.sideDock?6+(1-directSlider.displayPosition)*(directSlider.height-12-height):(directSlider.height-height)/2
                                width:adaptive.sideDock?38:8;height:adaptive.sideDock?8:38;radius:3
                                color:"transparent"
                            }
                            from:0;to:1
                            Accessible.name:quickEntry.descriptor.label
                            property real current:Number(adaptive.quickValues[quickEntry.descriptor.key])||0
                            readonly property real displayPosition:pressed?normalized(actual(value)):position
                            function actual(t){return adaptive.sliderValue(quickEntry.descriptor,t)}
                            function normalized(v){return adaptive.sliderFraction(quickEntry.descriptor,v)}
                            value:normalized(current)
                            function commitValue(){adaptive.applyParameter(adaptive.activeTool,quickEntry.descriptor.key,actual(value))}
                            onMoved:adaptive.queueParameter(adaptive.activeTool,quickEntry.descriptor.key,actual(value))
                            onPressedChanged:if(!pressed){
                                adaptive.flushParameter(adaptive.activeTool,quickEntry.descriptor.key)
                                if(!quickEntry.fontSize && Math.abs(actual(value)-current)>0.00001)commitValue()
                            }
                        }
                    }
                }
                                Repeater {
                    model: adaptive.pendingActions
                    delegate: Button {
                        required property var modelData
                        text:modelData.label
                        width:adaptive.sideDock?adaptive.touchTarget:implicitWidth
                        height:adaptive.touchTarget
                        contentItem:Label{text:modelData.label;wrapMode:Text.WordWrap;maximumLineCount:2;elide:Text.ElideRight;horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter;font.pixelSize:11}
                        onClicked:adaptive.invokeToolAction(adaptive.activeTool,modelData)
                    }
                }
            GridLayout {
                id:quickPalette
                objectName:"quickPaletteSection"
                visible:adaptive.activeColorParameter!==null
                width:adaptive.sideDock?adaptive.touchTarget:implicitWidth
                height:adaptive.sideDock?quickRow.paletteSpace():implicitHeight
                columns:adaptive.sideDock?1:2
                rowSpacing:2;columnSpacing:2
                Rectangle {
                    visible:adaptive.sideDock
                    Layout.columnSpan:adaptive.sideDock?1:2
                    Layout.preferredWidth:adaptive.touchTarget
                    Layout.preferredHeight:1
                    color:adaptive.uiOutline
                }
                ToolButton {
                    id:quickColor
                    objectName:"quick-color"
                    Layout.preferredWidth:adaptive.touchTarget;Layout.preferredHeight:adaptive.touchTarget
                    padding:4;focusPolicy:Qt.TabFocus
                    Accessible.name:adaptive.activeColorParameter?adaptive.activeColorParameter.label+": "+adaptive.hex(adaptive.activeColor):"Color"
                    contentItem:Item {
                        Rectangle {
                            anchors.horizontalCenter:parent.horizontalCenter;anchors.top:parent.top
                            anchors.topMargin:1;width:28;height:28;radius:14
                            color:adaptive.rgb(adaptive.activeColor);border.color:adaptive.uiOnSurfaceVariant
                        }
                        Shape {
                            anchors.horizontalCenter:parent.horizontalCenter;anchors.bottom:parent.bottom
                            width:10;height:6
                            preferredRendererType:Shape.CurveRenderer
                            ShapePath {
                                strokeColor:adaptive.uiOnSurface;strokeWidth:1.5;fillColor:"transparent"
                                startX:0;startY:0
                                PathLine{x:5;y:5} PathLine{x:10;y:0}
                            }
                        }
                    }
                    onClicked:if(adaptive.activeColorParameter)adaptive.openParameter(adaptive.activeTool,adaptive.activeColorParameter,quickColor,false)
                }
                SidebarFlickable {
                    id:quickSwatchScroll
                    objectName:"quickSwatchScroll"
                    Layout.preferredWidth:adaptive.sideDock?adaptive.touchTarget:Math.min(adaptive.width-88,adaptive.touchTarget*4)
                    Layout.preferredHeight:adaptive.sideDock?Math.max(adaptive.touchTarget,quickPalette.height-adaptive.touchTarget-5):adaptive.touchTarget
                    Layout.fillHeight:adaptive.sideDock
                    clip:true
                    contentWidth:swatchGrid.implicitWidth
                    contentHeight:swatchGrid.implicitHeight
                    onContentHeightChanged:contentY=Math.min(contentY,Math.max(0,contentHeight-height))
                    onContentWidthChanged:contentX=Math.min(contentX,Math.max(0,contentWidth-width))
                    flickableDirection:adaptive.sideDock?Flickable.VerticalFlick:Flickable.HorizontalFlick
                    boundsBehavior:Flickable.StopAtBounds


                    Grid {
                        id:swatchGrid
                        columns:adaptive.sideDock?1:Math.max(1,adaptive.paletteEntries(adaptive.activeColorParameter).length)
                        Repeater {
                            model:adaptive.paletteEntries(adaptive.activeColorParameter)
                            delegate:ToolButton {
                                id:railSwatch
                                required property var modelData
                                required property int index
                                objectName:"direct-color-"+index
                                width:adaptive.touchTarget;height:adaptive.touchTarget;padding:4
                                focusPolicy:Qt.TabFocus
                                Accessible.name:modelData[0]
                                property bool selected:adaptive.hex(modelData[1])===adaptive.hex(adaptive.activeColor)
                                Accessible.checkable:true;Accessible.checked:selected
                                background:Rectangle {
                                    anchors.centerIn:parent;width:24;height:24;radius:12
                                    color:adaptive.rgb(railSwatch.modelData[1])
                                    border.color:railSwatch.selected?adaptive.uiPrimary:adaptive.uiOnSurfaceVariant
                                    border.width:railSwatch.selected?2:1
                                }
                                contentItem:Item {
                                    ToolGlyph {
                                        anchors.centerIn:parent;visible:railSwatch.selected
                                        svg:adaptive.glyphs.check
                                        ink:Number(railSwatch.modelData[1][0])+Number(railSwatch.modelData[1][1])+Number(railSwatch.modelData[1][2])>480?"#182433":"white"
                                    }
                                }
                                onClicked:if(adaptive.activeColorParameter)adaptive.applyParameter(adaptive.activeTool,adaptive.activeColorParameter.key,modelData[1])
                            }
                        }
                    }
                }
            }

            }
            }
            }
        }
        Item {
            id:sidebarUtilitySlot
            Layout.column:1;Layout.row:0;Layout.columnSpan:2
            Layout.fillHeight:true
            Layout.minimumWidth:adaptive.sidebarExtent
            Layout.preferredWidth:adaptive.sidebarExtent
            Layout.maximumWidth:adaptive.sidebarExtent
            visible:!!adaptive.sidebarUtility
            clip:true
        }
    }
    Rectangle {
        objectName:"sidebarCanvasDivider"
        x:adaptive.dockX>0.5?0:parent.width-width
        width:1;height:parent.height
        color:adaptive.uiOutline
        z:11
    }
    Item {
        id:snapPreview
        objectName:"sidebarSnapPreview"
        // Draw the destination independently of the layout. No content or
        // canvas geometry follows the pointer until the resize is committed.
        visible:adaptive.sidebarResizing
        z:13
        readonly property bool mirrored:adaptive.dockX>0.5
        readonly property real targetExtent:adaptive.sidebarSnapWidth
        readonly property string targetLabel: {
            const layout=SidebarLayout.fitting(adaptive.sidebarLayouts,targetExtent)
            switch(layout.mode) {
            case "rail": return qsTr("Icons only")
            case "family": return qsTr("Tool picker")
            case "quick": return qsTr("Quick settings")
            case "full": return qsTr("Full settings")
            case "utility": return targetExtent===adaptive.sidebarLayouts[1]?.minimum && adaptive.sidebarLayouts.length>2
                ? qsTr("Compact panel") : qsTr("Panel")
            }
            return ""
        }
        x:Math.round(mirrored
            ?dock.width-adaptive.compactRailWidth-adaptive.sidebarResizeGutter-targetExtent
            :adaptive.compactRailWidth+adaptive.sidebarResizeGutter+targetExtent-2)
        width:2
        height:dock.height
        Rectangle {
            anchors.fill:parent
            color:adaptive.uiFocus
            opacity:0.8
        }
        Label {
            x:snapPreview.mirrored?-width-6:parent.width+6
            y:adaptive.safeMargin+8
            text:snapPreview.targetLabel
            padding:8
            color:adaptive.uiOnSurface
            background:Rectangle{
                radius:8
                color:adaptive.uiContainer
                border.color:adaptive.uiFocus
            }
        }
    }
    SidebarGrip {
        objectName:"sidebarWidthGrip"
        canvasEdge:true
        markerAnchor:adaptive.dockX>0.5?0:1
        // Reserve a full-height gutter rather than covering the tool rows.
        // The small blue marker is a cue, not the input target.
        width:adaptive.sidebarResizeGutter
        height:dock.height
        x:adaptive.dockX>0.5?0:dock.width-width
        y:0
        z:12
    }
    SidebarGrip {
        objectName:"sidebarFamilyGrip"
        action:"Resize tool family and settings columns"
        visible:tracking||adaptive.familyVisible
        x:(adaptive.dockX>0.5?dock.width-adaptive.compactRailWidth:adaptive.compactRailWidth)-width/2
        y:Math.round((dock.height-height)/2)
        z:12
        polarity:-1
        tint:adaptive.uiOnSurfaceVariant
    }
    SidebarGrip {
        objectName:"sidebarSettingsGrip"
        action:"Resize tool settings column"
        visible:tracking||(adaptive.settingsVisible&&adaptive.familyVisible)
        x:(adaptive.dockX>0.5?dock.width-adaptive.compactRailWidth-adaptive.familyRailWidth:adaptive.compactRailWidth+adaptive.familyRailWidth)-width/2
        y:Math.round((dock.height-height)/2)
        z:12
        polarity:-1
        floorWidth:adaptive.familyInset
        tint:adaptive.uiOnSurfaceVariant
    }
}
