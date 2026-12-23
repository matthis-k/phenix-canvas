import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "ToolLabels.js" as ToolLabels
import "SettingsSpacing.js" as SettingGap

// All settings of one tool.
Pane {
    id: settings
    required property var services
    required property var editor
    required property var rowDialog
    required property var floatingHost
    objectName: "toolSettingsPanel"
    anchors.fill:parent
    property bool dockMode:false
    property bool opened:false
    visible:opened&&(!dockMode||settings.services.inspectorShown)
    function open(){
        opened=true
        if(!dockMode)settings.floatingHost.open()
    }
    function close(){
        opened=false
        if(!dockMode)settings.floatingHost.close()
        dockMode=false
        settings.editor.forceActiveFocus()
    }
    property string toolId
    function resetScroll() {
        const requested=toolId
        Qt.callLater(()=>{
            if(toolId!==requested)return
            const viewport=settingsScroll.contentItem
            if(!viewport)return
            viewport.cancelFlick()
            viewport.contentY=viewport.originY
        })
    }
    onToolIdChanged:resetScroll()
    property var menuData: ({})
    property var descriptorParameters:[]
    readonly property bool contextual:(toolDescriptor.surfaces||[]).includes("canvas.surface.selection-inspector")
    // Preserve the text delegates (and their focus) while values change.
    // Track the actual action list and selection capability as bindings.
    readonly property string inlineKeySignature:JSON.stringify(rowActions.filter(a=>isInline(a)).map(a=>a.label))
    readonly property var inlineKeys:JSON.parse(inlineKeySignature)
    readonly property var rowActions:menuData.rows_panel?.actions || []
    readonly property bool compactRowActions:!!menuData.rows_panel?.reorder &&
        rowActions.length>0&&rowActions.every(action=>!!action.icon)
    function isInline(a){return contextual && !!a.text && !a.text.multiline && !a.text.read_only && !a.confirm}
    function inlineAction(key){return rowActions.find(a=>isInline(a)&&a.label===key)}
    function commitInline(action,text){
        if(!action || !action.enabled)return qsTr("This property is no longer available")
        if(text===(action.text.initial||""))return ""
        const input=Object.assign({},action.input)
        input[action.text.key]=text
        const result=settings.editor.actionResult(toolId,input)
        return result.ok?"":result.error||qsTr("Unable to apply change")
    }
    onMenuDataChanged:{
        let next=menuData.panel?(menuData.panel.parameters||[]):[]
        if(JSON.stringify(next)!==JSON.stringify(descriptorParameters))descriptorParameters=next
    }
    readonly property var values:menuData.panel?.values||({})
    readonly property var constructionModes:menuData.panel?(menuData.panel.construction_modes||[]):[]
    function isConstructionParameter(p){return constructionModes.length>0&&Object.prototype.hasOwnProperty.call(constructionModes[0].settings,p.key)}
    readonly property var primaryParameters:descriptorParameters.filter(p=>!p.advanced&&!isConstructionParameter(p))
    readonly property var additionalParameters:descriptorParameters.filter(p=>!!p.advanced&&!isConstructionParameter(p))
    // The conventional brush controls stay together; tools without
    // this trio retain their contributed order.
    readonly property var brushBasics: {
        const size=primaryParameters.find(p=>p.kind.type==="number"&&p.slider_style==="width")
        const opacity=primaryParameters.find(p=>p.kind.type==="number"&&p.slider_style==="opacity")
        const color=primaryParameters.find(p=>p.kind.type==="color")
        return size&&opacity&&color?[size,opacity,color]:[]
    }
    readonly property var definingParameters:primaryParameters.filter(p=>p.defining)
    readonly property var orderedParameters:brushBasics.concat(
        primaryParameters.filter(p=>!p.defining&&!brushBasics.some(b=>b.key===p.key)),additionalParameters)
    readonly property var toolDescriptor:settings.editor.tools.find(t=>t.id===toolId)||({})
    function applyParameter(key, value) { settings.services.applyParameter(toolId,key,value) }
    function applyAction(action) {
        return settings.rowDialog.apply(toolId,action)
    }
    readonly property real preferredPanelWidth:settings.services.preferredSettingsWidth(menuData)
    readonly property real maximumPanelWidth:Math.max(1,Math.min(settings.services.sidebarCapacity-(dockMode?settings.services.familyInset:0),340))
    readonly property real panelWidth:Math.min(preferredPanelWidth,maximumPanelWidth)
    readonly property real availablePanelHeight:settings.services.safeHeight
    padding:12
    topPadding:settings.services.touchTarget+12
    property string title: {
        const child=ToolLabels.name(toolDescriptor)
        if (menuData.rows_panel?.title) return menuData.rows_panel.title
        if (dockMode && child) return child
        return ToolLabels.local(toolDescriptor,menuData.panel?.title || child || menuData.title)
               || qsTr("Tool settings")
    }
    // Keep the fixed header opaque while the panel content moves beneath it.
    Rectangle {
        parent:settings
        z:1
        width:settings.width;height:settings.topPadding
        color:settings.services.uiSurface
    }
    property Item header:RowLayout {
        parent:settings
        z:2
        x:12;y:4;width:Math.max(0,settings.width-24);height:settings.services.touchTarget
        spacing:6
        CanvasToolIcon {
            theme:settings.services
            Layout.alignment:Qt.AlignVCenter
            svg:settings.toolDescriptor.icon||""
            colorSample:settings.toolDescriptor.icon_color_sample||""
            sampleColorHex:colorSample?settings.services.hex(settings.services.toolColor(settings.toolId,settings.services.colorRevision)):""
            visible:svg.length>0
        }
        Label {
            objectName:"fullSettingsTitle"
            Accessible.name:text
            text:settings.title
            font.bold:true
            Layout.fillWidth:true
            Layout.minimumWidth:0
            wrapMode:Text.Wrap
            maximumLineCount:2
            elide:Text.ElideRight
        }
        CanvasRailButton {
            services:settings.services
            objectName:"inspectorPin"
            visible:!settings.contextual&&!!settings.toolDescriptor.id
            glyph:settings.services.pins.includes(settings.toolId)?settings.services.glyphSet.pushPin:settings.services.glyphSet.add
            label:settings.services.pins.includes(settings.toolId)?"Unpin tool":"Pin tool"
            onClicked:settings.services.togglePin(settings.toolId)
        }
        CanvasRailButton {
            services:settings.services
            visible:!settings.dockMode
            label:"Close settings"
            glyph:settings.services.glyphSet.close
            onClicked:settings.close()
        }
    }
    background:Rectangle{radius:settings.dockMode?0:settings.services.panelRadius;color:settings.services.uiSurface}
    contentItem:CanvasScrollView {
        id:settingsScroll
        objectName:"fullSettingsScroll"
        // Use the available tablet height without reserving a scrollbar gutter.
        implicitHeight: Math.min(Math.max(80,settings.availablePanelHeight-96),settingsBody.implicitHeight)
        contentWidth:availableWidth
        clip:true
        Binding {
            target:settingsScroll.contentItem
            property:"boundsBehavior"
            value:Flickable.StopAtBounds
        }
        ColumnLayout {
            id: settingsBody
            width:settingsScroll.availableWidth
            spacing:SettingGap.related
            CanvasStrokePreview {
                services:settings.services
                objectName:"full-live-stroke"
                Layout.bottomMargin:renderedPreview?SettingGap.section:0
                Layout.fillWidth:true;Layout.preferredHeight:renderedPreview?64:0
                sample:true;toolId:settings.toolId
                values:settings.values
                previewEnabled:settings.visible
            }
            ColumnLayout {
                id:settingsIntro
                readonly property bool pending:settings.toolDescriptor.readiness!=="approved"
                readonly property bool hasHint:settings.toolId===settings.editor.tool && !!settings.editor.interaction.hint
                visible:!settings.contextual&&(pending||hasHint)
                Layout.fillWidth:true
                Layout.bottomMargin:SettingGap.setting
                spacing:SettingGap.related
                Label {
                    id:readiness
                    objectName:"inspectorReadiness"
                    visible:settingsIntro.pending
                    Layout.fillWidth:true
                    text:qsTr("Work in progress")
                    color:settings.services.uiOnSurfaceVariant
                    font.pixelSize:11
                }
                Label {
                    visible:settingsIntro.hasHint
                    Layout.fillWidth:true
                    wrapMode:Text.Wrap
                    text:settings.editor.interaction.hint||""
                    color:settings.services.uiOnSurfaceVariant
                    font.pixelSize:11
                }
            }
            component SettingRow: CanvasSettingRow {
                services:settings.services
                toolId:settings.toolId
                values:settings.values
                siblings:settings.menuData.panel?.parameters
                divided:settings.brushBasics.length===3&&modelData.key===settings.brushBasics[2].key&&settings.orderedParameters.length>3
            }
            Repeater {
                model:settings.definingParameters
                delegate:SettingRow {}
            }
            Label {
                visible:settings.constructionModes.length>0
                Layout.fillWidth:true
                text:qsTr("Construction method")
                font.weight:Font.Medium
                color:settings.services.uiOnSurface
            }
            GridLayout {
                objectName:"constructionModeStrip"
                visible:settings.constructionModes.length>0
                Layout.fillWidth:true
                columns:SettingGap.choiceColumns(settings.constructionModes.length,width)
                columnSpacing:SettingGap.inline
                rowSpacing:SettingGap.inline
                uniformCellHeights:true
                Layout.bottomMargin:SettingGap.setting
                Repeater {
                    model:settings.constructionModes
                    delegate:CanvasOptionCard {
                        services:settings.services
                        required property var modelData
                        required property int index
                        objectName:"construction-mode-"+index
                        glyphObjectName:"construction-glyph-"+index
                        text:modelData.label
                        presentation:modelData.icon
                        checked:!!modelData.selected
                        onClicked:settings.applyAction({"input":{"settings":modelData.settings}})
                    }
                }
            }
            Label {
                visible:!settings.dockMode&&settings.services.related(settings.toolDescriptor).length>1
                Layout.fillWidth:true
                text:"Tool variants";color:settings.services.uiOnSurfaceVariant;font.pixelSize:12
            }
            GridLayout {
                objectName:"inspectorVariants"
                visible:!settings.dockMode&&settings.services.related(settings.toolDescriptor).length>1
                Layout.fillWidth:true;columnSpacing:3;rowSpacing:3
                columns:Math.max(1,Math.min(3,Math.floor(settingsBody.width/82)))
                Repeater {
                    model:!settings.dockMode&&settings.services.related(settings.toolDescriptor).length>1?settings.services.related(settings.toolDescriptor):[]
                    delegate:CanvasRailButton{
                        services:settings.services
                        required property var modelData
                        objectName:"inspector-variant-"+modelData.id
                        Layout.fillWidth:true;Layout.minimumWidth:0;Layout.preferredWidth:1
                        Layout.preferredHeight:64
                        showVariantLabel:true
                        glyph:modelData.icon||"";label:ToolLabels.name(modelData)
                        glyphColorSample:modelData.icon_color_sample||""
                        checked:settings.toolId===modelData.id
                        toolColor:settings.services.toolColor(modelData.id,settings.services.colorRevision)
                        onClicked:{
                            if(modelData.gesture && modelData.menu){
                                settings.services.setToolExpanded(modelData.id,true)
                                settings.editor.activate(modelData.id)
                                settings.services.syncToolSettings()
                            }else{
                                if(settings.dockMode)settings.services.setToolExpanded(settings.toolId,false)
                                settings.close()
                                settings.services.openTool(modelData)
                            }
                        }
                    }
                }
            }
            Repeater {
                model: settings.menuData.panel || (settings.contextual && settings.rowActions.length) ? [] : (settings.menuData.choices || [])
                delegate: Button {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData.label
                    onClicked: {
                        settings.editor.action(settings.toolId, modelData.input)
                        settings.menuData = settings.services.menuWithVariants(settings.toolId)
                    }
                }
            }
            Repeater {
                model:settings.orderedParameters
                delegate:SettingRow {}
            }
            Repeater {
                model: settings.inlineKeys
                delegate: ColumnLayout {
                    id:inlineProperty
                    required property string modelData
                    Layout.fillWidth:true
                    spacing:2
                    readonly property var action:settings.inlineAction(modelData)
                    property string error:""
                    onActionChanged:error=""
                    RowLayout {
                        Layout.fillWidth:true
                        Label {
                            Layout.fillWidth:true
                            text:inlineProperty.modelData
                            wrapMode:Text.WordWrap
                        }
                        CanvasSettingField {
                            services:settings.services
                            objectName:"selectionProperty-"+inlineProperty.action?.input?.action
                            Layout.preferredWidth:Math.min(126,settings.panelWidth*.46)
                            Accessible.name:inlineProperty.modelData
                            Accessible.description:inlineProperty.action?.input?.hint || ""
                            placeholderText:inlineProperty.action?.input?.placeholder || ""
                            text:inlineProperty.action?.text?.initial || ""
                            selectByMouse:true
                            onAccepted:inlineProperty.error=settings.commitInline(inlineProperty.action,text)
                        }
                    }
                    Label {
                        Layout.fillWidth:true
                        visible:inlineProperty.error!==""
                        text:inlineProperty.error
                        color:"#a32020";wrapMode:Text.WordWrap
                    }
                }
            }
            Flow {
                Layout.fillWidth:true
                visible:settings.compactRowActions
                spacing:4
                Repeater {
                    model:settings.compactRowActions?settings.rowActions:[]
                    delegate:CanvasRailButton {
                        services:settings.services
                        required property var modelData
                        objectName:"toolRowAction-"+modelData.label
                        glyph:modelData.icon
                        label:modelData.label
                        enabled:modelData.enabled!==false
                        onClicked:settings.rowDialog.openAction(settings.toolId,modelData)
                    }
                }
            }
            Repeater {
                model: settings.compactRowActions?[]:settings.rowActions.filter(a=>!settings.isInline(a))
                delegate: Button {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData.label
                    objectName: "toolRowAction-"+modelData.label
                    enabled: modelData.enabled !== false
                    onClicked: settings.rowDialog.openAction(settings.toolId,modelData)
                }
            }
            Label {
                visible:!!settings.menuData.rows_panel?.reorder
                text:"Drag a grip to reorder. With a grip focused, use ↑ or ↓."
                wrapMode:Text.WordWrap;Layout.fillWidth:true
                font.pixelSize:12;color:settings.services.uiOnSurfaceVariant
            }
            Repeater {
                id:settingsActionRows
                model:settings.menuData.rows_panel?.rows||[]
                property int dropIndex:-1
                function rowAt(x,y) {
                    if(x<0||x>settingsBody.width)return -1
                    for(let i=0;i<count;++i){
                        const item=itemAt(i)
                        if(item&&y>=item.y&&y<item.y+item.height)return i
                    }
                    return -1
                }
                delegate:Pane {
                    id:row
                    required property var modelData
                    required property int index
                    objectName:"actionRow-"+modelData.key
                    Layout.fillWidth:true
                    padding:4
                    property bool dropHere:settingsActionRows.dropIndex===index
                    background:Rectangle {
                        radius:12
                        color:row.modelData.selected?settings.services.uiSelected:settings.services.uiContainer
                        border.color:row.dropHere?settings.services.uiFocus:"transparent"
                        border.width:2
                    }
                    function reorderTo(destination) {
                        const panel=settings.menuData.rows_panel
                        const target=panel?.rows?.[destination]
                        const reorder=panel?.reorder
                        if(!target||!reorder||destination===index)return
                        const input=Object.assign({},reorder.input)
                        input[reorder.source_key]=modelData.key
                        input[reorder.target_key]=target.key
                        const toolId=settings.toolId
                        // The descriptor refresh will replace delegates; finish the gesture first.
                        Qt.callLater(()=>{if(settings.opened&&settings.toolId===toolId)settings.applyAction({input:input})})
                    }
                    contentItem:ColumnLayout {
                        spacing:0
                        RowLayout {
                            Layout.fillWidth:true
                            CanvasRailButton {
                                services:settings.services
                                id:grip
                                objectName:"reorderGrip-"+row.modelData.key
                                glyph:"M 7 8 H 17 M 7 12 H 17 M 7 16 H 17"
                                visible:!!settings.menuData.rows_panel?.reorder && settingsActionRows.count>1
                                label:"Reorder "+row.modelData.label
                                Accessible.description:"Drag to reorder, or press Up and Down."
                                focusPolicy:Qt.StrongFocus
                                Keys.onUpPressed:row.reorderTo(row.index-1)
                                Keys.onDownPressed:row.reorderTo(row.index+1)
                                HoverHandler{cursorShape:drag.active?Qt.ClosedHandCursor:Qt.OpenHandCursor}
                                DragHandler {
                                    id:drag
                                    target:null
                                    xAxis.enabled:false
                                    onCentroidChanged:if(active){
                                        const p=grip.mapToItem(settingsBody,centroid.position.x,centroid.position.y)
                                        settingsActionRows.dropIndex=settingsActionRows.rowAt(p.x,p.y)
                                    }
                                    onGrabChanged:transition=>{
                                        if(transition===PointerDevice.CancelGrabExclusive)settingsActionRows.dropIndex=-1
                                        if(transition===PointerDevice.UngrabExclusive){
                                            const destination=settingsActionRows.dropIndex
                                            settingsActionRows.dropIndex=-1
                                            row.reorderTo(destination)
                                        }
                                    }
                                }
                            }
                            ItemDelegate {
                                Layout.fillWidth:true
                                text:row.modelData.label
                                highlighted:!!row.modelData.selected
                                enabled:!!row.modelData.primary
                                onClicked:settings.applyAction({input:row.modelData.primary})
                            }
                        }
                        Flow {
                            Layout.fillWidth:true
                            spacing:0
                            Repeater {
                                model:row.modelData.actions
                                delegate:CanvasRailButton {
                                    services:settings.services
                                    required property var modelData
                                    objectName:"rowAction-"+row.modelData.key+"-"+(modelData.input?.op||modelData.label)
                                    glyph:modelData.icon||""
                                    label:modelData.label
                                    enabled:modelData.enabled!==false
                                    checked:!!modelData.selected
                                    onClicked:settings.rowDialog.openAction(settings.toolId,modelData)
                                }
                            }
                        }
                    }
                }
            }

        }
    }
}
