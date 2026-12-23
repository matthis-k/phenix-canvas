import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "SettingsSpacing.js" as SettingGap

// Named colors that belong to the notebook.
CanvasDockPanel {
    id:documentPalette
    required property var editor
    objectName:"documentPaletteEditor"
    title:"Document colors"
    desiredWidth:460
    onClosed:documentPalette.editor.forceActiveFocus()
    property var draft:({presets:{},active:null,paper:null})
    property string editing:""
    readonly property var presetNames:Object.keys(draft.presets||{})
    readonly property var slots:draft.active&&draft.presets[draft.active]?draft.presets[draft.active]:({})
    function has(map,key){return Object.prototype.hasOwnProperty.call(map,key)}
    function put(map,key,value){
        Object.defineProperty(map,key,{value:value,enumerable:true,configurable:true,writable:true})
    }
    function begin(){draft=documentPalette.services.paintDraft();presetName.text="";clearEditor();open()}
    function clearEditor(){editing="";slotKey.text="";slotLabel.text="";slotHex.text="#202020"}
    function selectPreset(name){draft=Object.assign({},draft,{active:name});clearEditor()}
    function makePreset(){
        const name=presetName.text.trim()
        if(!name||has(draft.presets,name))return
        const next=JSON.parse(JSON.stringify(draft))
        put(next.presets,name,JSON.parse(JSON.stringify(slots)))
        next.active=name;draft=next;presetName.text="";clearEditor()
    }
    function updateSlot(){
        const key=editing||slotKey.text.trim()
        if(!draft.active||!key||(!editing&&has(slots,key))||!slotHex.acceptableInput)return
        const next=JSON.parse(JSON.stringify(draft))
        put(next.presets[next.active],key,{label:slotLabel.text.trim()||key,rgb:documentPalette.services.parsePaintHex(slotHex.text)})
        draft=next;clearEditor()
    }
    contentItem:CanvasScrollView {
        id:documentPaletteScroll
        contentWidth:availableWidth
        ColumnLayout {
            width:documentPaletteScroll.availableWidth
            spacing:SettingGap.related
            Label{text:documentPalette.title;font.pixelSize:22;Layout.fillWidth:true}
            Label{Layout.fillWidth:true;wrapMode:Text.WordWrap;text:"Linked brushes and paper follow their keys. Fixed colors never change when you switch palettes."}
            ComboBox{
                objectName:"documentPaletteChooser"
                visible:documentPalette.presetNames.length>0
                Layout.fillWidth:true
                Accessible.name:"Active document palette"
                model:documentPalette.presetNames
                currentIndex:documentPalette.presetNames.indexOf(documentPalette.draft.active)
                onActivated:documentPalette.selectPreset(currentText)
            }
            Label {
                visible:documentPalette.presetNames.length===0
                Layout.fillWidth:true
                Layout.topMargin:SettingGap.setting
                wrapMode:Text.Wrap
                text:qsTr("Create a palette to start linking swatches.")
                color:documentPalette.services.uiOnSurfaceVariant
            }
            RowLayout {
                Layout.fillWidth:true
                CanvasSettingField{services:documentPalette.services;id:presetName;objectName:"documentPaletteName";Layout.fillWidth:true;placeholderText:"New palette name";maximumLength:64;Accessible.name:"New palette name"}
                Button{
                    objectName:"createDocumentPalette";text:"Create"
                    enabled:!!presetName.text.trim()&&!documentPalette.has(documentPalette.draft.presets,presetName.text.trim())
                    onClicked:documentPalette.makePreset()
                }
            }
            CanvasUtilitySection {
                services:documentPalette.services
                visible:!!documentPalette.draft.active
                text:qsTr("LINKED SWATCHES")
                Layout.leftMargin:0
            }
            CanvasScrollView {
                visible:slotList.implicitHeight>0
                Layout.fillWidth:true
                Layout.preferredHeight:Math.min(170,slotList.implicitHeight)
                contentWidth:availableWidth
                clip:true
                Column {
                    id:slotList
                    width:parent.width
                    spacing:2
                    Repeater{
                        model:Object.keys(documentPalette.slots)
                        delegate:Button{
                            required property string modelData
                            width:slotList.width
                            objectName:"editDocumentSwatch-"+modelData
                            id:slotButton
                            readonly property var swatch:documentPalette.slots[modelData]
                            text:swatch.label===modelData?modelData+"  "+documentPalette.services.hex(swatch.rgb):swatch.label+" ("+modelData+")  "+documentPalette.services.hex(swatch.rgb)
                            Rectangle{
                                x:12;anchors.verticalCenter:parent.verticalCenter;width:16;height:16;radius:8
                                color:documentPalette.services.rgb(slotButton.swatch.rgb);border.color:documentPalette.services.uiOutline
                            }
                            onClicked:{
                                documentPalette.editing=modelData;slotKey.text=modelData
                                const swatch=documentPalette.slots[modelData]
                                slotLabel.text=swatch.label;slotHex.text=documentPalette.services.hex(swatch.rgb)
                            }
                        }
                    }
                }
            }
            RowLayout{
                Layout.fillWidth:true
                Layout.topMargin:SettingGap.setting
                visible:!!documentPalette.draft.active
                CanvasSettingField{services:documentPalette.services;id:slotKey;objectName:"documentSwatchKey";Layout.fillWidth:true;Layout.preferredWidth:70;placeholderText:"Key";maximumLength:96;readOnly:!!documentPalette.editing;Accessible.name:"Swatch key"}
                CanvasSettingField{services:documentPalette.services;id:slotLabel;objectName:"documentSwatchLabel";Layout.fillWidth:true;placeholderText:"Label";maximumLength:96;Accessible.name:"Swatch label"}
                CanvasSettingField{
                    services:documentPalette.services
                    id:slotHex;objectName:"documentSwatchHex";widthSample:"#WWWWWW";placeholderText:"#000000";maximumLength:7
                    validator:RegularExpressionValidator{regularExpression:/#[0-9a-fA-F]{6}/}
                    Accessible.name:"Swatch RGB hex"
                }
            }
            RowLayout {
                visible:!!documentPalette.draft.active
                Button{
                    objectName:"storeDocumentSwatch"
                    text:documentPalette.editing?"Update swatch":"Add swatch"
                    enabled:slotHex.acceptableInput&&!!slotKey.text.trim()&&
                        (!!documentPalette.editing||!documentPalette.has(documentPalette.slots,slotKey.text.trim()))
                    onClicked:documentPalette.updateSlot()
                }
                Button{text:"New swatch";visible:!!documentPalette.editing;onClicked:documentPalette.clearEditor()}
                Button{
                    text:"Remove swatch";visible:!!documentPalette.editing
                    onClicked:{
                        const next=JSON.parse(JSON.stringify(documentPalette.draft))
                        delete next.presets[next.active][documentPalette.editing]
                        documentPalette.draft=next;documentPalette.clearEditor()
                    }
                }
            }
            RowLayout {
                Item{Layout.fillWidth:true}
                Button{objectName:"cancelDocumentPalette";text:"Cancel";onClicked:documentPalette.close()}
                Button{
                    id:commitDocumentPalette
                    objectName:"applyDocumentPalette";text:"Save and activate"
                    enabled:!!documentPalette.draft.active
                    implicitHeight:documentPalette.services.touchTarget
                    background:Rectangle{radius:16;color:commitDocumentPalette.enabled?documentPalette.services.uiPrimary:documentPalette.services.uiContainer}
                    contentItem:Label{text:commitDocumentPalette.text;color:commitDocumentPalette.enabled?"white":documentPalette.services.uiOnSurface;horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter}
                    onClicked:if(documentPalette.editor.setDocumentPaint(documentPalette.draft))documentPalette.close()
                }
            }
        }
    }
}
