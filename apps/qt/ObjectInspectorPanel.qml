import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "SettingsSpacing.js" as SettingGap

// Exact values of one object.
CanvasDockPanel {
    id: objectInspector
    required property var editor
    objectName:"objectPropertyInspector"
    padding:12
    desiredWidth:340
    property string toolId:""
    property string objectId:""
    property var descriptor:({})
    property string editError:""
    // The native inspector returns QVariantMap, not a QObject. In Qt 6.8
    // typed AOT dot lookup on that map can crash before the panel opens.
    function mapValue(map,key){return map[key]}
    function refresh(){
        const next=objectInspector.editor.objectProperties(toolId,objectId)
        if(!mapValue(next,"object")){close();return}
        descriptor=next
    }
    function openFor(tool,input){
        const result=objectInspector.editor.actionResult(tool,input)
        if(!mapValue(result,"ok"))return
        toolId=tool;objectId=input.object
        editError=""
        refresh()
        if(descriptor.object===objectId)open()
    }
    function commit(field,value,reference){
        const n=Number(value)
        if(String(value).trim()===""||!Number.isFinite(n)){
            editError="Enter a finite number.";return
        }
        const change={key:field.key,value:n}
        if(reference)change.reference=reference
        const result=objectInspector.editor.actionResult(toolId,{context:"set-property",object:objectId,change:change})
        const ok=mapValue(result,"ok")
        editError=ok?"":String(mapValue(result,"error")||"Edit rejected")
        if(ok)Qt.callLater(refresh)
    }
    onClosed:objectInspector.editor.forceActiveFocus()
    contentItem:CanvasScrollView {
        clip:true
        contentWidth:availableWidth
        ColumnLayout{
            id:body
            width:parent.width
            spacing:SettingGap.setting
            RowLayout{
                Layout.fillWidth:true
                Label{Layout.fillWidth:true;text:"Properties";font.bold:true}
                Button{text:"Close";onClicked:objectInspector.close()}
            }
            Label{
                Layout.fillWidth:true
                wrapMode:Text.Wrap
                text:String(objectInspector.descriptor.type||"").split(".").pop()
                font.bold:true
            }
            Label{
                Layout.fillWidth:true
                visible:!!objectInspector.descriptor.source&&objectInspector.descriptor.source!==objectInspector.objectId
                text:"Linked geometry"
                color:objectInspector.services.uiOnSurfaceVariant
            }
            Label{
                Layout.fillWidth:true
                visible:!(objectInspector.descriptor.fields||[]).length
                wrapMode:Text.WordWrap
                text:objectInspector.descriptor.reason||"No editable properties contributed for this object."
            }
            Repeater{
                model:objectInspector.descriptor.fields||[]
                delegate:ColumnLayout{
                    id:propertyRow
                    required property var modelData
                    Layout.fillWidth:true
                    spacing:SettingGap.related
                    readonly property bool locked:!!modelData.read_only_reason
                    property var references:modelData.references||[]
                    property var choices:modelData.choices||[]
                    RowLayout{
                        Layout.fillWidth:true
                        Label{Layout.fillWidth:true;Layout.minimumWidth:0;text:propertyRow.modelData.label;wrapMode:Text.Wrap}
                        CanvasSettingField{
                            services:objectInspector.services
                            id:entry
                            objectName:propertyRow.modelData.toggle?"":"object-property-"+propertyRow.modelData.key
                            visible:!propertyRow.modelData.toggle&&propertyRow.choices.length===0
                            widthSample:"−1234.5678"
                            unit:propertyRow.modelData.unit||""
                            Layout.maximumWidth:Math.max(objectInspector.services.touchTarget,body.width*.43)
                            horizontalAlignment:Text.AlignRight
                            Accessible.name:propertyRow.modelData.label+(unit?" ("+unit+")":"")
                            text:String(Number(Number(propertyRow.modelData.value).toPrecision(8)))
                            readOnly:propertyRow.locked
                            selectByMouse:true
                            inputMethodHints:Qt.ImhFormattedNumbersOnly
                            onAccepted:if(!propertyRow.locked)objectInspector.commit(propertyRow.modelData,text,referenceBox.currentValue)
                        }
                        Switch{
                            objectName:propertyRow.modelData.toggle?"object-property-"+propertyRow.modelData.key:""
                            visible:!!propertyRow.modelData.toggle
                            enabled:!propertyRow.locked
                            checked:propertyRow.modelData.value===1
                            onToggled:objectInspector.commit(propertyRow.modelData,checked?1:0,null)
                        }
                        ComboBox{
                            id:propertyChoice
                            visible:propertyRow.choices.length>0
                            enabled:!propertyRow.locked
                            Layout.preferredWidth:166
                            model:propertyRow.choices
                            textRole:"label";valueRole:"value"
                            currentIndex:propertyRow.choices.findIndex(choice=>choice.value===propertyRow.modelData.value)
                            onActivated:(index)=>objectInspector.commit(propertyRow.modelData,valueAt(index),null)
                        }
                        Button{
                            visible:!propertyRow.modelData.toggle&&!propertyRow.locked&&propertyRow.choices.length===0
                            text:"Set"
                            onClicked:objectInspector.commit(propertyRow.modelData,entry.text,referenceBox.currentValue)
                        }
                    }
                    ComboBox{
                        id:referenceBox
                        Layout.fillWidth:true
                        visible:!propertyRow.locked&&propertyRow.references.length>0
                        enabled:propertyRow.references.length>1
                        model:propertyRow.references
                        textRole:"label";valueRole:"key"
                    }
                    Label{
                        Layout.fillWidth:true
                        visible:propertyRow.locked
                        text:propertyRow.modelData.read_only_reason||""
                        wrapMode:Text.WordWrap
                        color:objectInspector.services.uiOnSurfaceVariant
                        font.pixelSize:11
                    }
                }
            }
            Label{
                Layout.fillWidth:true
                visible:objectInspector.editError.length>0
                text:objectInspector.editError
                color:"#a4262c";wrapMode:Text.WordWrap
            }
        }
    }
    Connections{
        target:objectInspector.editor
        function onToolChanged(){if(objectInspector.opened)objectInspector.close()}
        function onToolSettingsChanged(){if(objectInspector.opened)Qt.callLater(objectInspector.refresh)}
    }
}
