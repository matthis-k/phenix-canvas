import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Dialogs
import QtQuick.Shapes
import Phenix.Canvas 1.0

ApplicationWindow {
    id: root
    width: 1100
    height: 760
    visible: true
    title: "Phenix Canvas"
    // Shared Material-inspired roles for custom drawing chrome. Paper
    // and document/brush colors are deliberately independent of UI colors.
    readonly property color uiPrimary: "#27486c"
    readonly property color uiOnSurface: "#293747"
    readonly property color uiOnSurfaceVariant: "#526173"
    readonly property color uiSurface: "#ffffff"
    readonly property color uiContainer: "#f2f4f7"
    readonly property color uiSelected: "#dbe8f4"
    readonly property color uiOutline: "#d5dbe2"
    readonly property color uiFocus: "#456b92"
    readonly property color uiIndicator: "#61788f"
    readonly property color uiIndicatorTrack: "#f0f3f6"
    readonly property int touchTarget:48
    readonly property int compactRailWidth:touchTarget+4
    // Compact app-icon-style variant tiles: square icon area and a
    // small caption below, with the entire tile as one gesture target.
    readonly property int familyTileWidth:64
    readonly property int familyTileHeight:76
    readonly property int familyRailWidth:familyTileWidth+4
    // Android gesture exclusion belongs to the platform adapter, not layout.
    readonly property int panelRadius:16
    property string toolGroup: "All"
    // The root is permanent; branch visibility never deactivates a tool.
    property string openDockBranch: ""
    property var dockBranches: ({})
    property bool dockActivating: false
    property bool directDockAccess: false
    function dockMembers(t) { return related(t).filter(x=>x.gesture) }
    function dockKey(t) {
        return t && t.id ? (t.gesture && t.group && dockMembers(t).length>1 ? "group:"+t.group.id : "tool:"+t.id) : ""
    }
    function branchState(key) { return dockBranches[key] || ({family:false,settings:false,tool:""}) }
    readonly property var visibleBranch: directDockAccess ? ({family:false,settings:true,tool:branchState(openDockBranch).tool}) : branchState(openDockBranch)
    // A continuous swipe previews a family without activating a tool or
    // overwriting its saved subtree. Only release can commit a selection.
    property string dockPreviewBranch:""
    property string dockPreviewTarget:""
    property bool dockPreviewExplored:false
    property bool dockPointerActive:false
    readonly property bool familyVisible: dockPreviewBranch!=="" || (openDockBranch!=="" && visibleBranch.family)
    readonly property bool settingsVisible: dockPreviewBranch==="" && openDockBranch!=="" && visibleBranch.settings && visibleBranch.tool===canvas.tool && !!activeToolDescriptor.menu
    readonly property var familyMembers: {
        let representative=dockTools().find(t=>dockKey(t)===(dockPreviewBranch||openDockBranch))
        return representative?dockMembers(representative):[]
    }
    function beginDockPreview(t) {
        if(dockMembers(t).length<=1)return false
        dockPreviewBranch=dockKey(t)
        dockPreviewTarget=""
        dockPreviewExplored=false
        return true
    }
    function updateDockPreview(scenePoint,parallel) {
        if(!dockPreviewBranch)return false
        if(Math.abs(parallel)>=14)dockPreviewExplored=true
        let local=familyRail.mapFromItem(root.contentItem,scenePoint.x,scenePoint.y)
        let beyond=dockX>0.5?local.x<0:local.x>=familyRail.width
        // Resolve the row from the current parallel coordinate, even when
        // sparse pointer events jump directly across the child rail. The
        // near-side gutter is also navigable after an intentional turn.
        let row=null
        if(local.y>=0&&local.y<familyRail.height){
            for(let child of familyTools.children){
                if(!child.visible||!child.modelData)continue
                let p=child.mapFromItem(root.contentItem,scenePoint.x,scenePoint.y)
                if(p.y>=0&&p.y<child.height){row=child.modelData;break}
            }
        }
        if(beyond){
            // A plain root swipe opens only the family. An explored
            // crossing uses the current row, not a stale highlighted row.
            let target=row&&(dockPreviewExplored||dockPreviewTarget===row.id)?row:null
            if(target&&target.menu){
                let key=dockPreviewBranch
                dockPreviewTarget=""
                dockPreviewBranch=""
                dockPreviewExplored=false
                activateDockMember(target)
                setBranch(key,{family:true,settings:true,tool:target.id})
                return true
            }
            return false
        }
        let inside=local.x>=0&&local.x<familyRail.width
        let near=dockX>0.5?local.x<familyRail.width+root.touchTarget*0.5:local.x>=-root.touchTarget*0.5
        dockPreviewTarget=row&&(inside||(dockPreviewExplored&&near))?row.id:""
        return false
    }
    function endDockPreview(commit) {
        let key=dockPreviewBranch
        let target=commit&&dockPreviewExplored?familyMembers.find(t=>t.id===dockPreviewTarget):null
        dockPreviewTarget=""
        dockPreviewBranch=""
        dockPreviewExplored=false
        if(!target)return false
        activateDockMember(target)
        setBranch(key,{family:true,settings:false,tool:target.id})
        canvas.forceActiveFocus()
        return true
    }
    function rememberBranch(key, state) {
        let next=Object.assign({},dockBranches)
        next[key]=state
        dockBranches=next
        if(preferencesReady)canvas.setUiPreference("dockBranches",JSON.stringify(next))
    }
    function setBranch(key,state) {
        if(key)rememberBranch(key,state)
        directDockAccess=false
        openDockBranch=key
        syncToolSettings()
    }
    function activateDockMember(t) {
        if(!t || !t.gesture)return
        dockActivating=true
        if(canvas.tool!==t.id)canvas.activate(t.id)
        dockActivating=false
    }
    function rememberedMember(t,state) {
        let members=dockMembers(t)
        return members.find(x=>x.id===state.tool) || members.find(x=>x.id===canvas.tool) || t
    }
    function selectDockRoot(t) {
        if(!t.gesture || (t.file_input && t.file_input.length)){openTool(t);return}
        let key=dockKey(t), saved=branchState(key)
        let member=rememberedMember(t,saved)
        activateDockMember(member)
        rememberBranch(key,{family:saved.family,settings:saved.settings,tool:member.id})
        // Activating the current item does not implicitly toggle navigation.
        if(openDockBranch!==key)setBranch("",null)
        else syncToolSettings()
        canvas.forceActiveFocus()
    }
    function selectDockLeaf(t) {
        if(t.file_input && t.file_input.length){openTool(t);return}
        let key=dockKey(t), saved=branchState(key)
        activateDockMember(t)
        rememberBranch(key,{family:saved.family,settings:saved.settings&&!!t.menu,tool:t.id})
        syncToolSettings()
        canvas.forceActiveFocus()
    }
    function expandDockRoot(t) {
        if(!t.gesture || (t.file_input && t.file_input.length) || dockMembers(t).length<=1)return
        let key=dockKey(t), saved=branchState(key)
        let member=rememberedMember(t,saved)
        // Navigation does not activate tools or reveal their inspector.
        setBranch(key,{family:true,settings:false,tool:member.id})
        canvas.forceActiveFocus()
    }
    function toggleDockSettings(t, fromRoot, toggle) {
        if(!t.gesture || (t.file_input && t.file_input.length))return
        let key=dockKey(t), saved=branchState(key)
        let member=fromRoot?rememberedMember(t,saved):t
        if(!member.menu)return
        let already=openDockBranch===key && settingsVisible && canvas.tool===member.id
        activateDockMember(member)
        if((!fromRoot || (openDockBranch===key && familyVisible))&&dockMembers(member).length>1){
            setBranch(key,{family:true,settings:!(toggle&&already),tool:member.id})
        }else{
            rememberBranch(key,{family:saved.family,settings:saved.settings,tool:member.id})
            directDockAccess=!(toggle&&already)
            openDockBranch=directDockAccess?key:""
            syncToolSettings()
        }
        canvas.forceActiveFocus()
    }
    function dockSwipe(t, fromRoot, distance) {
        if(distance>0){
            if(fromRoot&&dockMembers(t).length>1)expandDockRoot(t)
            else toggleDockSettings(t,fromRoot,false)
        }else if(openDockBranch===dockKey(t)){
            setBranch("",null)
            canvas.forceActiveFocus()
        }
    }
    function dismissDockSettings() {
        let key=openDockBranch
        if(!key)return
        let saved=branchState(key)
        if(visibleBranch.family)setBranch(key,{family:true,settings:false,tool:saved.tool})
        else setBranch("",null)
        canvas.forceActiveFocus()
    }
    function dockInward(dx,dy) {
        return dockX>0.5?-dx:dx
    }
    function followExternalTool() {
        if(dockActivating)return
        // A toolChanged signal can arrive before dependent QML bindings have
        // reevaluated. Resolve the descriptor from the authoritative tool ID.
        let t=canvas.tools.find(x=>x.id===canvas.tool)
        if(!t)return
        let key=dockKey(t)
        let previous=visibleBranch
        let saved=branchState(key)
        if(directDockAccess){
            rememberBranch(key,{family:Object.prototype.hasOwnProperty.call(dockBranches,key)?saved.family:dockMembers(t).length>1,settings:saved.settings,tool:t.id})
            directDockAccess=!!t.menu
            openDockBranch=t.menu?key:""
        }else if(openDockBranch && (previous.settings || openDockBranch===key)){
            // A visible inspector follows keyboard/library activation; a
            // closed branch never opens as a side effect of a shortcut.
            setBranch(key,{family:previous.family&&dockMembers(t).length>1,settings:previous.settings&&!!t.menu,tool:t.id})
        }else{
            rememberBranch(key,{family:saved.family || (!Object.prototype.hasOwnProperty.call(dockBranches,key)&&dockMembers(t).length>1),settings:saved.settings,tool:t.id})
        }
    }
    // Presentation preferences belong to stable tool IDs, not instances
    // of repeater delegates or to a global settings visibility switch.
    property var expandedToolSettings: ({})
    readonly property bool fullSettings: settings.opened && settings.dockMode
    function setToolExpanded(id, expanded) {
        let next=Object.assign({},expandedToolSettings)
        if(expanded) next[id]=true
        else delete next[id]
        expandedToolSettings=next
        canvas.setUiPreference("expandedToolSettings",JSON.stringify(next))
    }
    function syncToolSettings() {
        if (!preferencesReady) return
        let active=canvas.tools.find(t=>t.id===canvas.tool)
        let branch=branchState(openDockBranch)
        let wanted=active && active.menu && openDockBranch!=="" && (directDockAccess||branch.settings) && branch.tool===active.id && expandedToolSettings[active.id]===true
        // A temporary contextual settings dialog has priority; restore
        // the remembered dock state when it closes.
        if(settings.opened && !settings.dockMode) return
        if(!wanted){
            if(settings.dockMode && settings.opened)settings.close()
            return
        }
        settings.dockMode=true
        settings.toolId=active.id
        settings.menuData=canvas.menu(active.id)
        if(!settings.opened)settings.open()
    }
    // Disclosure gestures start only on the compact affordance or full
    // header, never on a numeric slider, palette, or scrolling body.
    function settingsDisclosureSwipe(dx,dy,expand){
        if(Math.abs(dx)>=24&&Math.abs(dx)>Math.abs(dy)*1.3){
            const inward=dockInward(dx,dy)
            if((expand&&inward>0)||(!expand&&inward<0)){
                if(expandedToolSettings[canvas.tool]!==expand)toggleFullSettings()
            }
        }else if(dy>=24&&dy>Math.abs(dx)*1.3)dismissDockSettings()
    }
    function toggleFullSettings() {
        if(!canvas.tool)return
        setToolExpanded(canvas.tool,!expandedToolSettings[canvas.tool])
        syncToolSettings()
    }
    function refreshFullSettings() {
        if(fullSettings && settings.toolId===canvas.tool)
            settings.menuData=quickMenu
    }
    // The dock is anchored, never draggable. Left/right is a preference.
    readonly property bool sideDock: true
    property real dockX: 0
    function syncDockGestureEdge() {
        if(Qt.platform.os==="android" && preferencesReady && root.active)
            canvas.setDockGestureEdge(dockX>0.5)
    }
    onDockXChanged:syncDockGestureEdge()
    onActiveChanged:syncDockGestureEdge()
    function changeDockSide() {
        dockX=dockX>0.5?0:1
        canvas.setUiPreference("dockX",dockX)
    }
    property var pins: []
    property var recentColors: []
    // Palette collections are shared; selected colors live only in tool settings.
    property int colorRevision:0
    property var namedPalettes:[]
    // Empty name selects the tool's contributed preset palette.
    property string activePaletteName:""
    function paletteEntries(parameter) {
        if(!parameter)return []
        let palette=namedPalettes.find(p=>p.name===activePaletteName)
        return palette ? palette.colors.map(c=>[root.hex(c),c]) : (parameter.kind.choices||[])
    }
    function savePalettes(palettes,name) {
        namedPalettes=palettes
        activePaletteName=name
        canvas.setUiPreference("namedPalettes",JSON.stringify(palettes))
        canvas.setUiPreference("activePaletteName",name)
    }
    function paletteNameAvailable(name) {
        return name.trim().length>0 && !namedPalettes.some(p=>p.name===name.trim())
    }
    function createPalette(name,colors) {
        name=name.trim()
        if(!paletteNameAvailable(name))return false
        savePalettes(namedPalettes.concat([{name:name,colors:colors.map(c=>Array.from(c))}]),name)
        return true
    }
    function replacePalette(name,colors) {
        savePalettes(namedPalettes.map(p=>p.name===name?{name:name,colors:colors}:p),activePaletteName)
    }
    readonly property var documentSlots:canvas.documentPaint.slots||({})
    readonly property var documentSlotKeys:Object.keys(documentSlots)
    function documentSlot(key) {
        return Object.prototype.hasOwnProperty.call(documentSlots,key)?documentSlots[key]:null
    }
    function resolvedBrushColor(values,key) {
        const slot=values&&key==="color"?documentSlot(values.color_slot||""):null
        return slot?slot.rgb:values?values[key]:null
    }
    function paintDraft() {
        return JSON.parse(JSON.stringify(canvas.documentPaint.catalog||{presets:{},active:null,paper:null}))
    }
    function parsePaintHex(value) {
        return [parseInt(value.slice(1,3),16),parseInt(value.slice(3,5),16),parseInt(value.slice(5,7),16)]
    }
    function primaryColorParameter(menu) {
        let parameters=menu && menu.panel ? menu.panel.parameters : []
        return parameters.find(p=>p.kind.type==="color" && p.key==="color")
            || parameters.find(p=>p.kind.type==="color") || null
    }
    function toolColor(id, revision) {
        let menu=canvas.menu(id)
        let p=primaryColorParameter(menu)
        return p ? root.resolvedBrushColor(menu.panel.values,p.key) : null
    }
    readonly property var activeToolDescriptor:canvas.tools.find(t=>t.id===canvas.tool)||({})
    readonly property var activeColorParameter:primaryColorParameter(quickMenu)
    readonly property var activeColor:activeColorParameter ? root.resolvedBrushColor(quickMenu.panel.values,activeColorParameter.key) : null
    readonly property string activeColorHex:root.hex(activeColor)
    property var variants: ({})
    property bool preferencesReady: false
    readonly property int safeMargin: Qt.platform.os === "android" ? 40 : 8
    // Qt 6.8 Android can expose content behind the tablet taskbar.
    // Reserve a conservative bottom inset for interactive chrome; the
    // drawing surface remains full size. Replace with native safe-area
    // metrics when the minimum supported Qt exposes them.
    readonly property int safeBottomMargin: Qt.platform.os === "android" ? 80 : 8
    readonly property real safeHeight:Math.max(0,height-safeMargin-safeBottomMargin)
    readonly property var paperStyle: canvas.pagePaperStyle
    function applyPaperStyle(style, save) {
        if(!canvas.setPaperStyle(style))return false
        if(save)canvas.setUiPreference("paperStyle",JSON.stringify({customColor:style.customColor,color:style.color}))
        return true
    }
    function loadPreferences() {
        if (preferencesReady || canvas.tools.length === 0) return
        pins=JSON.parse(String(canvas.uiPreference("pins",JSON.stringify(canvas.defaultPins()))))
        recentColors=JSON.parse(String(canvas.uiPreference("recentColors","[]")))
        namedPalettes=JSON.parse(String(canvas.uiPreference("namedPalettes","[]")))
        activePaletteName=String(canvas.uiPreference("activePaletteName",""))
        if(!namedPalettes.some(p=>p.name===activePaletteName))activePaletteName=""
        variants=JSON.parse(String(canvas.uiPreference("variants","{}")))
        try { dockBranches=JSON.parse(String(canvas.uiPreference("dockBranches","{}"))) || ({}) }
        catch(e) { dockBranches=({}) }
        openDockBranch=""
        directDockAccess=false
        expandedToolSettings=JSON.parse(String(canvas.uiPreference("expandedToolSettings","{}")))
        dockX=Number(canvas.uiPreference("dockX",0))>0.5?1:0
        try {
            const saved=JSON.parse(String(canvas.uiPreference("paperStyle","{}")))
            applyPaperStyle(Object.assign({},paperStyle,{customColor:!!saved.customColor,color:saved.color||paperStyle.color}),false)
        } catch(e) { /* An unreadable preference leaves the default paper intact. */ }
        preferencesReady=true
        syncDockGestureEdge()
        refreshDockModel()
        Qt.callLater(root.syncToolSettings)
    }
    function togglePin(id) {
        let next=pins.slice()
        if(next.includes(id)) next=next.filter(x=>x!==id); else next.push(id)
        pins=next
        refreshDockModel()
        canvas.setUiPreference("pins",JSON.stringify(pins))
    }
    // Replacing a Repeater's array destroys its delegates, including a
    // pending double-click recognizer. Keep the root model stable on
    // ordinary tool activation within pinned families.
    property var dockModel:[]
    function dockTools() { return dockModel }
    function refreshDockModel() {
        let next=computeDockTools()
        if(JSON.stringify(next)!==JSON.stringify(dockModel))dockModel=next
    }
    function computeDockTools() {
        let ids=pins.slice()
        // The construction family is permanent. Its representative is
        // stable across activation; dockBranches remembers the last tool.
        const guides=canvas.tools.filter(t=>t.gesture&&t.group&&t.group.id==="canvas.construction.references")
        if(guides.length){
            const guide=guides.find(t=>t.id==="phenix.geometry.construct.line")||guides[0]
            ids=ids.filter(id=>!guides.some(t=>t.id===id))
            const eraser=ids.indexOf("phenix.ink.eraser")
            ids.splice(eraser<0?ids.length:eraser+1,0,guide.id)
        }
        if(canvas.tool && !ids.includes(canvas.tool)) ids.push(canvas.tool)
        let seen=new Set()
        return ids.map(id=>canvas.tools.find(t=>t.id===id)).filter(t=>{
            if(!t)return false
            let key=dockKey(t)
            if(seen.has(key))return false
            seen.add(key)
            return true
        })
    }
    function related(t) {
        if (!t || !t.id) return []
        return t.group ? canvas.tools.filter(x=>x.group && x.group.id===t.group.id) : [t]
    }
    // Store anchor coordinates, not an item reference: updating plugin
    // parameters can replace repeater delegates while a popover is open.
    function anchorRect(item) {
        let p=item.mapToItem(root.contentItem,0,0)
        return Qt.rect(p.x,p.y,item.width,item.height)
    }
    function popupX(p,w,h,side) {
        let x=side && p.x+p.width+w+12<=root.width ? p.x+p.width+6
            : side && p.x-w-6>=8 ? p.x-w-6 : p.x
        return Math.max(8,Math.min(root.width-w-8,x))
    }
    function popupY(p,w,h,side) {
        let beside=side && (p.x+p.width+w+12<=root.width || p.x-w-6>=8)
        let y=beside ? p.y : p.y-h-6>=safeMargin ? p.y-h-6 : p.y+p.height+6
        return Math.max(safeMargin,Math.min(root.height-h-safeBottomMargin,y))
    }
    function openToolOptions(t,anchor) {
        if(t.gesture){
            if(t.menu){
                toggleDockSettings(t,true,false)
            } else if(root.related(t).length>1){
                canvas.activate(t.id)
                openSettings(t)
            } else canvas.activate(t.id)
        } else openSettings(t)
    }
    function openParameter(id,p,anchor,fromSettings) {
        quickPopup.toolId=id
        quickPopup.parameter=p
        quickPopup.menuData=canvas.menu(id)
        quickPopup.anchorBox=fromSettings?anchorRect(settings):anchorRect(dock)
        quickPopup.originX=fromSettings?quickPopup.anchorBox.x:anchorRect(anchor).x
        quickPopup.fromSettings=!!fromSettings
        quickPopup.open()
    }
    // Each input event updates the local thumb immediately. Only the
    // newest value for a property is applied at the next display tick.
    property var pendingParameterValues:({})
    function parameterQueueKey(id,key){return JSON.stringify([id,key])}
    function queueParameter(id,key,value){
        pendingParameterValues[parameterQueueKey(id,key)]={id:id,key:key,value:value}
        if(!parameterFrameTimer.running)parameterFrameTimer.start()
    }
    function flushParameter(id,key){
        const k=parameterQueueKey(id,key),entry=pendingParameterValues[k]
        if(entry){delete pendingParameterValues[k];applyParameter(entry.id,entry.key,entry.value)}
    }
    function flushParameters(){
        const queued=pendingParameterValues
        pendingParameterValues=({})
        for(const k in queued){const entry=queued[k];applyParameter(entry.id,entry.key,entry.value)}
    }
    Timer{id:parameterFrameTimer;interval:16;repeat:false;onTriggered:root.flushParameters()}
    function applyParameter(id,key,value) {
        delete pendingParameterValues[parameterQueueKey(id,key)]
        if (!canvas.setParameter(id,key,value)) return false
        // toolSettingsChanged has already synchronously refreshed the
        // active menu. Reuse it instead of rebuilding the radial catalog.
        let menu=id===canvas.tool?quickMenu:canvas.menu(id)
        let parameter=menu.panel && menu.panel.parameters.find(p=>p.key===key)
        if(parameter && parameter.kind.type==="color"){
            recentColors=[Array.from(value)].concat(recentColors.filter(c=>hex(c)!==hex(value))).slice(0,8)
            canvas.setUiPreference("recentColors",JSON.stringify(recentColors))
        }
        if (settings.opened && settings.toolId===id) settings.menuData=menu
        if (quickPopup.opened && quickPopup.toolId===id) quickPopup.menuData=menu
        return true
    }
    function openSettings(t) {
        settings.dockMode=false
        settings.toolId=t.id; settings.menuData=canvas.menu(t.id); settings.open()
    }
    FontMetrics { id: settingsMetrics; font: root.font }
    // Measure descriptor text rather than the rendered layout, which
    // would create a width/implicit-width feedback loop.
    function preferredSettingsWidth(menu) {
        let panel=menu.panel
        let preferred=220
        function fit(label, allowance) {
            preferred=Math.max(preferred,Math.ceil(settingsMetrics.advanceWidth(String(label||"")))+allowance)
        }
        fit(menu.title,94)
        if(panel) {
            for(let parameter of panel.parameters || []) {
                fit(parameter.label,48)
                let kind=parameter.kind || {}
                if(kind.type==="number") preferred=Math.max(preferred,272)
                if(kind.type==="color") preferred=Math.max(preferred,300)
                if(kind.type==="choice")
                    for(let choice of kind.choices || [])fit(choice[0],76)
            }
        } else for(let choice of menu.choices || [])fit(choice.label,52)
        if(menu.rows_panel) {
            preferred=Math.max(preferred,300)
            for(let row of menu.rows_panel.rows || [])fit(row.label,52)
            for(let action of menu.rows_panel.actions || [])fit(action.label,52)
        }
        return Math.min(340,preferred)
    }
    // QVariantList sequences are not necessarily JavaScript arrays.
    function rgb(v) {return v && v.length===3 ? Qt.rgba(Number(v[0])/255,Number(v[1])/255,Number(v[2])/255,1) : "#000000"}
    function hex(v) {return v && v.length===3 ? "#"+Array.from(v).map(n=>Number(n).toString(16).padStart(2,"0")).join("") : ""}
    function popupRect(p) {return Qt.rect(p.x,p.y,p.width,p.height)}
    function loadColor(v) {
        let r=Number(v[0])/255,g=Number(v[1])/255,b=Number(v[2])/255
        let hi=Math.max(r,g,b),lo=Math.min(r,g,b),delta=hi-lo
        let h=delta===0?0:hi===r?((g-b)/delta+6)%6:hi===g?(b-r)/delta+2:(r-g)/delta+4
        advancedColor.hue=h/6
        advancedColor.saturation=hi===0?0:delta/hi
        advancedColor.brightness=hi
    }
    // Shared application chrome; tool and mode glyphs stay plugin-owned.
    QtObject {
        id:glyphs
        readonly property string folder:"M 4 5 H 9 L 11 7 H 20 Q 21 7 21 8 V 18 Q 21 19 20 19 H 4 Q 3 19 3 18 V 6 Q 3 5 4 5 Z"
        readonly property string allTools:"M 5 4 H 9 Q 10 4 10 5 V 9 Q 10 10 9 10 H 5 Q 4 10 4 9 V 5 Q 4 4 5 4 Z M 15 4 H 19 Q 20 4 20 5 V 9 Q 20 10 19 10 H 15 Q 14 10 14 9 V 5 Q 14 4 15 4 Z M 5 14 H 9 Q 10 14 10 15 V 19 Q 10 20 9 20 H 5 Q 4 20 4 19 V 15 Q 4 14 5 14 Z M 15 14 H 19 Q 20 14 20 15 V 19 Q 20 20 19 20 H 15 Q 14 20 14 19 V 15 Q 14 14 15 14 Z"
        readonly property string panHand:"M 8 13.5 V 6 A 1.5 1.5 0 0 1 11 6 V 10 M 11 10 V 4.5 A 1.5 1.5 0 0 1 14 4.5 V 10.5 V 6 A 1.5 1.5 0 0 1 17 6 V 11 V 8.5 A 1.5 1.5 0 0 1 20 8.5 V 14.5 C 20 18.5 17 21 13.5 21 C 10.5 21 8.5 19.5 6.5 17 L 4 14 A 1.5 1.5 0 0 1 6.1 11.9 L 8 13.5"
        readonly property string undo:"M 9 5 L 4 10 L 9 15 M 4 10 H 14 Q 20 10 20 16 V 18"
        readonly property string redo:"M 15 5 L 20 10 L 15 15 M 20 10 H 10 Q 4 10 4 16 V 18"
        readonly property string smallDown:"M 7.5 10 L 12 14.5 L 16.5 10"
        readonly property string check:"M 5.5 12 L 10 16.5 L 19 7.5"
        readonly property string chevronLeft:"M 14.5 6.5 L 9 12 L 14.5 17.5"
        readonly property string chevronRight:"M 9.5 6.5 L 15 12 L 9.5 17.5"
        readonly property string chevronUp:"M 6.5 14.5 L 12 9 L 17.5 14.5"
        readonly property string close:"M 6.5 6.5 L 17.5 17.5 M 17.5 6.5 L 6.5 17.5"
        readonly property string pushPin:"M 8 4 H 16 M 9 4 V 10 L 6.5 13 V 14.5 H 17.5 V 13 L 15 10 V 4 M 12 14.5 V 20.5"
        readonly property string addSmall:"M 12 5.5 V 18.5 M 5.5 12 H 18.5"
        readonly property string adjustments:"M 4 6 H 9 M 13 6 H 20 M 11 4 V 8 M 4 12 H 14 M 18 12 H 20 M 16 10 V 14 M 4 18 H 7 M 11 18 H 20 M 9 16 V 20"
        readonly property string arrowRight:"M 4.5 12 H 19.5 M 14 6.5 L 19.5 12 L 14 17.5"
        readonly property string add:"M 12 4.5 V 19.5 M 4.5 12 H 19.5"
        readonly property string chevronDown:"M 6.5 9.5 L 12 15 L 17.5 9.5"
        readonly property string arrowUp:"M 12 19.5 V 4.5 M 6.5 10 L 12 4.5 L 17.5 10"
        readonly property string arrowDown:"M 12 4.5 V 19.5 M 6.5 14 L 12 19.5 L 17.5 14"
    }
    component ToolGlyph: Shape {
        id: glyphShape
        property string svg: ""
        property color ink: root.uiOnSurface
        property string colorSample: ""
        property string sampleColorHex: ""
        readonly property bool colorSampleVisible:colorSample.length>0&&sampleColorHex.length>0
        property color sampleBackdrop:root.uiSurface
        readonly property color sampleInk:colorSampleVisible?sampleColorHex:"transparent"
        function luminance(c) {
            function linear(v){return v<=0.04045?v/12.92:Math.pow((v+0.055)/1.055,2.4)}
            return 0.2126*linear(c.r)+0.7152*linear(c.g)+0.0722*linear(c.b)
        }
        readonly property real sampleLuminance:luminance(sampleInk)
        readonly property real backdropLuminance:luminance(sampleBackdrop)
        readonly property bool sampleOutline:colorSampleVisible&&
            (Math.max(sampleLuminance,backdropLuminance)+0.05)/(Math.min(sampleLuminance,backdropLuminance)+0.05)<2.2
        implicitWidth: 24; implicitHeight: 24
        width:24; height:24
        // CurveRenderer provides analytic antialiasing on the GPU, with
        // the native QPainter fallback on the software scenegraph.
        // No low-DPI texture or full-window multisampling is needed.
        preferredRendererType:Shape.CurveRenderer
        antialiasing:true
        // A 24-unit optical grid for every glyph, not only colored
        // brushes. Keep square geometry centered in non-square slots.
        readonly property real glyphExtent:Math.min(width,height)
        transform:[
            Scale{xScale:glyphShape.glyphExtent/24;yScale:xScale},
            Translate{x:(glyphShape.width-glyphShape.glyphExtent)/2;y:(glyphShape.height-glyphShape.glyphExtent)/2}
        ]
        ShapePath {
            // Keep the fill equal to the selected color; add only a fine
            // neutral keyline when it would disappear into the backdrop.
            strokeWidth:glyphShape.sampleOutline?0.8:0
            strokeColor:glyphShape.sampleOutline?(glyphShape.backdropLuminance>0.18?"#526173":"#f2f4f7"):"transparent"
            joinStyle:ShapePath.RoundJoin
            fillColor:glyphShape.sampleInk
            PathSvg{path:glyphShape.colorSample}
        }
        ShapePath {
            strokeColor:glyphShape.ink
            strokeWidth:2
            fillColor:"transparent"
            capStyle:ShapePath.RoundCap
            joinStyle:ShapePath.RoundJoin
            PathSvg{path:glyphShape.svg}
        }
    }
    // A single live reference stroke and optional help sweeps use the
    // document renderer. Slider tracks are purely semantic illustrations.
    // At most one detached native render batch; while it runs, retain
    // only the latest request for each track. Do not blank the previous
    // valid image or wait for plugin/raster work in the GUI event loop.
    property var pendingPreviewTracks:[]
    property var activePreviewBatch:[]
    property bool previewBusy:false
    property int previewContext:0
    function previewEligible(t){
        return t && t.toolId && (t.visible || t.sample) && t.previewEnabled &&
            (t.sample || (t.descriptor.kind && t.descriptor.kind.type==="number"))
    }
    // Pure dispatch policy, also exercised by the shell regression.
    function prioritizePreviewTracks(tracks){
        const eligible=tracks.filter(previewEligible)
        const live=eligible.filter(t=>t.sample&&!t.helpIllustration)
        return live.length?live:eligible
    }
    function previewPrioritySelfTest(){
        const live={toolId:"brush",sample:true,helpIllustration:false,previewEnabled:true,visible:true}
        const help={toolId:"brush",sample:false,helpIllustration:true,previewEnabled:true,visible:true,descriptor:{kind:{type:"number"}}}
        const hidden={toolId:"brush",sample:true,helpIllustration:false,previewEnabled:false,visible:false}
        const prioritized=prioritizePreviewTracks([help,hidden,live])
        const deferred=prioritizePreviewTracks([help,hidden])
        return prioritized.length===1&&prioritized[0]===live&&deferred.length===1&&deferred[0]===help
    }
    function requestPreview(track){
        if(!previewEligible(track))return
        // At most one replaceable request per track. Remove dead tracks
        // eagerly so repeated popup creation cannot grow the pending list.
        pendingPreviewTracks=pendingPreviewTracks.filter(previewEligible)
        if(!pendingPreviewTracks.includes(track))pendingPreviewTracks.push(track)
        if(previewBusy){
            const valid=activePreviewBatch.some(e=>previewEligible(e.track)&&e.track.previewTarget===e.target)
            const liveWaiting=track.sample&&!track.helpIllustration
            const liveRunning=activePreviewBatch.some(e=>e.track&&!e.track.helpIllustration&&e.track.sample)
            // Do not repeatedly cancel a visible live stroke during a
            // drag: that would starve it. Allow one completed image, then
            // pick up the newest value. Optional help is preemptible.
            if(!valid||(liveWaiting&&!liveRunning))canvas.cancelParameterPreviews()
        }
        if(!previewBusy&&!previewBatchTimer.running)previewBatchTimer.start()
    }
    function finishPreviewBatch(results,valid){
        const entries=activePreviewBatch
        activePreviewBatch=[];previewBusy=false
        for(let i=0;i<entries.length;i++){
            const entry=entries[i],track=entry.track
            if(!previewEligible(track)||track.previewTarget!==entry.target)continue
            if(valid){
                // During continuous movement show the newest completed
                // frame, never a result for a different tool or geometry.
                // A newer pending signature will replace it next.
                let preview=results[i]||({})
                if(preview.source || track.signature===entry.signature){
                    track.rendered=preview.source||""
                    track.renderedSignature=entry.signature
                    track.previewScale=preview.scale||1
                }
            }
            if(!valid || track.signature!==entry.signature)requestPreview(track)
        }
        if(pendingPreviewTracks.length&&!previewBatchTimer.running)previewBatchTimer.start()
    }
    Timer {
        id:previewBatchTimer
        interval:16
        repeat:false
        onTriggered:{
            if(root.previewBusy)return
            // A costly multi-value help sweep must not delay publication
            // of a single reference stroke. Never batch the two classes.
            const tracks=root.prioritizePreviewTracks(root.pendingPreviewTracks)
            root.pendingPreviewTracks=root.pendingPreviewTracks.filter(t=>root.previewEligible(t)&&!tracks.includes(t))
            if(!tracks.length)return
            root.activePreviewBatch=tracks.map(t=>({track:t,target:t.previewTarget,signature:t.signature}))
            root.previewBusy=true
            if(!canvas.requestParameterPreviews(tracks.map(t=>t.previewRequest()))){
                root.finishPreviewBatch([],false)
            }
        }
    }
    // Plugin-provided semantic help, usable by hover or a touch tap.
    component ParameterHelp: ToolButton {
        id:help
        property string description:""
        visible:description.length>0
        Layout.preferredWidth:26;Layout.preferredHeight:26
        padding:0;text:"?";font.pixelSize:13
        focusPolicy:Qt.NoFocus
        Accessible.name:description
        property bool disclosed:false
        hoverEnabled:true
        onClicked:disclosed=!disclosed
        onHoveredChanged:if(!hovered)disclosed=false
        property var descriptor:({})
        property var values:({})
        property string toolId:""
        objectName:"parameter-help-"+(descriptor.key||"")
        ToolTip {
            id:helpTip
            visible:help.visible&&(help.hovered||help.disclosed)
            delay:help.disclosed?0:350
            timeout:6000
            width:240
            contentItem:ColumnLayout {
                Label {Layout.fillWidth:true;text:help.description;wrapMode:Text.WordWrap;color:root.uiOnSurface}
                PreviewTrack {
                    objectName:"help-preview-"+(help.descriptor.key||"")
                    helpIllustration:true
                    Layout.fillWidth:true;Layout.preferredHeight:44
                    visible:help.descriptor.kind && (help.descriptor.kind.type==="number"||help.descriptor.kind.type==="range")
                    sample:help.descriptor.kind && help.descriptor.kind.type==="range"
                    toolId:help.toolId;descriptor:help.descriptor;values:help.values
                    previewEnabled:helpTip.visible
                }
                Label {visible:help.descriptor.kind && (help.descriptor.kind.type==="number"||help.descriptor.kind.type==="range");text:help.descriptor.kind.type==="range"?"Current pressure response":"Minimum → maximum";font.pixelSize:11;color:root.uiOnSurfaceVariant}
            }
            background:Rectangle{radius:8;color:root.uiSurface;border.color:root.uiOutline}
        }
    }
    component PreviewTrack: Item {
        id:previewTrack
        property string toolId:""
        property var descriptor:({})
        property var values:({})
        property bool vertical:false
        property bool sample:false
        property bool helpIllustration:false
        property int sampleHeight:64
        property bool previewEnabled:true
        property real fraction:0
        readonly property var contextValues:values||({})
        readonly property string previewTarget:root.previewContext+"|"+toolId+"|"+(descriptor.key||"")+"|"+Math.round(strokeImage.width)+"x"+Math.round(strokeImage.height)
        readonly property string signature:{
            let v=Object.assign({},contextValues)
            if(!sample)delete v[descriptor.key]
            return previewTarget+"|"+JSON.stringify(v)
        }
        property string rendered:""
        property string renderedSignature:""
        property real previewScale:1
        readonly property bool fitted:rendered.length>0 && previewScale<1-0.0001
        readonly property bool renderedPreview:rendered.length>0 && strokeImage.status===Image.Ready
        Accessible.description:fitted?"Stroke fitted to track; reference scale "+Number(previewScale.toPrecision(3)):"Stroke at fixed reference scale; reference input"
        function schedule(){
            if((visible || sample) && previewEnabled && (sample || (descriptor.kind && descriptor.kind.type==="number")) && toolId)
                root.requestPreview(previewTrack)
        }
        function previewRequest(){
            return {tool:toolId,key:sample?"":descriptor.key,values:contextValues,width:Math.round(strokeImage.width),height:Math.round(strokeImage.height)}
        }
        onSignatureChanged:schedule()
        onToolIdChanged:{rendered="";renderedSignature="";schedule()}
        onVisibleChanged:schedule()
        onPreviewEnabledChanged:schedule()
        Component.onCompleted:schedule()
        Rectangle {
            anchors.fill:parent
            radius:5;color:"#faf9f4";border.color:root.uiOutline
            visible:previewTrack.rendered.length>0
        }
        Image {
            id:strokeImage
            anchors.centerIn:parent
            width:previewTrack.vertical?previewTrack.height:previewTrack.width
            height:previewTrack.vertical?previewTrack.width:previewTrack.sample?previewTrack.sampleHeight:previewTrack.height
            rotation:previewTrack.vertical?-90:0
            source:previewTrack.rendered
            asynchronous:true;retainWhileLoading:true
            cache:false
            fillMode:Image.PreserveAspectFit
            visible:previewTrack.rendered.length>0
        }
        Text {
            anchors.right:parent.right;anchors.top:parent.top
            visible:previewTrack.fitted && previewTrack.renderedPreview
            text:"↕";font.pixelSize:10;color:root.uiOnSurfaceVariant
        }
        Rectangle {
            anchors.centerIn:parent
            width:previewTrack.vertical?4:parent.width
            height:previewTrack.vertical?parent.height:4
            radius:2;color:root.uiIndicatorTrack
            visible:!previewTrack.sample && !previewTrack.renderedPreview
            Rectangle {
                anchors.left:parent.left;anchors.bottom:parent.bottom
                width:previewTrack.vertical?parent.width:parent.width*previewTrack.fraction
                height:previewTrack.vertical?parent.height*previewTrack.fraction:parent.height
                radius:2;color:root.uiPrimary
            }
        }
    }
    component SemanticTrack: Item {
        id:semantic
        property var descriptor:({})
        property bool vertical:false
        property real fraction:0
        readonly property string style:descriptor.slider_style||""
        Item {
            anchors.centerIn:parent
            width:semantic.vertical?semantic.height:semantic.width
            height:semantic.vertical?semantic.width:semantic.height
            rotation:semantic.vertical?-90:0
            Rectangle {
                anchors.centerIn:parent;width:parent.width;height:4;radius:2
                color:root.uiIndicatorTrack;visible:semantic.style===""
                Rectangle {width:parent.width*semantic.fraction;height:parent.height;radius:2;color:root.uiPrimary}
            }
            Shape {
                anchors.fill:parent;visible:semantic.style==="width"
                ShapePath {
                    fillColor:root.uiOnSurface;strokeColor:"transparent"
                    PathSvg {path:"M 0 "+(semantic.vertical?semantic.width:semantic.height)/2+" L "+(semantic.vertical?semantic.height:semantic.width)+" 4 L "+(semantic.vertical?semantic.height:semantic.width)+" "+((semantic.vertical?semantic.width:semantic.height)-4)+" Z"}
                }
            }
            Rectangle {
                anchors.centerIn:parent;width:parent.width;height:Math.max(0,Math.min(20,parent.height-4))
                visible:semantic.style==="opacity";color:"#ffffff";clip:true
                Repeater {
                    model:Math.max(0,Math.ceil(parent.width/6))*4
                    Rectangle {required property int index;width:6;height:6;x:(index%Math.ceil(parent.width/6))*6;y:Math.floor(index/Math.ceil(parent.width/6))*6;color:(Math.floor(index/Math.ceil(parent.width/6))+index%Math.ceil(parent.width/6))%2?"#aab0b6":"#eeeeee"}
                }
                Rectangle {
                    anchors.fill:parent
                    gradient:Gradient {
                        orientation:Gradient.Horizontal
                        GradientStop{position:0;color:"transparent"}
                        GradientStop{position:1;color:root.uiOnSurface}
                    }
                }
            }
        }
    }
    // All contributed choice/gesture icons share the same cached asset source.
    component ChoiceGlyph: Image {
        id:choiceGlyph
        property var presentation:null
        width:24;height:24
        source: presentation && presentation.path ? "image://construction-icons/"+Qt.btoa(JSON.stringify([presentation.path,presentation.accent||""])).split("+").join("-").split("/").join("_").split("=").join("") : ""
        sourceSize.width:144;sourceSize.height:144
        cache:true
        fillMode:Image.PreserveAspectFit
    }
    // One pointer owner per navigation item. A rail's Flickable may steal
    // parallel movement; only an initially perpendicular gesture can commit.
    component DockGestureButton: IconButton {
        id:gestureButton
        signal settingsRequested()
        signal navigationSwiped(real distance)
        property var previewFamily:null
        MouseArea {
            id:railInput
            anchors.fill:parent
            acceptedButtons:Qt.LeftButton|Qt.RightButton
            preventStealing:false
            property point origin:Qt.point(0,0)
            property bool previewing:false
            property bool descended:false
            property int direction:0
            property bool moved:false
            property bool held:false
            // A shared explicit timer gives mouse and synthesized touch
            // presses the same hold threshold; motion cancels it.
            Timer {
                id:holdTimer
                interval:500;repeat:false
                onTriggered:{
                    if(railInput.pressed&&!railInput.moved&&!railInput.held){
                        railInput.held=true
                        gestureButton.settingsRequested()
                    }
                }
            }
            function measure(x,y) {
                let p=mapToItem(root.contentItem,x,y)
                let dx=p.x-origin.x,dy=p.y-origin.y
                let inward=root.dockInward(dx,dy)
                let parallel=root.sideDock?dy:dx
                if(!moved && Math.max(Math.abs(inward),Math.abs(parallel))>=12){
                    moved=true
                    holdTimer.stop()
                    if(Math.abs(inward)>Math.abs(parallel)*1.2){
                        direction=inward>0?1:-1
                        preventStealing=true
                    }
                }
                if(direction===1 && !held && !descended && inward>=root.touchTarget*0.5){
                    if(!previewing && gestureButton.previewFamily && root.dockMembers(gestureButton.previewFamily).length>1)
                        previewing=root.beginDockPreview(gestureButton.previewFamily)
                    else if(!previewing){
                        descended=true
                        gestureButton.navigationSwiped(inward)
                    }
                }
                if(previewing && root.updateDockPreview(p,parallel)){
                    previewing=false
                    descended=true
                }
                return inward
            }
            onPressed:mouse=>{
                origin=mapToItem(root.contentItem,mouse.x,mouse.y)
                direction=0;moved=false;held=false;previewing=false;descended=false
                preventStealing=false
                root.dockPointerActive=true
                if(mouse.button===Qt.LeftButton)holdTimer.restart()
            }
            onPositionChanged:mouse=>{
                if(pressed && !held)measure(mouse.x,mouse.y)
            }
            onReleased:mouse=>{
                holdTimer.stop()
                root.dockPointerActive=false
                if(held)return
                let inward=measure(mouse.x,mouse.y)
                let commit=!held && mouse.button===Qt.LeftButton && direction*inward>=root.touchTarget*0.5
                let selected=previewing&&root.endDockPreview(commit)
                previewing=false
                if(commit&&!selected&&!descended)gestureButton.navigationSwiped(inward)
                preventStealing=false
            }
            onCanceled:{
                holdTimer.stop()
                root.dockPointerActive=false
                if(previewing)root.endDockPreview(false)
                previewing=false;moved=true;held=true;direction=0;descended=false
                preventStealing=false
            }
            onClicked:mouse=>{
                if(moved||held)return
                if(mouse.button===Qt.RightButton)gestureButton.settingsRequested()
                else gestureButton.clicked()
            }
        }
    }
    component IconButton: ToolButton {
        id: iconButton
        property string glyph: ""
        property string label: ""
        property bool hasVariants:false
        property bool previewed:false
        property bool showVariantLabel:false
        property bool stackedVariantLabel:false
        property bool compactRootLabel:false
        property var toolColor:null
        property string glyphColorSample:""
        readonly property string toolColorHex:root.hex(toolColor)
        implicitWidth:root.touchTarget;implicitHeight:root.touchTarget
        hoverEnabled:true
        Accessible.name:label
        Accessible.checkable:checkable || checked
        Accessible.checked:checked
        contentItem:Item {
            opacity:iconButton.enabled?1:0.38
            Item {
            anchors.horizontalCenter:parent.horizontalCenter
            anchors.top:parent.top
            width:iconButton.stackedVariantLabel?Math.min(root.touchTarget,parent.width):iconButton.showVariantLabel?Math.min(root.touchTarget,parent.width):parent.width
            height:iconButton.compactRootLabel?32:iconButton.stackedVariantLabel?width:iconButton.showVariantLabel?36:parent.height
            ToolGlyph {
                id:buttonGlyph
                objectName:"glyph-"+iconButton.objectName
                anchors.centerIn:parent
                svg:iconButton.glyph
                colorSample:iconButton.glyphColorSample
                // The expanded family tile has room for a legible brush
                // silhouette; don't grow the compact root or other icons.
                width:iconButton.stackedVariantLabel&&!iconButton.compactRootLabel&&colorSample.length>0?30:24
                height:width
                sampleColorHex:iconButton.toolColorHex
                sampleBackdrop:iconButton.checked?root.uiSelected:root.uiSurface
                visible:svg.length>0
                ink:colorSample.length>0?root.uiOnSurface:(iconButton.checked?root.uiPrimary:root.uiOnSurface)
            }
            Label {anchors.centerIn:parent;text:iconButton.label.slice(0,2);visible:!iconButton.glyph;color:root.uiOnSurface}
            // Independent corner overlays, with no hit targets or layout width.
            Rectangle {
                objectName:"toolColorIndicator"
                visible:!buttonGlyph.colorSampleVisible&&iconButton.toolColor!==null&&iconButton.toolColor!==undefined
                anchors.left:parent.left;anchors.bottom:parent.bottom
                anchors.leftMargin:2;anchors.bottomMargin:2
                width:12;height:8;radius:1
                color:root.rgb(iconButton.toolColor)
                border.width:1;border.color:root.uiOnSurfaceVariant
            }
            // Variant affordance is part of the icon, not another button.
            Shape {
                visible:iconButton.hasVariants
                anchors.right:parent.right;anchors.bottom:parent.bottom
                anchors.rightMargin:2;anchors.bottomMargin:2
                width:7;height:7
                preferredRendererType:Shape.CurveRenderer
                antialiasing:true
                ShapePath {
                    strokeWidth:0;strokeColor:"transparent";fillColor:root.uiIndicator
                    startX:7;startY:0
                    PathLine{x:7;y:7} PathLine{x:0;y:7} PathLine{x:7;y:0}
                }
            }
            }
            Label {
                objectName:"variantLabel-"+iconButton.objectName
                visible:iconButton.showVariantLabel||iconButton.stackedVariantLabel
                x:0
                width:parent.width
                y:iconButton.compactRootLabel?34:iconButton.stackedVariantLabel?Math.min(root.touchTarget,parent.width):37
                text:iconButton.label;font.pixelSize:iconButton.compactRootLabel?9:iconButton.stackedVariantLabel?10:11
                wrapMode:iconButton.compactRootLabel?Text.NoWrap:Text.WordWrap;maximumLineCount:iconButton.compactRootLabel?1:2;elide:Text.ElideRight
                horizontalAlignment:Text.AlignHCenter;color:root.uiOnSurface
            }
        }
        background:Item {
            Rectangle {
                anchors.fill:parent;anchors.margins:4
                radius:(iconButton.showVariantLabel||iconButton.stackedVariantLabel)?10:20
                color:iconButton.checked?root.uiSelected:"transparent"
            }
            Rectangle {
                anchors.fill:parent;anchors.margins:4
                radius:(iconButton.showVariantLabel||iconButton.stackedVariantLabel)?10:20
                color:root.uiOnSurface
                opacity:!iconButton.enabled?0:iconButton.down?0.12:iconButton.activeFocus?0.10:iconButton.hovered?0.08:0
            }
            Rectangle {
                anchors.fill:parent;anchors.margins:2
                radius:(iconButton.showVariantLabel||iconButton.stackedVariantLabel)?12:22;color:"transparent";border.width:iconButton.activeFocus||iconButton.previewed?2:0;border.color:root.uiFocus
            }
        }
        ToolTip.text:label
        ToolTip.visible:Qt.platform.os!=="android" && hovered && !down && !root.dockPointerActive
        ToolTip.delay:600
    }
    property var quickMenu: ({})
    readonly property var quickValues: quickMenu.panel?.values ?? ({})
    property var quickParameters: []
    property var pendingActions: {
        let result=[]
        if (canvas.interaction.pending && quickMenu.rows_panel)
            for (let row of quickMenu.rows_panel.rows || [])
                if (row.selected)
                    for (let action of row.actions || [])
                        if (action.enabled !== false && action.text) result.push(action)
        return result
    }
    function refreshQuick() {
        quickMenu=canvas.tool ? canvas.menu(canvas.tool) : ({})
        // The dock popover remains scalar/choice-only; ranges are available
        // in full settings and in the radial wheel.
        let descriptors=quickMenu.panel?quickMenu.panel.parameters.filter(p=>p.quick && p.kind.type!=="range" && (!activeColorParameter || p.key!==activeColorParameter.key)):[]
        if(JSON.stringify(descriptors)!==JSON.stringify(quickParameters))quickParameters=descriptors
    }
    // Numeric controls share one mapping. Presets are drag stops, not
    // validators: exact text entry and existing document values stay valid.
    function sliderFraction(p, value) {
        const kind=p.kind||{},lo=Number(kind.min ?? 0),hi=Number(kind.max ?? 1)
        if(hi<=lo)return 0
        const n=Number(value)
        const v=Number.isFinite(n)?Math.max(lo,Math.min(hi,n)):lo
        return p.logarithmic&&lo>0?Math.log(v/lo)/Math.log(hi/lo):(v-lo)/(hi-lo)
    }
    function sliderValue(p, fraction) {
        const kind=p.kind||{},lo=Number(kind.min ?? 0),hi=Number(kind.max ?? 1)
        const t=Math.max(0,Math.min(1,fraction))
        const v=t===0?lo:t===1?hi:p.logarithmic&&lo>0?lo*Math.pow(hi/lo,t):lo+(hi-lo)*t
        if(p.integer)return Math.max(Math.ceil(lo),Math.min(Math.floor(hi),Math.round(v)))
        let closest=v,distance=Infinity
        for(const candidate of kind.choices||[]){
            const stop=Number(candidate)
            if(!Number.isFinite(stop)||stop<lo||stop>hi)continue
            const d=Math.abs(sliderFraction(p,stop)-t)
            if(d<distance||(d===distance&&stop<closest)){closest=stop;distance=d}
        }
        return closest
    }
    function parameterLabel(p,v) {
        if (p.kind.type==="choice") {
            let selected=p.kind.choices.find(c=>JSON.stringify(c[1])===JSON.stringify(v))
            return selected ? selected[0] : String(v)
        }
        if (p.kind.type==="color") return root.hex(v)
        if (p.kind.type==="range") return v && v.length===2 ? (p.percentage?Math.round(v[0]*100)+"–"+Math.round(v[1]*100)+"%":Number(v[0]).toPrecision(3)+"–"+Number(v[1]).toPrecision(3)) : "—"
        if (!Number.isFinite(Number(v))) return "—"
        return p.percentage ? Math.round(v*100)+"%" : String(Number(Number(v).toPrecision(3)))
    }
    function choiceIndex(p,value) {
        return p.kind.choices.findIndex(c=>JSON.stringify(c[1])===JSON.stringify(value))
    }
    function choiceIcon(p,value) {
        if(!p.kind.icons)return null
        return p.kind.icons[root.choiceIndex(p,value)]||null
    }
    function cycleChoice(p,delta) {
        if(!p.kind.choices.length)return
        let i=root.choiceIndex(p,quickValues[p.key])
        let n=p.kind.choices.length
        root.applyParameter(canvas.tool,p.key,p.kind.choices[(i+delta+n)%n][1])
    }
    function isToggle(p) {
        let choices=p.kind.type==="choice" ? p.kind.choices : []
        return choices.length===2 && choices.some(c=>c[0]==="On" && c[1]===true)
            && choices.some(c=>c[0]==="Off" && c[1]===false)
    }
    function quickLabel(p, draft) {
        return parameterLabel(p,draft === undefined ? quickValues[p.key] : draft)
    }
    Connections {
        target: canvas
        function onToolsChanged() { root.previewContext++;root.loadPreferences();root.refreshDockModel();root.colorRevision++ }
        function onParameterPreviewsReady(results,valid){root.finishPreviewBatch(results,valid)}
        function onToolChanged() {
            if(radialWheel.visible)radialWheel.close()
            root.followExternalTool()
            root.refreshDockModel()
            root.refreshQuick()
            // Reconcile after the active descriptor and visible branch bindings settle.
            Qt.callLater(root.syncToolSettings)
        }
        function onToolSettingsChanged() { root.colorRevision++;root.refreshQuick();root.refreshFullSettings() }
        function onDocumentPaintChanged(){root.previewContext++;root.colorRevision++;root.refreshQuick();root.refreshFullSettings()}
        function onInteractionChanged() { root.refreshQuick() }
    }
    function groups() {
        let names = ["All"]
        for (let t of canvas.tools) {
            let label = t.group ? t.group.label : "Other"
            if (!names.includes(label)) names.push(label)
        }
        return names
    }
    function shownTools(query) {
        let term=(query||"").trim().toLowerCase()
        return canvas.tools.filter(t=>{
            let category=t.group?t.group.label:"Other"
            return term ? (t.label+" "+category).toLowerCase().includes(term) : root.toolGroup==="All" || category===root.toolGroup
        })
    }
    function openLibrary() {
        let active=canvas.tools.find(t=>t.id===canvas.tool)
        toolGroup=active && active.group ? active.group.label : "All"
        toolLibrary.query=""
        toolLibrary.open()
    }
    function openTool(t,anchor) {
        if (t.file_input && t.file_input.length) {
            mediaDialog.toolId = t.id
            mediaDialog.open()
        } else if (t.menu && t.gesture && canvas.tool === t.id && anchor) {
            root.openToolOptions(t,anchor)
        } else if (t.menu && !t.gesture) {
            root.openSettings(t)
        } else { canvas.activate(t.id); canvas.forceActiveFocus() }
    }
    Material.theme: Material.Light
    Material.accent:root.uiPrimary
    Material.primary:root.uiPrimary
    Material.foreground:root.uiOnSurface
    Material.background:root.uiSurface
    CanvasSurface {
        id: canvas
        objectName: "canvasSurface"
        inputExclusion: dock
        secondaryInputExclusion: root.fullSettings ? settings : null
        auxiliaryInputExclusion:interactionStrip
        Accessible.role: Accessible.Pane
        Accessible.name: "Drawing surface"
        enabled: (!settings.opened || root.fullSettings) && !openDialog.visible && !diagnosticSave.visible && !diagnosticConsent.opened && !diagnosticDiscard.opened && !inputSettings.opened && !paperSettings.opened && !pagePicker.opened && !pageSize.opened && !documentPalette.opened && !contextDialog.opened && !mediaDialog.visible && !quickPopup.opened && !rowAction.opened && !toolLibrary.opened && !fileMenu.opened && !advancedColor.opened && !radialWheel.visible
        focus: true
        onRadialRequested:(tool,position)=>radialWheel.openFor(tool,position)
        onContextRequested: (sections, position) => { contextDialog.sections = sections; contextDialog.open() }
        anchors.fill: parent
    }
    FileDialog {
        id: openDialog
        nameFilters: ["Canvas documents (*.canvas)"]
        onAccepted: { canvas.open(selectedFile); canvas.forceActiveFocus() }
        onRejected: canvas.forceActiveFocus()
    }
    FileDialog {
        id: diagnosticSave
        title:"Save diagnostic recording"
        fileMode:FileDialog.SaveFile
        defaultSuffix:"json"
        nameFilters:["Diagnostic recording (*.json)"]
        onAccepted:{canvas.saveDiagnostic(selectedFile);canvas.forceActiveFocus()}
        onRejected:canvas.forceActiveFocus()
    }
    Dialog {
        id:diagnosticConsent
        title:"Record a diagnostic?"
        modal:true;anchors.centerIn:parent
        width:Math.min(420,root.width-32)
        standardButtons:Dialog.Ok|Dialog.Cancel
        Label {
            width:parent.width
            wrapMode:Text.WordWrap
            text:"Records your document, tool settings and drawing commands for debugging. The recording stays on this device until you choose to share it. Avoid confidential drawings. Includes pointer input, keyboard commands and diagnostic timing. Some operations cannot yet be replayed."
        }
        onAccepted:{canvas.startDiagnostic();canvas.forceActiveFocus()}
    }
    Dialog {
        id:diagnosticDiscard
        title:"Discard unsaved recording?"
        modal:true;anchors.centerIn:parent
        standardButtons:Dialog.Discard|Dialog.Cancel
        onDiscarded:canvas.discardDiagnostic()
    }
    FileDialog {
        id: mediaDialog
        property string toolId
        title: toolId === "phenix.media.import-pdf" ? "Import PDF" : "Import image"
        nameFilters: toolId === "phenix.media.import-pdf" ? ["PDF files (*.pdf)"] : ["Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif)", "All files (*)"]
        onAccepted: { canvas.importFile(toolId,selectedFile); canvas.forceActiveFocus() }
        onRejected: canvas.forceActiveFocus()
    }
    // Full canvas remains stable; edge-anchored chrome excludes its own input.
    Rectangle {
        id: dock
        objectName: "anchoredDock"
        z: 5
        x: root.dockX>0.5?parent.width-width:0
        y:0
        readonly property bool fullHeight:true
        width: root.compactRailWidth+(familyRail.visible?root.familyRailWidth:0)+(settingsSlot.visible?settingsSlot.panelWidth:0)
        height:parent.height
        color:root.uiSurface
        Rectangle {
            visible:familyRail.visible
            x:dockContent.x+familyRail.x
            width:root.familyRailWidth
            height:dock.height
            color:root.uiContainer
        }
        Rectangle {
            visible:settingsSlot.visible
            x:dockContent.x+settingsSlot.x
            width:settingsSlot.panelWidth
            height:dock.height
            color:root.uiSurface
        }
        GridLayout {
            id: dockContent
            anchors.fill:parent
            // System insets protect controls; chrome itself reaches the edge.
            anchors.topMargin:root.safeMargin
            anchors.bottomMargin:root.safeBottomMargin
            columns:3
            layoutDirection:root.dockX>0.5?Qt.RightToLeft:Qt.LeftToRight
            columnSpacing:0;rowSpacing:3
            GridLayout {
                objectName:"mainToolRail"
                Layout.row:root.sideDock?0:2
                Layout.column:0
                columns:root.sideDock?1:9
                columnSpacing:2;rowSpacing:2
                Layout.alignment:Qt.AlignTop
                Layout.fillHeight:dock.fullHeight
                Layout.minimumWidth:root.compactRailWidth
                Layout.preferredWidth:root.compactRailWidth
                Layout.maximumWidth:root.compactRailWidth
                IconButton {
                    visible: true
                    objectName:"notebooksActionsButton"
                    label: "Notebooks and actions"
                    glyph: glyphs.folder
                    onClicked: fileMenu.open()
                }
                IconButton {
                    visible: true
                    objectName: "allToolsButton"
                    label: "All tools"
                    glyph: glyphs.allTools
                    onClicked: root.openLibrary()
                }
                ScrollView {
                    id:rootRailScroll
                    visible: true
                    Layout.preferredWidth:root.sideDock?root.touchTarget+4:Math.min(Math.max(root.touchTarget,root.width-350),toolRow.implicitWidth)
                    Layout.preferredHeight:root.sideDock?Math.max(root.touchTarget,toolRow.implicitHeight):root.touchTarget
                    Layout.minimumHeight:root.touchTarget
                    Layout.fillHeight:dock.fullHeight
                    clip: true
                    Binding {target:rootRailScroll.contentItem;property:"flickableDirection";value:root.sideDock?Flickable.VerticalFlick:Flickable.HorizontalFlick}
                    ScrollBar.vertical.policy:root.sideDock?ScrollBar.AsNeeded:ScrollBar.AlwaysOff
                    ScrollBar.horizontal.policy:root.sideDock?ScrollBar.AlwaysOff:ScrollBar.AsNeeded
                    Grid {
                        id: toolRow
                        columns:root.sideDock?1:Math.max(1,root.dockTools().length)
                        spacing: 2
                        Repeater {
                            model: root.dockTools()
                            delegate: Row {
                                id: toolSlot
                                required property var modelData
                                spacing: 0
                                DockGestureButton {
                                    id: dockToolButton
                                    previewFamily:toolSlot.modelData.gesture?toolSlot.modelData:null
                                    objectName: "dockTool-"+toolSlot.modelData.id
                                    // The root uses the remembered tool's sharp vector
                                    // glyph just like the child rail; the corner cue
                                    // and group caption distinguish expandable families.
                                    readonly property var remembered:root.rememberedMember(toolSlot.modelData,root.branchState(root.dockKey(toolSlot.modelData)))
                                    glyph:remembered.icon||""
                                    glyphColorSample:remembered.icon_color_sample||""
                                    label: root.dockMembers(toolSlot.modelData).length>1
                                        ? (toolSlot.modelData.group.id==="canvas.construction.references"?"Guides":toolSlot.modelData.group.label)
                                        : toolSlot.modelData.label
                                    padding:2
                                    stackedVariantLabel:true
                                    compactRootLabel:true
                                    implicitHeight:56
                                    checked: root.dockKey(root.activeToolDescriptor)===root.dockKey(toolSlot.modelData)
                                    hasVariants:root.dockMembers(toolSlot.modelData).length>1
                                    toolColor:root.toolColor(remembered.id,root.colorRevision)
                                    Accessible.description:"Tap to activate"+(hasVariants?"; swipe inward for variants":"")+(root.rememberedMember(toolSlot.modelData,root.branchState(root.dockKey(toolSlot.modelData))).menu?"; hold for settings":"")+(toolColor?"; color "+root.hex(toolColor):"")
                                    onClicked: root.selectDockRoot(toolSlot.modelData)
                                    onPressAndHold: root.toggleDockSettings(toolSlot.modelData,true,true)
                                    onSettingsRequested:root.toggleDockSettings(toolSlot.modelData,true,true)
                                    onNavigationSwiped:distance=>root.dockSwipe(toolSlot.modelData,true,distance)
                                }
                            }
                        }
                    }
                }
                IconButton {
                    visible:true;objectName:"fingerDrawButton";checkable:true;checked:canvas.fingerDraw
                    glyph:glyphs.panHand
                    label:"Finger drawing";Accessible.role:Accessible.CheckBox
                    onClicked:{canvas.fingerDraw=checked;canvas.forceActiveFocus()}
                }
                IconButton {visible:root.width>=400;label:"Undo";glyph:glyphs.undo;onClicked:{canvas.undo();canvas.forceActiveFocus()}}
                IconButton {visible:root.width>=400;label:"Redo";glyph:glyphs.redo;onClicked:{canvas.redo();canvas.forceActiveFocus()}}

            }
            ScrollView {
                id:familyRail
                objectName:"toolFamilyRail"
                Layout.row:root.sideDock?0:1
                Layout.column:root.sideDock?1:0
                visible:root.familyVisible && root.familyMembers.length>1
                Layout.alignment:Qt.AlignTop
                Layout.fillHeight:dock.fullHeight
                Layout.minimumWidth:root.familyRailWidth
                Layout.preferredWidth:root.familyRailWidth
                Layout.maximumWidth:root.familyRailWidth
                Layout.preferredHeight:root.sideDock?Math.max(root.touchTarget,familyTools.implicitHeight):root.touchTarget
                Layout.minimumHeight:root.touchTarget
                clip:true
                contentWidth:familyTools.implicitWidth
                contentHeight:Math.max(familyTools.implicitHeight,availableHeight)
                Binding {target:familyRail.contentItem;property:"flickableDirection";value:root.sideDock?Flickable.VerticalFlick:Flickable.HorizontalFlick}
                ScrollBar.vertical.policy:root.sideDock?ScrollBar.AsNeeded:ScrollBar.AlwaysOff
                ScrollBar.horizontal.policy:root.sideDock?ScrollBar.AlwaysOff:ScrollBar.AsNeeded
                Item {
                    width:familyRail.contentWidth
                    height:familyRail.contentHeight
                    MouseArea {
                        objectName:"familyRailBackground"
                        anchors.fill:parent
                        property point origin:Qt.point(0,0)
                        onPressed:mouse=>origin=mapToItem(root.contentItem,mouse.x,mouse.y)
                        onReleased:mouse=>{
                            let p=mapToItem(root.contentItem,mouse.x,mouse.y)
                            let inward=root.dockInward(p.x-origin.x,p.y-origin.y)
                            if(inward<=-root.touchTarget*0.5 && Math.abs(inward)>Math.abs(p.y-origin.y)){
                                root.setBranch("",null)
                                canvas.forceActiveFocus()
                            }
                        }
                    }
                Grid {
                    id:familyTools
                    columns:root.sideDock?1:Math.max(1,root.familyMembers.length)
                    spacing:2
                    Repeater {
                        model:root.familyMembers
                        delegate:DockGestureButton {
                            required property var modelData
                            objectName:"familyTool-"+modelData.id
                            width:root.familyTileWidth
                            height:root.familyTileHeight
                            // Reserve predictable caption height inside the
                            // full rectangular selection/touch target.
                            padding:2
                            stackedVariantLabel:true
                            previewed:root.dockPreviewTarget===modelData.id
                            glyph:modelData.icon||""
                            glyphColorSample:modelData.icon_color_sample||""
                            label:modelData.label
                            checked:canvas.tool===modelData.id
                            toolColor:root.toolColor(modelData.id,root.colorRevision)
                            Accessible.description:"Tap to select; swipe outward to close family; swipe inward or hold for settings"
                            onClicked:root.selectDockLeaf(modelData)
                            onPressAndHold:root.toggleDockSettings(modelData,false,true)
                            onSettingsRequested:root.toggleDockSettings(modelData,false,true)
                            onNavigationSwiped:distance=>root.dockSwipe(modelData,false,distance)
                        }
                    }
                }
                }
            }
            Item {
                id:settingsSlot
                objectName:"dockSettingsContainer"
                Layout.row:0;Layout.column:2;Layout.fillHeight:true
                readonly property bool compactWanted:root.settingsVisible && !settings.opened
                readonly property real panelWidth:root.fullSettings?settings.panelWidth:compactPanel.railWidth
                visible:compactWanted||root.fullSettings
                Layout.minimumWidth:panelWidth;Layout.preferredWidth:panelWidth;Layout.maximumWidth:panelWidth
                GridLayout {
                id:compactPanel
                objectName:"compactSettingsPanel"
                anchors.fill:parent
                visible:settingsSlot.compactWanted
                columns:1
                columnSpacing:2;rowSpacing:2
                readonly property real railWidth:Math.max(root.compactRailWidth,Math.min(root.compactRailWidth*3,quickRow.implicitWidth+4))
                ScrollView {
                id:quickScroll
                objectName:"quickSettingsScroll"
                Layout.row:root.sideDock?1:0
                Layout.column:0
                Layout.preferredWidth:root.sideDock?compactPanel.railWidth:Math.min(Math.max(0,root.width-76),quickRow.implicitWidth)
                Layout.preferredHeight:root.sideDock?quickRow.height:root.touchTarget
                Layout.minimumHeight:root.touchTarget
                Layout.fillHeight:dock.fullHeight
                contentWidth:quickRow.implicitWidth
                contentHeight:root.sideDock?quickRow.height:quickRow.implicitHeight
                clip: true
                ScrollBar.vertical.policy:ScrollBar.AlwaysOff
                ScrollBar.horizontal.policy:ScrollBar.AsNeeded
                Flow {
                    id: quickRow
                    objectName:"quickSettingsFlow"
                    flow:root.sideDock?Flow.TopToBottom:Flow.LeftToRight
                    height:root.sideDock?Math.max(root.touchTarget,root.safeHeight-12-root.touchTarget-2-8):implicitHeight
                    spacing:4
                    // Use the same packing rule as Flow without depending on
                    // the palette's own size or post-layout child positions.
                    function paletteSpace(){
                        let used=0
                        for(let child of children){
                            if(child===quickPalette)break
                            if(!child.visible||child.height<=0)continue
                            if(used>0&&used+spacing+child.height>height)used=0
                            used+=(used>0?spacing:0)+child.height
                        }
                        let remaining=height-used-(used>0?spacing:0)
                        return remaining>=2*root.touchTarget+5?remaining:height
                    }
                    PreviewTrack {
                        objectName:"compact-live-stroke"
                        sample:true;sampleHeight:root.touchTarget;toolId:canvas.tool;vertical:root.sideDock
                        width:root.sideDock?root.touchTarget:112
                        height:root.sideDock?76:root.touchTarget
                        visible:rendered.length>0
                        // A hidden unsupported sample must still be probed
                        // when the tool changes, without occupying rail space.
                        previewEnabled:compactPanel.visible
                        values:root.quickMenu.panel?root.quickMenu.panel.values:({})
                    }
                    Repeater {
                        model: root.quickParameters
                        delegate: Column {
                            id:quickEntry
                            required property var modelData
                            property var descriptor:modelData
                            property bool segmented:descriptor.kind.type==="choice" && !root.isToggle(descriptor) && descriptor.kind.choices.length>=2 && descriptor.kind.choices.length<=3
                            property bool direct:root.sideDock && descriptor.kind.type==="number" && !descriptor.integer && (descriptor.key==="width" || descriptor.key==="opacity")
                            width:segmented?(root.sideDock?root.touchTarget:root.touchTarget*descriptor.kind.choices.length):root.sideDock?root.touchTarget:quickDockButton.implicitWidth
                            spacing:1
                            Rectangle {
                                objectName:"quick-segments-"+quickEntry.descriptor.key
                                visible:quickEntry.segmented
                                width:quickEntry.width
                                height:segmentLayout.implicitHeight+4
                                radius:8;color:root.uiContainer;border.color:root.uiOutline
                                Grid {
                                    id:segmentLayout
                                    x:2;y:2
                                    columns:root.sideDock?1:quickEntry.descriptor.kind.choices.length
                                    spacing:0
                                    Repeater {
                                        model:quickEntry.segmented?quickEntry.descriptor.kind.choices:[]
                                        delegate:ToolButton {
                                            id:segment
                                            required property var modelData
                                            required property int index
                                            objectName:"quick-segment-"+quickEntry.descriptor.key+"-"+index
                                            width:root.sideDock?quickEntry.width-4:(quickEntry.width-4)/segmentLayout.columns
                                            height:root.touchTarget
                                            // Selection is owned by the parameter value. Do not
                                            // allow a second click on the chosen segment to toggle it off.
                                            checkable:false
                                            checked:JSON.stringify(root.quickValues[quickEntry.descriptor.key])===JSON.stringify(modelData[1])
                                            Accessible.checkable:true
                                            Accessible.checked:checked
                                            Accessible.name:quickEntry.descriptor.label+": "+modelData[0]
                                            focusPolicy:Qt.NoFocus
                                            background:Rectangle{
                                                radius:6;color:segment.checked?root.uiSelected:"transparent"
                                                border.width:segment.checked?1:0;border.color:root.uiFocus
                                            }
                                            contentItem:Column{
                                                spacing:1
                                                ChoiceGlyph{
                                                    anchors.horizontalCenter:parent.horizontalCenter
                                                    visible:!!quickEntry.descriptor.kind.icons
                                                    presentation:root.choiceIcon(quickEntry.descriptor,segment.modelData[1])
                                                    width:22;height:22
                                                }
                                                Label{
                                                    width:parent.width
                                                    text:segment.modelData[0]
                                                    color:root.uiOnSurface;font.pixelSize:9
                                                    wrapMode:Text.WordWrap;maximumLineCount:2;elide:Text.ElideRight
                                                    horizontalAlignment:Text.AlignHCenter
                                                }
                                            }
                                            onClicked:root.applyParameter(canvas.tool,quickEntry.descriptor.key,modelData[1])
                                        }
                                    }
                                }
                            }
                            ToolButton {
                            property var modelData:quickEntry.descriptor
                            id: quickDockButton
                            visible:!quickEntry.segmented
                            width:quickEntry.width
                            implicitHeight:quickEntry.direct?32:root.touchTarget
                            focusPolicy:Qt.NoFocus
                            objectName: "quick-"+modelData.key
                            text: modelData.kind.type==="color" ? "" : root.quickLabel(modelData)
                            Accessible.name: modelData.label+": "+root.quickLabel(modelData)
                            icon.color: "transparent"
                            property bool iconChoice:!!modelData.kind.icons
                            implicitWidth:root.sideDock||iconChoice?root.touchTarget:modelData.kind.type==="color"?64:Math.max(60,Math.ceil(settingsMetrics.advanceWidth(text))+36)
                            contentItem: Item {
                                Row {
                                    visible:!quickDockButton.iconChoice
                                    anchors.centerIn: parent; spacing: 4
                                    ToolGlyph {svg: quickDockButton.modelData.icon || ""; visible: quickDockButton.modelData.kind.type!=="color" && !quickEntry.direct && !root.sideDock}
                                    Rectangle {visible: quickDockButton.modelData.kind.type==="color";width:26;height:26;radius:13;border.color:"#bcc5cf";color:root.rgb(root.quickValues[quickDockButton.modelData.key])}
                                    Label {anchors.verticalCenter:parent.verticalCenter;visible:quickDockButton.modelData.kind.type!=="color";width:root.sideDock?root.touchTarget-8:Math.max(24,quickDockButton.implicitWidth-36);horizontalAlignment:Text.AlignHCenter;wrapMode:Text.WordWrap;maximumLineCount:2;elide:Text.ElideRight;text:(!quickEntry.direct&&quickDockButton.modelData.kind.type==="number"?quickDockButton.modelData.label+"\n":"")+root.quickLabel(quickDockButton.modelData,quickEntry.direct&&directSlider.pressed?directSlider.actual(directSlider.value):undefined);font.pixelSize:quickEntry.direct?12:10;color:root.uiOnSurface}
                                    ToolGlyph {visible:quickDockButton.modelData.kind.type==="color" && !root.sideDock;svg:glyphs.smallDown}
                                }
                                ChoiceGlyph {
                                    anchors.centerIn:parent
                                    visible:quickDockButton.iconChoice
                                    presentation:quickDockButton.iconChoice?root.choiceIcon(quickDockButton.modelData,root.quickValues[quickDockButton.modelData.key]):null
                                }
                            }
                            ToolTip.text:Accessible.name
                            ToolTip.visible:hovered && !pressed && Qt.platform.os!=="android"
                            onClicked:if(iconChoice)root.cycleChoice(modelData,1);else root.openParameter(canvas.tool,modelData,quickDockButton,false)
                            onPressAndHold:if(iconChoice)root.openParameter(canvas.tool,modelData,quickDockButton,false)
                            DragHandler {
                                enabled:quickDockButton.iconChoice
                                target:null
                                xAxis.enabled:root.sideDock
                                yAxis.enabled:!root.sideDock
                                property real distance:0
                                onActiveTranslationChanged:if(active)distance=root.sideDock?activeTranslation.x:activeTranslation.y
                                onActiveChanged:{
                                    if(active)distance=0
                                    else if(Math.abs(distance)>12)root.cycleChoice(quickDockButton.modelData,distance>0?1:-1)
                                }
                            }
                            }
                            Slider {
                                id:directSlider
                                objectName:"direct-"+quickEntry.descriptor.key
                                visible:quickEntry.direct
                                anchors.horizontalCenter:parent.horizontalCenter
                                width:root.touchTarget;height:104
                                padding:0
                                focusPolicy:Qt.NoFocus
                                orientation:Qt.Vertical
                                background:SemanticTrack {
                                    objectName:"direct-preview-"+quickEntry.descriptor.key
                                    x:(directSlider.width-width)/2;y:10
                                    width:30;height:directSlider.height-20
                                    descriptor:quickEntry.descriptor
                                    vertical:true;fraction:directSlider.displayPosition
                                }
                                handle:Rectangle {
                                    x:(directSlider.width-width)/2
                                    y:6+(1-directSlider.displayPosition)*(directSlider.height-12-height)
                                    width:38;height:8;radius:3
                                    color:"transparent";border.color:root.uiPrimary;border.width:2
                                    Rectangle{anchors.fill:parent;anchors.margins:2;radius:1;border.color:"white";color:"transparent"}
                                }
                                from:0;to:1
                                Accessible.name:quickEntry.descriptor.label
                                property real current:Number(root.quickValues[quickEntry.descriptor.key])||0
                                readonly property real displayPosition:pressed?normalized(actual(value)):position
                                function actual(t){return root.sliderValue(quickEntry.descriptor,t)}
                                function normalized(v){return root.sliderFraction(quickEntry.descriptor,v)}
                                value:normalized(current)
                                function commitValue(){root.applyParameter(canvas.tool,quickEntry.descriptor.key,actual(value))}
                                onMoved:root.queueParameter(canvas.tool,quickEntry.descriptor.key,actual(value))
                                onPressedChanged:if(!pressed){
                                    root.flushParameter(canvas.tool,quickEntry.descriptor.key)
                                    if(Math.abs(actual(value)-current)>0.00001)commitValue()
                                }
                            }
                        }
                    }
                                    Repeater {
                        model: root.pendingActions
                        delegate: Button {
                            required property var modelData
                            text:modelData.label
                            width:root.sideDock?root.touchTarget:implicitWidth
                            height:root.touchTarget
                            contentItem:Label{text:modelData.label;wrapMode:Text.WordWrap;maximumLineCount:2;elide:Text.ElideRight;horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter;font.pixelSize:11}
                            onClicked:{settings.toolId=canvas.tool;settings.menuData=root.quickMenu;rowAction.openAction(modelData)}
                        }
                    }
                GridLayout {
                    id:quickPalette
                    objectName:"quickPaletteSection"
                    visible:root.activeColorParameter!==null
                    width:root.sideDock?root.touchTarget:implicitWidth
                    height:root.sideDock?quickRow.paletteSpace():implicitHeight
                    columns:root.sideDock?1:2
                    rowSpacing:2;columnSpacing:2
                    Rectangle {
                        visible:root.sideDock
                        Layout.columnSpan:root.sideDock?1:2
                        Layout.preferredWidth:root.touchTarget
                        Layout.preferredHeight:1
                        color:root.uiOutline
                    }
                    ToolButton {
                        id:quickColor
                        objectName:"quick-color"
                        Layout.preferredWidth:root.touchTarget;Layout.preferredHeight:root.touchTarget
                        padding:4;focusPolicy:Qt.NoFocus
                        Accessible.name:root.activeColorParameter?root.activeColorParameter.label+": "+root.hex(root.activeColor):"Color"
                        contentItem:Item {
                            Rectangle {
                                anchors.horizontalCenter:parent.horizontalCenter;anchors.top:parent.top
                                anchors.topMargin:1;width:28;height:28;radius:14
                                color:root.rgb(root.activeColor);border.color:root.uiOnSurfaceVariant
                            }
                            Shape {
                                anchors.horizontalCenter:parent.horizontalCenter;anchors.bottom:parent.bottom
                                width:10;height:6
                                preferredRendererType:Shape.CurveRenderer
                                ShapePath {
                                    strokeColor:root.uiOnSurface;strokeWidth:1.5;fillColor:"transparent"
                                    startX:0;startY:0
                                    PathLine{x:5;y:5} PathLine{x:10;y:0}
                                }
                            }
                        }
                        onClicked:if(root.activeColorParameter)root.openParameter(canvas.tool,root.activeColorParameter,quickColor,false)
                    }
                    Flickable {
                        id:quickSwatchScroll
                        objectName:"quickSwatchScroll"
                        Layout.preferredWidth:root.sideDock?root.touchTarget:Math.min(root.width-88,root.touchTarget*4)
                        Layout.preferredHeight:root.sideDock?Math.max(root.touchTarget,quickPalette.height-root.touchTarget-5):root.touchTarget
                        Layout.fillHeight:root.sideDock
                        clip:true
                        contentWidth:swatchGrid.implicitWidth
                        contentHeight:swatchGrid.implicitHeight
                        onContentHeightChanged:contentY=Math.min(contentY,Math.max(0,contentHeight-height))
                        onContentWidthChanged:contentX=Math.min(contentX,Math.max(0,contentWidth-width))
                        flickableDirection:root.sideDock?Flickable.VerticalFlick:Flickable.HorizontalFlick
                        boundsBehavior:Flickable.StopAtBounds
                        ScrollBar.vertical:ScrollBar {
                            policy:root.sideDock && quickSwatchScroll.contentHeight>quickSwatchScroll.height?ScrollBar.AlwaysOn:ScrollBar.AlwaysOff
                            width:4;padding:0
                        }
                        ScrollBar.horizontal:ScrollBar {
                            policy:!root.sideDock && quickSwatchScroll.contentWidth>quickSwatchScroll.width?ScrollBar.AsNeeded:ScrollBar.AlwaysOff
                            height:4;padding:0
                        }
                        Grid {
                            id:swatchGrid
                            columns:root.sideDock?1:Math.max(1,root.paletteEntries(root.activeColorParameter).length)
                            Repeater {
                                model:root.paletteEntries(root.activeColorParameter)
                                delegate:ToolButton {
                                    id:railSwatch
                                    required property var modelData
                                    required property int index
                                    objectName:"direct-color-"+index
                                    width:root.touchTarget;height:root.touchTarget;padding:4
                                    focusPolicy:Qt.NoFocus
                                    Accessible.name:modelData[0]
                                    property bool selected:root.hex(modelData[1])===root.hex(root.activeColor)
                                    Accessible.checkable:true;Accessible.checked:selected
                                    background:Rectangle {
                                        anchors.centerIn:parent;width:24;height:24;radius:12
                                        color:root.rgb(railSwatch.modelData[1])
                                        border.color:railSwatch.selected?root.uiPrimary:root.uiOnSurfaceVariant
                                        border.width:railSwatch.selected?2:1
                                    }
                                    contentItem:Item {
                                        ToolGlyph {
                                            anchors.centerIn:parent;visible:railSwatch.selected
                                            svg:glyphs.check
                                            ink:Number(railSwatch.modelData[1][0])+Number(railSwatch.modelData[1][1])+Number(railSwatch.modelData[1][2])>480?"#182433":"white"
                                        }
                                    }
                                    onClicked:if(root.activeColorParameter)root.applyParameter(canvas.tool,root.activeColorParameter.key,modelData[1])
                                }
                            }
                        }
                    }
                }

                }
                }
                IconButton {
                    objectName:"fullSettingsToggle"
                    visible:canvas.tools.some(t=>t.id===canvas.tool && t.menu)
                    label:"Expand tool settings"
                    Accessible.description:"Tap or swipe toward canvas to expand; swipe down to dismiss"
                    // A restrained edge indicator, with a full touch target.
                    glyph:root.sideDock?(root.dockX>0.5?glyphs.chevronLeft:glyphs.chevronRight):glyphs.chevronUp
                    Layout.row:0
                    Layout.column:root.sideDock?0:1
                    Layout.alignment:root.sideDock?(root.dockX>0.5?Qt.AlignLeft:Qt.AlignRight):Qt.AlignVCenter
                    implicitWidth:root.touchTarget;implicitHeight:root.touchTarget
                    focusPolicy:Qt.NoFocus
                    onClicked:root.toggleFullSettings()
                    DragHandler {
                        target:null
                        property point movement:Qt.point(0,0)
                        onActiveTranslationChanged:if(active)movement=activeTranslation
                        onActiveChanged:{
                            if(active)movement=Qt.point(0,0)
                            else root.settingsDisclosureSwipe(movement.x,movement.y,true)
                        }
                    }
                }
                }
            }
        }
    }
    // Center guidance within the unobstructed canvas, not beside the
    // dock. ApplicationWindow headers already reserve content-item space.
    // An in-content horizontal top dock additionally reserves its bottom edge.
    readonly property real guidanceLeft: dock.visible&&sideDock&&dockX<=0.5?dock.x+dock.width:0
    readonly property real guidanceRight: dock.visible&&sideDock&&dockX>0.5?dock.x:contentItem.width
    readonly property real guidanceTop: dock.visible&&!sideDock&&dock.y<=safeMargin?dock.y+dock.height:0
    // On platforms with an overlaid system bar, extend the tab background
    // to the top edge but keep its controls inside the safe area.
    readonly property real guidanceContentInset: Math.max(0,safeMargin-guidanceTop)
    // Guidance is not a dock layout child. Idle guidance is available in
    // the inspector; pending construction actions keep a bounded surface.
    Rectangle {
        id:interactionStrip
        objectName:"interactionStatusStrip"
        z:6
        visible:(canvas.diagnosticRecording || !!canvas.interaction.pending || (!!root.activeToolDescriptor.id && root.activeToolDescriptor.readiness!=="approved"))
        width:Math.max(1,Math.min(statusBody.implicitWidth+12,root.guidanceRight-root.guidanceLeft-16))
        height:statusBody.implicitHeight+6+root.guidanceContentInset
        x:(root.guidanceLeft+root.guidanceRight-width)/2
        y:root.guidanceTop
        radius:10;topLeftRadius:0;topRightRadius:0
        color:root.uiSurface;border.color:root.uiOutline
        // Hide the top border so the U-shaped tab joins the edge/bar.
        Rectangle {anchors.top:parent.top;anchors.left:parent.left;anchors.right:parent.right;height:1;color:parent.color}
        RowLayout {
            id:statusBody
            objectName:"interactionStatusRow"
            anchors.left:parent.left;anchors.right:parent.right;anchors.top:parent.top
            anchors.leftMargin:6;anchors.rightMargin:6;anchors.topMargin:3+root.guidanceContentInset
            spacing:4
            Label {
                visible:canvas.diagnosticRecording
                text:"● REC";color:"#a32020";font.pixelSize:11;font.bold:true
                Accessible.name:"Diagnostic recording active"
                Layout.alignment:Qt.AlignVCenter
            }
            ToolButton {
                objectName:"stopDiagnosticRecording"
                visible:canvas.diagnosticRecording;text:"Stop";font.pixelSize:11;padding:3;implicitHeight:28
                onClicked:if(canvas.stopDiagnostic())diagnosticSave.open()
            }
            Label {
                id:statusText
                objectName:"interactionStatusText"
                Layout.fillWidth:true;Layout.minimumWidth:0
                Layout.alignment:Qt.AlignVCenter
                elide:Text.ElideRight;maximumLineCount:1;font.pixelSize:11
                text:canvas.interaction.pending&&canvas.interaction.hint
                    ?canvas.interaction.hint
                    :(root.activeToolDescriptor.label||"Tool")+" · WIP"
                      +(canvas.tool==="phenix.ink.pencil"?" · "+canvas.graphitePath:"")
                color:root.uiOnSurfaceVariant
                ToolTip.visible:statusHover.hovered&&truncated
                ToolTip.text:text
                HoverHandler{id:statusHover}
            }
            ToolButton {
                objectName:"interactionStatusBack"
                text:"Back";visible:!!canvas.interaction.pending&&!!canvas.interaction.back
                font.pixelSize:11;padding:3;implicitHeight:28
                Layout.alignment:Qt.AlignVCenter
                onClicked:canvas.action(canvas.tool,canvas.interaction.back)
            }
            ToolButton {
                objectName:"interactionStatusConfirm"
                text:"Confirm";visible:!!canvas.interaction.pending&&!!canvas.interaction.confirm
                font.pixelSize:11;padding:3;implicitHeight:28
                Layout.alignment:Qt.AlignVCenter
                onClicked:canvas.action(canvas.tool,canvas.interaction.confirm)
            }
            ToolButton {
                objectName:"interactionStatusCancel"
                text:"Cancel";visible:!!canvas.interaction.pending&&!!canvas.interaction.cancel
                font.pixelSize:11;padding:3;implicitHeight:28
                Layout.alignment:Qt.AlignVCenter
                onClicked:canvas.action(canvas.tool,canvas.interaction.cancel)
            }
        }
    }
    Label {
        objectName:"canvasErrorStatus"
        width:Math.max(1,Math.min(implicitWidth,root.guidanceRight-root.guidanceLeft-16))
        x:(root.guidanceLeft+root.guidanceRight-width)/2
        y:root.guidanceTop+(interactionStrip.visible?interactionStrip.height+8:0)
        visible:canvas.error.length>0; text:canvas.error; color:"#a32020";z:6
        wrapMode:Text.WordWrap;horizontalAlignment:Text.AlignHCenter
        padding:8;topPadding:8+(interactionStrip.visible?0:root.guidanceContentInset)
        background:Rectangle{radius:8;topLeftRadius:interactionStrip.visible?8:0;topRightRadius:interactionStrip.visible?8:0;color:"#fff1f0"}
    }
    Popup {
        id:fileMenu
        x:root.popupX(root.anchorRect(dock),width,height,root.sideDock)
        y:root.popupY(root.anchorRect(dock),width,height,root.sideDock)
        width:240;modal:false;closePolicy:Popup.CloseOnEscape|Popup.CloseOnPressOutside
        ColumnLayout {
            Button{text:"Open notebook";enabled:!canvas.diagnosticRecording;Layout.fillWidth:true;onClicked:{fileMenu.close();openDialog.open()}}
            Button{
                objectName:"diagnosticRecordButton"
                text:canvas.diagnosticRecording?"Stop diagnostic recording":"Record diagnostic"
                enabled:!canvas.diagnosticAvailable;Layout.fillWidth:true
                onClicked:{
                    fileMenu.close()
                    if(canvas.diagnosticRecording){if(canvas.stopDiagnostic())diagnosticSave.open()}
                    else diagnosticConsent.open()
                }
            }
            Button{
                text:"Save pending diagnostic";visible:canvas.diagnosticAvailable;Layout.fillWidth:true
                onClicked:{fileMenu.close();diagnosticSave.open()}
            }
            Button{
                text:"Discard pending diagnostic";visible:canvas.diagnosticAvailable;Layout.fillWidth:true
                onClicked:{fileMenu.close();diagnosticDiscard.open()}
            }
            Button{objectName:"notebookPagesButton";text:"Notebook pages";Layout.fillWidth:true;onClicked:{fileMenu.close();pagePicker.open()}}
            Button{text:"Save notebook";Layout.fillWidth:true;onClicked:{fileMenu.close();canvas.save()}}
            Repeater {
                model:canvas.tools.filter(t=>t.file_input && t.file_input.length)
                delegate:Button {
                    required property var modelData
                    text:modelData.label
                    Layout.fillWidth:true
                    onClicked:{fileMenu.close();root.openTool(modelData,null)}
                }
            }
            Button{text:"Undo";visible:root.width<400;Layout.fillWidth:true;onClicked:{fileMenu.close();canvas.undo()}}
            Button{text:"Redo";visible:root.width<400;Layout.fillWidth:true;onClicked:{fileMenu.close();canvas.redo()}}
            Button{text:root.dockX>0.5?"Dock on left":"Dock on right";Layout.fillWidth:true;onClicked:{fileMenu.close();root.changeDockSide()}}
            Button{objectName:"documentPalettesButton";text:"Document colors";Layout.fillWidth:true;onClicked:{fileMenu.close();documentPalette.begin()}}
            Button{objectName:"paperSettingsButton";text:"Canvas paper";Layout.fillWidth:true;onClicked:{
                fileMenu.close()
                paperPattern.currentIndex=root.paperStyle.pattern
                customPaper.checked=root.paperStyle.customColor
                const authored=canvas.documentPaint.catalog?.paper
                paperSettings.slot=authored&&authored.slot?authored.slot:""
                paperSettings.documentColor=!!authored
                paperColor.text=authored?root.hex(authored.fallback):root.paperStyle.color
                paperX.value=root.paperStyle.x
                paperY.value=root.paperStyle.y
                paperSettings.open()
            }}
            Button{text:"Input bindings";Layout.fillWidth:true;onClicked:{fileMenu.close();inputSettings.draft=JSON.parse(JSON.stringify(canvas.bindings));inputSettings.open()}}
            CheckBox {
                text:"Finger drawing";checked:canvas.fingerDraw
                Accessible.name:"Finger drawing";Accessible.role:Accessible.CheckBox;Accessible.checked:checked
                onToggled:canvas.fingerDraw=checked
            }
            CheckBox {
                text:"Allow canvas rotation";checked:canvas.rotationEnabled
                onToggled:canvas.rotationEnabled=checked
            }
            Button {
                text:"Reset canvas rotation";Layout.fillWidth:true
                enabled:Math.abs(canvas.viewRotation)>0.000001
                onClicked:{fileMenu.close();canvas.resetViewRotation();canvas.forceActiveFocus()}
            }
            Label {
                Layout.fillWidth:true
                text:canvas.rendererVersion+"\n"+(canvas.gpuTexturesActive?"Accelerated backend":"Software backend")
                font.pixelSize:12;wrapMode:Text.WordWrap
                color:root.uiOnSurfaceVariant
            }
        }
    }
    Popup {
        id:toolLibrary
        objectName: "toolLibraryPopup"
        property string query:""
        readonly property var results:root.shownTools(query)
        width:Math.min(root.width-24,420);height:Math.min(root.safeHeight,520)
        padding:12
        x:root.popupX(root.anchorRect(dock),width,height,root.sideDock)
        y:root.popupY(root.anchorRect(dock),width,height,root.sideDock)
        modal:false;closePolicy:Popup.CloseOnEscape|Popup.CloseOnPressOutside
        background:Rectangle{radius:root.panelRadius;color:root.uiSurface;border.color:root.uiOutline}
        contentItem:ColumnLayout {
            RowLayout {
                Layout.fillWidth:true
                Label{text:"Tools";font.pixelSize:20;font.weight:Font.Medium;Layout.fillWidth:true}
                IconButton{glyph:glyphs.close;label:"Close tools";onClicked:toolLibrary.close()}
            }
            RowLayout {
                Layout.fillWidth:true
                TextField {
                    id:toolSearch
                    objectName:"toolSearchField"
                    placeholderText:"Find a tool"
                    Layout.fillWidth:true
                    text:toolLibrary.query
                    onTextEdited:toolLibrary.query=text
                }
                IconButton {
                    objectName:"clearToolSearch"
                    visible:toolLibrary.query.length>0
                    glyph:glyphs.close
                    label:"Clear search"
                    onClicked:{toolLibrary.query="";toolSearch.text=""}
                }
            }
            ScrollView {
                id:categoryScroll
                objectName:"toolCategoryScroll"
                visible:!toolLibrary.query.trim()
                Layout.fillWidth:true
                Layout.preferredHeight:Math.min(144,categoryFlow.implicitHeight)
                clip:true
                contentWidth:availableWidth
                ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
                ScrollBar.vertical.policy:contentHeight>availableHeight+1?ScrollBar.AlwaysOn:ScrollBar.AlwaysOff
                Flow {
                    id:categoryFlow
                    width:categoryScroll.availableWidth-8
                    spacing:4
                    Repeater {
                        model:root.groups()
                        delegate:Button {
                            id:categoryButton
                            required property var modelData
                            objectName:"tool-category-"+modelData
                            text:modelData
                            highlighted:root.toolGroup===modelData
                            implicitHeight:root.touchTarget
                            implicitWidth:Math.min(categoryFlow.width,Math.max(52,categoryLabel.implicitWidth+22))
                            Accessible.checkable:true
                            Accessible.checked:highlighted
                            contentItem:Label {
                                id:categoryLabel
                                text:categoryButton.text
                                color:root.uiOnSurface
                                horizontalAlignment:Text.AlignHCenter
                                verticalAlignment:Text.AlignVCenter
                                wrapMode:Text.WordWrap
                            }
                            background:Rectangle {
                                radius:10
                                color:categoryButton.highlighted?root.uiSelected:root.uiContainer
                                border.width:categoryButton.activeFocus?2:0
                                border.color:root.uiFocus
                                Rectangle {
                                    anchors.fill:parent;radius:parent.radius
                                    color:root.uiOnSurface
                                    opacity:categoryButton.down?0.12:categoryButton.hovered?0.08:0
                                }
                            }
                            onClicked:{root.toolGroup=modelData;toolLibrary.query="";toolSearch.text=""}
                        }
                    }
                }
            }
            Label {
                visible:toolLibrary.query.trim().length>0
                text:toolLibrary.results.length+" matching tools"
                color:root.uiOnSurfaceVariant
                font.pixelSize:12
            }
            Label {
                objectName:"emptyToolSearch"
                visible:toolLibrary.results.length===0
                Layout.fillWidth:true
                Layout.fillHeight:true
                horizontalAlignment:Text.AlignHCenter
                verticalAlignment:Text.AlignVCenter
                wrapMode:Text.WordWrap
                color:root.uiOnSurfaceVariant
                text:"No matching tools. Try another name."
            }
            Flickable {
                id:libraryScroll
                objectName:"toolLibraryFlickable"
                visible:toolLibrary.results.length>0
                Layout.fillWidth:true;Layout.fillHeight:true;clip:true
                readonly property real availableWidth:Math.max(1,width-14)
                contentWidth:availableWidth
                contentHeight:libraryGrid.implicitHeight
                flickableDirection:Flickable.VerticalFlick
                boundsBehavior:Flickable.StopAtBounds
                ScrollBar.vertical:ScrollBar {
                    parent:libraryScroll
                    x:libraryScroll.width-width
                    y:0
                    height:libraryScroll.height
                    width:10
                    policy:libraryScroll.contentHeight>libraryScroll.height?ScrollBar.AlwaysOn:ScrollBar.AlwaysOff
                }
                GridLayout {
                    id:libraryGrid
                    width:libraryScroll.availableWidth
                    columns:Math.max(2,Math.floor(width/118))
                    columnSpacing:6;rowSpacing:6
                    Repeater {
                        model:toolLibrary.results
                        delegate:Rectangle {
                            id:toolTile
                            required property var modelData
                            Layout.fillWidth:true;Layout.preferredWidth:100;Layout.preferredHeight:128
                            radius:12
                            property bool selected:canvas.tool===modelData.id
                            color:selected?root.uiSelected:root.uiContainer
                            border.color:selected?root.uiFocus:root.uiOutline
                            ToolButton {
                                id:tileAction
                                objectName:"library-tool-"+toolTile.modelData.id
                                anchors.left:parent.left;anchors.right:parent.right
                                anchors.bottom:parent.bottom;anchors.top:tilePin.bottom
                                padding:4
                                Accessible.name:toolTile.modelData.label
                                Accessible.checkable:true
                                Accessible.checked:toolTile.selected
                                contentItem:Item {
                                    Column {
                                        width:parent.width
                                        anchors.verticalCenter:parent.verticalCenter
                                        spacing:4
                                        ToolGlyph {
                                            anchors.horizontalCenter:parent.horizontalCenter
                                            svg:toolTile.modelData.icon||""
                                            colorSample:toolTile.modelData.icon_color_sample||""
                                            sampleColorHex:colorSample?root.hex(root.toolColor(toolTile.modelData.id,root.colorRevision)):""
                                            ink:colorSample?root.uiOnSurface:(toolTile.selected?root.uiPrimary:root.uiOnSurface)
                                        }
                                        Label {width:parent.width;horizontalAlignment:Text.AlignHCenter;wrapMode:Text.WordWrap;maximumLineCount:2;elide:Text.ElideRight;text:toolTile.modelData.label;font.pixelSize:13;font.weight:toolTile.selected?Font.Medium:Font.Normal;color:root.uiOnSurface}
                                    }
                                }
                                background:Rectangle {
                                    radius:10;color:root.uiOnSurface
                                    opacity:tileAction.down?0.12:tileAction.activeFocus?0.10:tileAction.hovered?0.08:0
                                }
                                onClicked:{toolLibrary.close();root.openTool(toolTile.modelData)}
                            }
                            Label {
                                objectName:"library-readiness-"+toolTile.modelData.id
                                anchors.left:parent.left;anchors.leftMargin:6;anchors.top:parent.top;anchors.topMargin:8
                                text:toolTile.modelData.readiness==="approved"?"Viable":"WIP"
                                color:root.uiOnSurfaceVariant;font.pixelSize:11
                                Accessible.name:toolTile.modelData.readiness==="approved"?"User approved":"Work in progress"
                            }
                            IconButton {
                                anchors.top:parent.top;anchors.right:parent.right
                                width:root.touchTarget;height:root.touchTarget
                                id:tilePin
                                objectName:"library-pin-"+toolTile.modelData.id
                                property bool pinned:root.pins.includes(toolTile.modelData.id)
                                label:(pinned?"Unpin ":"Pin ")+toolTile.modelData.label
                                checked:pinned
                                glyph:pinned?glyphs.pushPin:glyphs.addSmall
                                onClicked:root.togglePin(toolTile.modelData.id)
                            }
                        }
                    }
                }
            }
        }
    }
    // A single wheel layout consumes the same plugin parameter descriptors
    // and shared palette as the rest of the UI. Angular sectors are stable
    // throughout an invocation; radial movement changes only the latched key.
    Popup {
        id:radialWheel
        objectName:"radialQuickSettings"
        parent:root.contentItem
        width:Math.max(1,Math.min(designDiameter,root.width-16,root.safeHeight-16))
        height:width
        padding:0
        modal:true;dim:false;focus:true;z:45
        closePolicy:Popup.CloseOnEscape|Popup.CloseOnPressOutside
        background:Item{}
        property string toolId:""
        property var panel:({})
        property var quickControls:[]
        // The home wheel is divided evenly over the visible descriptors
        // sampled on open. Paint and pointer selection use the same sectors.
        readonly property real quickStep:360/Math.max(1,quickControls.length+(colorParameter?1:0))
        readonly property var sectors:quickControls.map((entry,i)=>({
            parameter:entry.parameter,start:i*quickStep,end:(i+1)*quickStep,
            mid:(i+.5)*quickStep,inner:innerRadius,outer:outerRadius,key:"setting-"+i
        }))
        readonly property var currentPaletteRgb:colorParameter?root.resolvedBrushColor(panel.values,colorParameter.key):null
        property var swatches:[]
        property bool paletteOverflow:false
        property bool paletteOpen:false
        readonly property var choiceSectors:sectors.filter(e=>e.parameter.kind.type==="choice")
        property bool customColorMode:false
        readonly property real paletteStep:16.5
        readonly property real paletteAngle:360-quickStep/2
        readonly property real paletteCustomAngle:paletteAngle+(swatches.length+(paletteOverflow?1:0))*paletteStep/2
        readonly property var paletteParent:colorParameter?({
            key:"palette",start:360-quickStep,end:360,mid:paletteAngle,
            inner:innerRadius,outer:outerRadius
        }):null
        readonly property var paletteItems:{
            if(!colorParameter)return []
            // Center the full fan on Color. Keep angles unwrapped for
            // painting and use circular distance for hits across 0/360.
            // Swatches are sampled on open, so targets don't move mid-gesture.
            const items=[{key:"custom",label:qsTr("Custom…")}]
            for(let i=0;i<swatches.length;i++)items.push({key:"swatch-"+i,rgb:swatches[i][1]})
            if(paletteOverflow)items.push({key:"all",label:qsTr("All colors")})
            return items.map((item,index)=>{
                const mid=paletteCustomAngle-index*paletteStep
                return Object.assign(item,{mid,start:mid-paletteStep/2,end:mid+paletteStep/2,
                                           inner:outerRadius,outer:outerRadius+ringThickness})
            })
        }
        property var colorParameter:null
        property var groups:[]
        // Rings retain their geometry for the entire invocation. A branch is
        // an ordered stack of entry sectors, not a series of replacement pages.
        property var rings:[]
        property var branch:[]
        readonly property int page:rings.length // zero = quick settings
        readonly property int navigationDepth:treeDepth(groups)
        readonly property var navigationItems:rings.reduce((all,ring)=>all.concat(ring),[])
        readonly property var toolDescriptor:canvas.tools.find(t=>t.id===toolId)||({})
        property int activeSector:-1
        property int activeThumb:-1
        property real thumbOffset:0
        readonly property real rangeStart:innerRadius+17
        readonly property real rangeEnd:outerRadius-58
        property bool navigating:false
        property var lastPosition:null
        property var pendingBack:null
        property var reopenGuard:null
        property string highlighted:""
        readonly property real boundarySlop:8/wheelScale
        readonly property real reopenTravel:12/wheelScale
        Timer {
            id:backGrace
            interval:100
            repeat:false
            onTriggered:radialWheel.confirmBack()
        }
        readonly property real outerRadius:180
        readonly property real innerRadius:48
        readonly property real ringThickness:66
        readonly property real navigationTarget:66
        // Reserve stable space for the deepest ring before the gesture.
        // Fit the whole wheel on compact displays, not individual rings.
        readonly property real designDiameter:2*(Math.max(outerRadius+(colorParameter?ringThickness:0),ringBoundary(navigationDepth))+8)
        readonly property real wheelScale:width/designDiameter
        readonly property real center:designDiameter/2
        // One layout for the navigation glyph and its painted label, in
        // logical design units shared by rendering and hit testing.
        function sectorTextBox(a,b,halfHeight,r1,r2){
            const ri=r1===undefined?innerRadius:r1,ro=r2===undefined?outerRadius:r2
            const t=((a+b)/2-90)*Math.PI/180,ux=Math.cos(t),uy=Math.sin(t)
            const cosHalf=Math.cos(Math.min(89,(b-a)/2-2)*Math.PI/180)
            function fits(x,y,w){
                // The nearest point of the rectangle must clear
                // the hub; its four corners must clear the rim
                // and both straight sector boundaries.
                if(Math.hypot(Math.max(0,Math.abs(x)-w),Math.max(0,Math.abs(y)-halfHeight))<ri+3)return false
                for(const dx of [-w,w])for(const dy of [-halfHeight,halfHeight]){
                    const px=x+dx,py=y+dy,r=Math.hypot(px,py)
                    if(r>ro-3||px*ux+py*uy<r*cosHalf)return false
                }
                return true
            }
            let bestWidth=0,bestRadius=0
            for(let r=ri+halfHeight;r<=ro-halfHeight;r+=3){
                let lo=0,hi=70
                if(!fits(ux*r,uy*r,0))continue
                for(let j=0;j<8;j++){
                    const m=(lo+hi)/2
                    if(fits(ux*r,uy*r,m))lo=m
                    else hi=m
                }
                if(lo>bestWidth){bestWidth=lo;bestRadius=r}
            }
            return {x:center+ux*bestRadius,y:center+uy*bestRadius,halfWidth:bestWidth}
        }
        function children(node){return node.members||[]}
        function treeDepth(items){
            let depth=0
            for(const item of items)depth=Math.max(depth,1+treeDepth(children(item)))
            return depth
        }
        function angleDelta(a,b){return ((a-b+540)%360+360)%360-180}
        function ringBoundary(depth){return innerRadius+ringThickness*depth}
        function layoutRing(items,depth,parent){
            const ri=ringBoundary(depth),ro=ringBoundary(depth+1)
            const radius=(ri+ro)/2
            // Reserve enough tangential space for a comfortable target and
            // label; spread only the root over the whole circle by default.
            const step=parent?Math.min(360/items.length,Math.max(24,2*Math.asin(Math.min(1,navigationTarget/(2*radius)))*180/Math.PI)):360/items.length
            const origin=parent?parent.mid-items.length*step/2:0
            return items.map((node,index)=>({
                node,index,depth,inner:ri,outer:ro,
                start:origin+index*step,end:origin+(index+1)*step,
                mid:origin+(index+.5)*step,key:depth+":"+index
            }))
        }
        function navigationTextBox(entry){
            // Fit the icon and up to two label lines as one upright block.
            // Keep a gap even with a Qt font's full ascent and descent.
            const box=sectorTextBox(entry.start,entry.end,23,entry.inner,entry.outer)
            if(box.halfWidth>=10)
                return {x:box.x,y:box.y,halfWidth:box.halfWidth,
                        glyphCenter:box.y-13,glyphSize:20,firstBaseline:box.y+10,lineStep:10}
            // If a densely populated ring has room for only the glyph,
            // keep it centered and intact instead of shrinking the tool.
            const icon=sectorTextBox(entry.start,entry.end,10,entry.inner,entry.outer)
            return {x:icon.x,y:icon.y,halfWidth:0,glyphCenter:icon.y,
                    glyphSize:icon.halfWidth>=10?20:0,firstBaseline:0,lineStep:10}
        }
        function containsTool(node){
            const members=children(node)
            return members.length?members.some(containsTool):node.id===toolId
        }
        function inAngle(entry,angle){
            const half=(entry.end-entry.start)/2
            return half>=180||Math.abs(angleDelta(angle,entry.mid))<=half
        }
        function hitRing(pos,ring){
            if(!ring||!ring.length||pos.r<ring[0].inner||pos.r>ring[0].outer)return null
            return ring.find(e=>inAngle(e,pos.angle))||null
        }
        function currentHit(pos){return hitRing(pos,paletteOpen?paletteItems:rings[rings.length-1])}
        function returnParent(){return paletteOpen?paletteParent:branch[branch.length-1]}
        function expandable(entry){return entry&&(entry.key==="palette"||(entry.node&&children(entry.node).length))}
        function entryHit(pos){
            if(page===0){
                return !paletteOpen&&insideSector(paletteParent,pos)?paletteParent:null
            }
            return currentHit(pos)
        }
        function clearBack(){backGrace.stop();pendingBack=null}
        function resetNavigation(){
            clearBack();reopenGuard=null;rings=[];branch=[];paletteOpen=false;customColorMode=false;navigating=false;lastPosition=null;highlighted=""
        }
        function enterSelection(){
            if(!groups.length)return false
            paletteOpen=false;rings=[layoutRing(groups,0,null)];branch=[]
            return true
        }
        function expand(entry){
            if(entry.key==="palette"){
                clearBack();reopenGuard=null;paletteOpen=true
                return
            }
            const members=children(entry.node)
            if(!members.length)return
            clearBack();reopenGuard=null
            branch=branch.concat([entry])
            rings=rings.concat([layoutRing(members,entry.depth+1,entry)])
        }
        function insideSector(entry,pos){
            return entry&&pos&&pos.r>=entry.inner&&pos.r<entry.outer&&inAngle(entry,pos.angle)
        }
        function sectorInset(entry,pos){
            const half=(entry.end-entry.start)/2
            const side=half>=180?Infinity:pos.r*Math.sin(Math.min(90,half-Math.abs(angleDelta(pos.angle,entry.mid)))*Math.PI/180)
            return Math.min(pos.r-entry.inner,entry.outer-pos.r,side)
        }
        function popRing(pos){
            const entry=returnParent()
            clearBack()
            if(paletteOpen)paletteOpen=false
            else {
                branch=branch.slice(0,-1)
                rings=rings.slice(0,-1)
            }
            reopenGuard={entry,lowRadius:pos.r}
        }
        function confirmBack(){
            if(!pendingBack||!lastPosition||!navigating)return
            if(insideSector(pendingBack,lastPosition))popRing(lastPosition)
            else clearBack()
            updateHighlight(lastPosition)
            wheelPaint.requestPaint()
        }
        function updateHighlight(pos){
            const hit=currentHit(pos)
            highlighted=hit?hit.key:""
        }
        // Process a continuous pointer path, including segments spanning
        // multiple rings between coalesced move events.
        function navigateTo(pos,previous,pressedHere){
            const outward=previous&&pos.r>previous.r
            const entry=returnParent()
            if(entry){
                if(!insideSector(entry,pos))clearBack()
                else {
                    if(!pendingBack&&(pressedHere||!insideSector(entry,previous))){
                        pendingBack=entry
                        backGrace.restart()
                    }
                    if(pendingBack&&sectorInset(entry,pos)>=boundarySlop){
                        popRing(pos)
                        updateHighlight(pos)
                        return
                    }
                }
            }
            if(reopenGuard){
                // Start inside the same parent; keep counting through its
                // outer rim, but discard travel through the hub or a sibling.
                const {entry,lowRadius}=reopenGuard
                let low=null
                if(inAngle(entry,pos.angle)&&pos.r>=entry.inner){
                    if(lowRadius!==null)low=Math.min(lowRadius,pos.r)
                    else if(insideSector(entry,pos))low=pos.r
                }
                if(!pressedHere&&low!==null&&outward&&pos.r-low>=reopenTravel){
                    expand(entry)
                    updateHighlight(pos)
                    return
                }
                reopenGuard={entry,lowRadius:low}
            }
            const hit=entryHit(pos)
            if(expandable(hit)&&
               (pressedHere||((!reopenGuard||hit.key!==reopenGuard.entry.key)&&(!previous||pos.r>=previous.r))))expand(hit)
            updateHighlight(pos)
        }
        function moveNavigation(pos){
            if(!navigating)return
            if(!lastPosition){lastPosition=pos;return}
            const from=lastPosition,dx=pos.x-from.x,dy=pos.y-from.y
            const count=Math.max(1,Math.ceil(Math.hypot(dx,dy)/Math.max(2,boundarySlop/2)))
            if(dx||dy){
                for(let i=1;i<=count;i++){
                    const next=polarPosition(from.x+dx*i/count,from.y+dy*i/count)
                    navigateTo(next,lastPosition,false)
                    lastPosition=next
                }
            }
            wheelPaint.requestPaint()
        }
        function openFor(tool,position){
            const menu=canvas.menu(tool)
            if(tool!==canvas.tool||!menu.radial)return false
            toolId=tool;panel=menu.panel||({values:{}})
            groups=menu.radial.groups||[]
            resetNavigation()
            quickControls=menu.radial.sectors||[]
            colorParameter=menu.radial.palette||null
            const colors=colorParameter?root.paletteEntries(colorParameter):[]
            swatches=colors.slice(0,10)
            paletteOverflow=colors.length>swatches.length || (colorParameter?.key==="color" &&
                panel.values.color_slot!==undefined && root.documentSlotKeys.length>0)
            if(!sectors.length&&!colorParameter&&!groups.length)return false
            activeSector=-1;activeThumb=-1
            const at=root.contentItem.mapFromItem(null,position.x,position.y)
            x=Math.max(8,Math.min(root.width-width-8,at.x-width/2))
            y=Math.max(root.safeMargin+8,Math.min(root.height-root.safeBottomMargin-height-8,at.y-height/2))
            open()
            wheelPaint.requestPaint()
            return true
        }
        function fraction(parameter){
            return root.sliderFraction(parameter,panel.values[parameter.key])
        }
        function rangeAxis(sector){
            const angle=(sector.mid-90)*Math.PI/180
            return Qt.point(Math.cos(angle),Math.sin(angle))
        }
        function rangeRadius(sector,thumb){
            const parameter=sector.parameter
            return rangeStart+(rangeEnd-rangeStart)*root.sliderFraction(parameter,panel.values[parameter.key][thumb])
        }
        function rangeHandle(sector,thumb){
            const axis=rangeAxis(sector),radius=rangeRadius(sector,thumb)
            // Slightly offset the grips sideways; both still read the same radial track.
            // This keeps either grip separately selectable when the values are equal.
            const offset=(thumb===0?-1:1)*Math.min(11,radius*Math.tan((sector.end-sector.start)*Math.PI/540))
            return Qt.point(axis.x*radius-axis.y*offset,axis.y*radius+axis.x*offset)
        }
        function rangeProjection(sector,pos){
            const axis=rangeAxis(sector)
            return pos.x*axis.x+pos.y*axis.y
        }
        function chooseAdjustment(pos){
            if(activeSector<0)return
            const sector=sectors[activeSector],p=sector.parameter,current=panel.values[p.key]
            let value
            if(activeThumb>=0){
                const radius=rangeProjection(sector,pos)+thumbOffset
                const next=root.sliderValue(p,(radius-rangeStart)/(rangeEnd-rangeStart))
                const ordered=activeThumb===0?Math.min(next,current[1]):Math.max(next,current[0])
                if(Math.abs(ordered-current[activeThumb])<1e-8)return
                value=activeThumb===0?[ordered,current[1]]:[current[0],ordered]
            }else{
                value=root.sliderValue(p,(pos.r-innerRadius)/(outerRadius-innerRadius))
                if(value===current)return
            }
            const values=Object.assign({},panel.values)
            values[p.key]=value
            panel=Object.assign({},panel,{values:values})
            root.queueParameter(toolId,p.key,value)
            wheelPaint.requestPaint()
        }
        function polarPosition(x,y){
            return {x,y,r:Math.hypot(x,y),angle:(Math.atan2(y,x)*180/Math.PI+450)%360}
        }
        function positionAt(px,py){
            return polarPosition(px/wheelScale-center,py/wheelScale-center)
        }
        function startAt(px,py){
            const pos=positionAt(px,py)
            // A stationary pointer-down in the hub switches modes before
            // any motion or release. The MouseArea retains the same grab.
            if(page!==0||(pos.r<innerRadius&&enterSelection())||paletteOpen||entryHit(pos)){
                navigating=true;lastPosition=pos;clearBack();reopenGuard=null
                navigateTo(pos,null,true)
                wheelPaint.requestPaint();return
            }
            if(pos.r<innerRadius||pos.r>outerRadius+7){close();return}
            const indexOfSector=sectors.findIndex(s=>pos.angle>=s.start&&pos.angle<s.end)
            if(indexOfSector<0)return
            const sector=sectors[indexOfSector],kind=sector.parameter.kind.type
            if(kind==="number"){
                activeSector=indexOfSector
                chooseAdjustment(pos)
            }else if(kind==="range"){
                const distance=point=>Math.hypot(pos.x-point.x,pos.y-point.y)
                activeSector=indexOfSector
                activeThumb=distance(rangeHandle(sector,0))<=distance(rangeHandle(sector,1))?0:1
                thumbOffset=rangeRadius(sector,activeThumb)-rangeProjection(sector,pos)
                wheelPaint.requestPaint()
            }
        }
        function applyPaletteTarget(target){
            const id=toolId
            const parameter=colorParameter
            if(target.rgb){
                if(root.applyParameter(id,parameter.key,target.rgb))close()
                return
            }
            if(target.key==="custom"){
                customColorMode=true
                radialPicker.begin(currentPaletteRgb)
            }else if(target.key==="all"){
                close()
                Qt.callLater(()=>root.openParameter(id,parameter,radialWheel.contentItem,false))
            }
        }
        function dragAt(px,py){
            const pos=positionAt(px,py)
            if(activeSector>=0)chooseAdjustment(pos)
            else moveNavigation(pos)
        }
        function finishAt(px,py){
            const pos=positionAt(px,py)
            if(activeSector>=0){
                chooseAdjustment(pos)
                root.flushParameter(toolId,sectors[activeSector].parameter.key)
            }
            if(navigating){
                moveNavigation(pos)
                const target=currentHit(pos)
                // Never activate a hidden ancestor, folder or empty space.
                if(target&&paletteOpen)applyPaletteTarget(target)
                else if(target&&!children(target.node).length){
                    const id=target.node.id
                    close()
                    Qt.callLater(()=>canvas.activate(id))
                }
            }
            clearBack();reopenGuard=null;activeSector=-1;activeThumb=-1;navigating=false;lastPosition=null;highlighted=""
            wheelPaint.requestPaint()
        }
        function cancelAt(){
            if(activeSector>=0)root.flushParameter(toolId,sectors[activeSector].parameter.key)
            clearBack();reopenGuard=null;activeSector=-1;activeThumb=-1;navigating=false;lastPosition=null;highlighted=""
            wheelPaint.requestPaint()
        }
        onClosed:{
            if(activeSector>=0)root.flushParameter(toolId,sectors[activeSector].parameter.key)
            activeSector=-1;activeThumb=-1;resetNavigation();canvas.forceActiveFocus()
        }
        contentItem:Item{
            Canvas {
                id:wheelPaint
                visible:!radialWheel.customColorMode
                anchors.fill:parent
                renderTarget:Canvas.Image
                antialiasing:true
                onWidthChanged:requestPaint()
                onHeightChanged:requestPaint()
                onPaint:{
                    const ctx=getContext("2d");ctx.reset()
                    ctx.clearRect(0,0,width,height)
                    ctx.scale(radialWheel.wheelScale,radialWheel.wheelScale)
                    const c=radialWheel.center,inner=radialWheel.innerRadius,outer=radialWheel.outerRadius
                    const radians=a=>(a-90)*Math.PI/180
                    function wedge(a,b,r1,r2,fill,stroke){
                        if(r2<=r1||b<=a)return
                        ctx.beginPath()
                        ctx.arc(c,c,r2,radians(a),radians(b),false)
                        ctx.arc(c,c,r1,radians(b),radians(a),true)
                        ctx.closePath();ctx.fillStyle=fill;ctx.fill()
                        if(stroke){ctx.strokeStyle=stroke;ctx.lineWidth=1.5;ctx.stroke()}
                    }
                    function label(a,r,text,size,color){
                        const t=radians(a)
                        ctx.font=size+"px sans-serif";ctx.textAlign="center";ctx.textBaseline="middle"
                        ctx.fillStyle=color;ctx.fillText(String(text),c+Math.cos(t)*r,c+Math.sin(t)*r)
                    }
                    // Keep text upright, but fit its entire rectangular block
                    // inside the annular sector. Radial offsets alone make
                    // labels and values collide in horizontal wedges.
                    function sectorLabel(a,b,title,value,withIcon,entry,labelBand){
                        const hasValue=value!==undefined
                        const labelHeight=labelBand!==undefined?10:hasValue?18:12
                        const box=entry?radialWheel.navigationTextBox(entry):radialWheel.sectorTextBox(a,b,labelHeight,labelBand,outer)
                        if(box.halfWidth<3)return
                        const x=box.x,y=box.y,maxWidth=2*box.halfWidth-2
                        ctx.textAlign="center";ctx.textBaseline="middle";ctx.fillStyle="white"
                        function elide(s){
                            if(ctx.measureText(s).width<=maxWidth)return s
                            while(s.length&&ctx.measureText(s+"…").width>maxWidth)s=s.slice(0,-1)
                            return ctx.measureText(s+"…").width<=maxWidth?s+"…":""
                        }
                        ctx.font=(labelBand===undefined?10:9)+"px sans-serif"
                        title=String(title)
                        let lines=[title]
                        if(labelBand===undefined&&ctx.measureText(title).width>maxWidth){
                            const words=title.split(" ")
                            let score=Infinity
                            for(let j=1;j<words.length;j++){
                                const first=words.slice(0,j).join(" "),second=words.slice(j).join(" ")
                                const width=Math.max(ctx.measureText(first).width,ctx.measureText(second).width)
                                if(width<score){score=width;lines=[first,second]}
                            }
                        }
                        if(withIcon)ctx.textBaseline="alphabetic"
                        const startY=withIcon?box.firstBaseline:y-(lines.length-1)*6-(hasValue?(labelBand===undefined?6:5):0)
                        const lineStep=withIcon?box.lineStep:12
                        for(let j=0;j<lines.length;j++)ctx.fillText(elide(lines[j]),x,startY+j*lineStep)
                        if(hasValue){
                            ctx.font=(labelBand===undefined?11:9)+"px sans-serif"
                            ctx.fillText(elide(String(value)),x,y+(labelBand===undefined?(lines.length===2?12:7):5))
                        }
                    }
                    const accent=root.uiFocus
                    function paintRange(sector,active){
                        const axis=radialWheel.rangeAxis(sector)
                        const track=(lo,hi,color,lineWidth)=>{
                            ctx.beginPath();ctx.moveTo(c+axis.x*lo,c+axis.y*lo)
                            ctx.lineTo(c+axis.x*hi,c+axis.y*hi)
                            ctx.strokeStyle=color;ctx.lineWidth=lineWidth;ctx.stroke()
                        }
                        track(radialWheel.rangeStart,radialWheel.rangeEnd,"#a9b5c1",3)
                        track(radialWheel.rangeRadius(sector,0),radialWheel.rangeRadius(sector,1),accent,5)
                        for(let thumb=0;thumb<2;thumb++){
                            const point=radialWheel.rangeHandle(sector,thumb)
                            const radius=radialWheel.rangeRadius(sector,thumb)
                            ctx.beginPath();ctx.moveTo(c+axis.x*radius,c+axis.y*radius)
                            ctx.lineTo(c+point.x,c+point.y);ctx.strokeStyle="white";ctx.lineWidth=1.5;ctx.stroke()
                            ctx.beginPath();ctx.arc(c+point.x,c+point.y,8,0,2*Math.PI)
                            ctx.fillStyle=active&&radialWheel.activeThumb===thumb?accent:thumb===0?"#37414d":"white";ctx.fill()
                            ctx.strokeStyle="white";ctx.lineWidth=2;ctx.stroke()
                        }
                    }
                    const sectors=radialWheel.sectors
                    const items=radialWheel.navigationItems
                    if(radialWheel.page!==0){
                        for(const entry of items){
                            const selected=radialWheel.containsTool(entry.node)
                            const expanded=radialWheel.branch.some(e=>e.key===entry.key)
                            const hot=radialWheel.highlighted===entry.key
                            wedge(entry.start+1,entry.end-1,entry.inner,entry.outer,selected||expanded||hot?accent:"#37414d",expanded?"white":null)
                            sectorLabel(entry.start,entry.end,entry.node.label,undefined,true,entry)
                        }
                        return
                    }
                    for(let i=0;i<sectors.length;i++){
                        const sector=sectors[i],p=sector.parameter,a=sector.start,b=sector.end
                        if(p.kind.type==="choice")continue
                        wedge(a+1,b-1,inner,outer,"#37414d")
                        if(p.kind.type==="range")paintRange(sector,radialWheel.activeSector===i)
                        else wedge(a+1,b-1,inner,inner+(outer-inner)*radialWheel.fraction(p),accent)
                        if(radialWheel.activeSector===i){
                            ctx.beginPath();ctx.arc(c,c,outer-1,radians(a+1),radians(b-1));ctx.strokeStyle="white";ctx.lineWidth=2;ctx.stroke()
                        }
                        sectorLabel(a,b,p.label,root.parameterLabel(p,radialWheel.panel.values[p.key]),
                                    false,null,p.kind.type==="range"?radialWheel.rangeEnd+8:undefined)
                    }
                    const palette=radialWheel.paletteParent
                    if(palette){
                        const current=root.hex(radialWheel.currentPaletteRgb)
                        const box=radialWheel.sectorTextBox(palette.start,palette.end,23,inner,outer)
                        wedge(palette.start+1,palette.end-1,inner,outer,radialWheel.paletteOpen?accent:"#37414d",
                              radialWheel.paletteOpen?"white":null)
                        ctx.beginPath();ctx.arc(box.x,box.y-10,12,0,2*Math.PI)
                        ctx.fillStyle=current;ctx.fill();ctx.strokeStyle="white";ctx.lineWidth=1.5;ctx.stroke()
                        ctx.font="11px sans-serif";ctx.textAlign="center";ctx.textBaseline="middle"
                        ctx.fillStyle="white";ctx.fillText(qsTr("Color"),box.x,box.y+13)
                        if(radialWheel.paletteOpen)for(const item of radialWheel.paletteItems){
                            const color=item.rgb?root.hex(item.rgb):null
                            const hot=radialWheel.highlighted===item.key
                            wedge(item.start+1,item.end-1,item.inner,item.outer,color||(hot?accent:"#37414d"),
                                  hot||color===current?"white":"#222831")
                            if(item.label){
                                const textBox=radialWheel.sectorTextBox(item.start,item.end,13,item.inner,item.outer)
                                ctx.font="10px sans-serif";ctx.textAlign="center";ctx.textBaseline="middle"
                                ctx.fillStyle="white"
                                if(item.key==="all"){
                                    ctx.fillText(qsTr("All"),textBox.x,textBox.y-6)
                                    ctx.fillText(qsTr("colors"),textBox.x,textBox.y+6)
                                }else ctx.fillText(item.label,textBox.x,textBox.y)
                            }else if(color===current){
                                const angle=radians(item.mid),r=(item.inner+item.outer)/2
                                const x=c+Math.cos(angle)*r,y=c+Math.sin(angle)*r
                                ctx.beginPath();ctx.arc(x,y,9,0,2*Math.PI);ctx.fillStyle="#222831";ctx.fill()
                                ctx.font="12px sans-serif";ctx.textAlign="center";ctx.textBaseline="middle"
                                ctx.fillStyle="white";ctx.fillText("✓",x,y)
                            }
                        }
                    }
                    ctx.beginPath();ctx.arc(c,c,inner-4,0,2*Math.PI);ctx.fillStyle="#faf9f4";ctx.fill()
                    ctx.strokeStyle="#718094";ctx.lineWidth=2;ctx.stroke()
                    if(radialWheel.groups.length)label(90,35,"⌄",14,"#303842")
                }
            }
            PreviewTrack {
                id:radialPreview
                objectName:"radialLiveStroke"
                anchors.centerIn:parent
                width:76*radialWheel.wheelScale;height:40*radialWheel.wheelScale
                sample:true;sampleHeight:Math.round(height)
                toolId:radialWheel.toolId;values:radialWheel.panel.values||({})
                visible:radialWheel.page===0&&!radialWheel.customColorMode
                previewEnabled:radialWheel.visible&&visible
            }
            ToolGlyph{
                anchors.centerIn:parent
                visible:radialWheel.page===0&&!radialWheel.customColorMode&&!radialPreview.renderedPreview
                svg:radialWheel.toolDescriptor.icon||""
                colorSample:radialWheel.toolDescriptor.icon_color_sample||""
                sampleColorHex:colorSample?root.hex(root.toolColor(radialWheel.toolId,root.colorRevision)):""
                ink:"#303842"
                width:28*radialWheel.wheelScale;height:width
            }
            Repeater {
                model:radialWheel.navigationItems
                delegate:ToolGlyph{
                    required property var modelData
                    readonly property var labelBox:radialWheel.navigationTextBox(modelData)
                    visible:labelBox.glyphSize>0
                    width:radialWheel.wheelScale*labelBox.glyphSize;height:width
                    x:labelBox.x*radialWheel.wheelScale-width/2
                    y:labelBox.glyphCenter*radialWheel.wheelScale-height/2
                    readonly property var toolDescriptor:canvas.tools.find(t=>t.id===modelData.node.id)||({})
                    objectName:"radialGlyph-"+modelData.node.id
                    svg:modelData.node.icon||""
                    colorSample:toolDescriptor.icon_color_sample||""
                    sampleColorHex:colorSample?root.hex(root.toolColor(toolDescriptor.id,root.colorRevision)):""
                    sampleBackdrop:radialWheel.containsTool(modelData.node)||radialWheel.branch.some(e=>e.key===modelData.key)||
                        radialWheel.highlighted===modelData.key?root.uiFocus:"#37414d"
                    ink:"white"
                }
            }
            MouseArea {
                objectName:"radialSectorInput"
                enabled:!radialWheel.customColorMode
                anchors.fill:parent
                preventStealing:true
                onPressed:mouse=>radialWheel.startAt(mouse.x,mouse.y)
                onPositionChanged:mouse=>{if(pressed)radialWheel.dragAt(mouse.x,mouse.y)}
                onReleased:mouse=>radialWheel.finishAt(mouse.x,mouse.y)
                onCanceled:radialWheel.cancelAt()
            }
            Repeater {
                model:radialWheel.choiceSectors
                delegate:RadialChoiceWedge {
                    required property var modelData
                    id:settingWedge
                    objectName:"radialChoiceWedge-"+modelData.parameter.key
                    anchors.fill:parent
                    visible:radialWheel.page===0&&!radialWheel.customColorMode
                    enabled:visible&&!radialWheel.paletteOpen&&!radialWheel.navigating&&radialWheel.activeSector<0
                    origin:radialWheel.center
                    scaleFactor:radialWheel.wheelScale
                    sector:modelData
                    title:modelData.parameter.label
                    options:modelData.parameter.kind.choices.map((choice,i)=>({
                        label:choice[0],icon:(modelData.parameter.kind.icons||[])[i]||null
                    }))
                    selectedIndex:root.choiceIndex(modelData.parameter,radialWheel.panel.values[modelData.parameter.key])
                    accent:root.uiFocus
                    fitBox:(a,b,h,ri,ro)=>radialWheel.sectorTextBox(a,b,h,ri,ro)
                    optionContent:Component {
                        Rectangle {
                            color:"#f4f6f7";radius:width/4
                            ChoiceGlyph {
                                objectName:"radialChoiceIcon-"+parent.parent.indexInWedge
                                anchors.centerIn:parent;width:parent.width-2;height:width
                                presentation:parent.parent.presentation
                            }
                        }
                    }
                    onChosen:index=>{
                        const p=modelData.parameter,value=p.kind.choices[index][1]
                        if(root.applyParameter(radialWheel.toolId,p.key,value)){
                            const values=Object.assign({},radialWheel.panel.values)
                            values[p.key]=value
                            radialWheel.panel=Object.assign({},radialWheel.panel,{values})
                        }
                    }
                }
            }
            RadialColorPicker {
                id:radialPicker
                objectName:"radialCustomPicker"
                anchors.fill:parent
                visible:radialWheel.customColorMode
                origin:radialWheel.center
                scaleFactor:radialWheel.wheelScale
                accent:root.uiFocus
                onBack:{
                    radialWheel.customColorMode=false
                    wheelPaint.requestPaint()
                }
                onApply:rgb=>{
                    if(root.applyParameter(radialWheel.toolId,radialWheel.colorParameter.key,rgb))
                        radialWheel.close()
                }
            }
        }
    }
    Dialog {
        id: quickPopup
        objectName: "quickSettingsPopup"
        parent:root.contentItem
        property var parameter: ({})
        property string toolId:""
        property var menuData:({})
        property rect anchorBox:Qt.rect(0,0,0,0)
        property bool fromSettings:false
        property real originX:0
        property var current: menuData.panel && parameter.key ? root.resolvedBrushColor(menuData.panel.values,parameter.key) : null
        property var kind: parameter.kind || ({})
        function choose(v) { if(root.applyParameter(toolId,parameter.key,v))close() }
        function formatNumber(v) {
            return Number.isFinite(Number(v)) ? String(Number((Number(v)*(parameter.percentage?100:1)).toPrecision(5))) : ""
        }
        modal:false;focus:true;z:35
        closePolicy:advancedColor.visible||paletteManager.visible?Popup.NoAutoClose:Popup.CloseOnEscape|Popup.CloseOnPressOutside
        x:(fromSettings||root.sideDock)?root.popupX(anchorBox,width,height,true):Math.max(8,Math.min(root.width-width-8,originX))
        y:root.popupY(anchorBox,width,height,fromSettings||root.sideDock)
        width: Math.min(root.width-24,360)
        title: parameter.label || "Quick setting"
        standardButtons: Dialog.Close
        // Unsubmitted numeric text is a draft; slider changes apply live.
        onOpened: if(kind.type==="number")quickValue.text=formatNumber(current)
        // Numeric sliders apply immediately; typed text still requires validation.
        onClosed: {advancedColor.close();paletteManager.close();if(fromSettings && settings.opened && !settings.dockMode)settings.contentItem.forceActiveFocus();else canvas.forceActiveFocus();fromSettings=false}
        background:Rectangle{radius:root.panelRadius;color:root.uiSurface;border.color:root.uiOutline}
        contentItem:ScrollView {
            implicitHeight:Math.min(quickPopupBody.implicitHeight,Math.max(100,root.safeHeight-110))
            contentWidth:availableWidth
            ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
            clip:true
            ColumnLayout {
            id:quickPopupBody
            width:quickPopup.availableWidth
            PreviewTrack {
                objectName:"popup-live-stroke"
                Layout.fillWidth:true;Layout.preferredHeight:rendered.length>0?64:0
                sample:true;toolId:quickPopup.toolId
                values:quickPopup.menuData.panel?quickPopup.menuData.panel.values:({})
                previewEnabled:quickPopup.opened
            }
            RowLayout {
                visible:quickPopup.kind.type==="color"
                Layout.fillWidth:true
                ComboBox {
                    id:paletteSelector
                    objectName:"paletteSelector"
                    Layout.fillWidth:true
                    model:["Tool presets"].concat(root.namedPalettes.map(p=>p.name))
                    currentIndex:Math.max(0,root.namedPalettes.findIndex(p=>p.name===root.activePaletteName)+1)
                    Accessible.name:"Fixed swatch collection"
                    onActivated:root.savePalettes(root.namedPalettes,currentIndex===0?"":root.namedPalettes[currentIndex-1].name)
                }
                IconButton {
                    objectName:"managePalettesButton"
                    label:"Manage palettes"
                    glyph:glyphs.adjustments
                    onClicked:{paletteManager.anchorBox=root.popupRect(quickPopup);paletteManager.open()}
                }
            }
            Flow {
                id:presetFlow
                Layout.fillWidth: true
                spacing: 4
                readonly property int choiceColumns:Math.max(1,Math.min(3,(quickPopup.kind.choices||[]).length,Math.floor((width+spacing)/100)))
                Repeater {
                    model: quickPopup.kind.type==="color"?root.paletteEntries(quickPopup.parameter):(quickPopup.kind.choices || [])
                    delegate: Button {
                        id:presetButton
                        required property var modelData
                        required property int index
                        objectName:"preset-"+quickPopup.parameter.key+"-"+index
                        property var optionValue: quickPopup.kind.type==="number" ? modelData : modelData[1]
                        text: quickPopup.kind.type==="color" ? "" : quickPopup.kind.type==="number" ? (quickPopup.parameter.percentage ? Math.round(modelData*100)+"%" : String(modelData)) : modelData[0]
                        Accessible.name:quickPopup.kind.type==="color"?modelData[0]:text
                        width:quickPopup.kind.type==="color"?root.touchTarget:quickPopup.kind.type==="number"?58:Math.max(48,Math.floor((presetFlow.width-(presetFlow.choiceColumns-1)*presetFlow.spacing)/presetFlow.choiceColumns))
                        height:quickPopup.kind.type==="choice"?Math.max(48,presetLabel.implicitHeight+(quickPopup.kind.icons?40:16)):48
                        implicitWidth:width;implicitHeight:height
                        topInset:0;bottomInset:0;leftInset:0;rightInset:0
                        topPadding:0;bottomPadding:0;leftPadding:0;rightPadding:0
                        readonly property bool labelFits:!presetLabel.truncated && presetLabel.paintedWidth<=presetLabel.width+1 && presetLabel.paintedHeight<=height
                        contentItem:Item {
                            Column {
                                visible:quickPopup.kind.type!=="color"
                                width:Math.max(1,presetButton.width-12)
                                anchors.centerIn:parent;spacing:4
                                Rectangle {
                                    anchors.horizontalCenter:parent.horizontalCenter
                                    visible:quickPopup.kind.type==="number" && (quickPopup.parameter.key==="width" || quickPopup.parameter.key==="opacity")
                                    width:32;height:quickPopup.parameter.key==="width"?Math.max(1,Math.min(12,Number(presetButton.optionValue))):6
                                    radius:height/2
                                    color:root.rgb(quickPopup.menuData.panel ? quickPopup.menuData.panel.values.color : null)
                                    opacity:quickPopup.parameter.key==="opacity"?Number(presetButton.optionValue):1
                                }
                                ChoiceGlyph {
                                    visible:!!quickPopup.kind.icons
                                    anchors.horizontalCenter:parent.horizontalCenter
                                    presentation:quickPopup.kind.icons?quickPopup.kind.icons[presetButton.index]:null
                                }
                                Text {
                                    id:presetLabel
                                    width:parent.width
                                    horizontalAlignment:Text.AlignHCenter
                                    wrapMode:Text.WordWrap
                                    text:presetButton.text;color:root.uiOnSurface;font.pixelSize:12
                                }
                            }
                            ToolGlyph {
                                visible:quickPopup.kind.type==="color" && presetButton.highlighted
                                anchors.centerIn:parent
                                svg:glyphs.check
                                ink:visible&&(Number(presetButton.optionValue[0])+Number(presetButton.optionValue[1])+Number(presetButton.optionValue[2])>480)?"#182433":"white"
                            }
                        }
                        background: Rectangle {radius:quickPopup.kind.type==="color"?22:8;color:quickPopup.kind.type==="color"?root.rgb(presetButton.optionValue):(presetButton.highlighted?root.uiSelected:"#eeeeee");border.width:presetButton.highlighted?3:1;border.color:presetButton.highlighted?root.uiPrimary:"#c9ced4"}
                        highlighted: !(quickPopup.kind.type==="color"&&quickPopup.menuData.panel?.values.color_slot) && JSON.stringify(optionValue)===JSON.stringify(quickPopup.current)
                        onClicked: quickPopup.choose(optionValue)
                    }
                }
            }
            Label{
                readonly property string slot:quickPopup.menuData.panel?.values.color_slot||""
                visible:quickPopup.kind.type==="color"&&quickPopup.parameter.key==="color"&&!!slot&&!root.documentSlot(slot)
                Layout.fillWidth:true;wrapMode:Text.WordWrap
                text:"Linked key “"+slot+"” is missing. Using fallback "+root.hex(quickPopup.current)+"."
            }
            Label{
                visible:linkedBrushSwatches.visible
                text:"Linked document swatches";font.pixelSize:12;color:root.uiOnSurfaceVariant
            }
            Flow{
                id:linkedBrushSwatches
                visible:quickPopup.kind.type==="color"&&quickPopup.parameter.key==="color"&&quickPopup.menuData.panel?.values.color_slot!==undefined&&root.documentSlotKeys.length>0
                Layout.fillWidth:true;spacing:4
                Repeater{
                    model:root.documentSlotKeys
                    delegate:Button{
                        required property string modelData
                        id:linkedSwatch
                        readonly property var swatch:root.documentSlot(modelData)
                        objectName:"namedBrushSwatch-"+modelData
                        text:swatch?swatch.label:""
                        highlighted:modelData===quickPopup.menuData.panel?.values.color_slot
                        Accessible.name:"Linked swatch "+text+" ("+modelData+")"
                        leftPadding:24
                        implicitHeight:root.touchTarget
                        background:Rectangle{
                            radius:10;color:linkedSwatch.highlighted?root.uiSelected:root.uiContainer
                            border.color:linkedSwatch.highlighted?root.uiPrimary:root.uiOutline
                        }
                        contentItem:Label{text:linkedSwatch.text;color:root.uiOnSurface;verticalAlignment:Text.AlignVCenter}
                        Rectangle{
                            x:8;anchors.verticalCenter:parent.verticalCenter
                            width:10;height:10;radius:5
                            color:linkedSwatch.swatch?root.rgb(linkedSwatch.swatch.rgb):root.uiOutline
                            border.color:root.uiOutline
                        }
                        onClicked:if(canvas.selectNamedBrushColor(quickPopup.toolId,modelData))quickPopup.close()
                    }
                }
            }
            Label {visible:quickPopup.kind.type==="color" && root.recentColors.length>0;text:"Recent colors";font.pixelSize:12;color:root.uiOnSurfaceVariant}
            Flow {
                visible:quickPopup.kind.type==="color" && root.recentColors.length>0
                Layout.fillWidth:true;spacing:4
                Repeater {
                    model:root.recentColors
                    delegate:Button {
                        id:recentSwatch
                        required property var modelData
                        implicitWidth:root.touchTarget;implicitHeight:root.touchTarget;padding:0
                        Accessible.name:root.hex(modelData)
                        background:Rectangle{radius:22;color:root.rgb(recentSwatch.modelData);border.color:"#aeb8c4"}
                        onClicked:quickPopup.choose(modelData)
                    }
                }
            }
            Button {
                id:customColorButton
                objectName:"customColorButton"
                visible:quickPopup.kind.type==="color"
                Layout.fillWidth:true
                text:"Custom color…"
                onClicked:{
                    advancedColor.anchorBox=root.popupRect(quickPopup)
                    advancedColor.targetTool=quickPopup.toolId
                    advancedColor.targetKey=quickPopup.parameter.key
                    if(quickPopup.current && quickPopup.current.length===3){
                        root.loadColor(quickPopup.current)
                        advancedColor.open()
                    }
                }
            }
            Slider {
                id: quickSlider
                objectName:"quickParameterSlider"
                visible: quickPopup.kind.type==="number"
                Layout.fillWidth:true;Layout.preferredHeight:48
                leftPadding:8;rightPadding:8
                background:SemanticTrack {
                    objectName:"popup-preview-"+quickPopup.parameter.key
                    x:quickSlider.leftPadding+5;y:(quickSlider.height-height)/2
                    width:quickSlider.availableWidth-10;height:36
                    descriptor:quickPopup.parameter
                    fraction:quickSlider.displayPosition
                }
                handle:Rectangle {
                    x:quickSlider.leftPadding+(quickSlider.mirrored?1-quickSlider.displayPosition:quickSlider.displayPosition)*(quickSlider.availableWidth-width)
                    y:(quickSlider.height-height)/2
                    width:10;height:40;radius:3;color:"transparent"
                    border.color:root.uiPrimary;border.width:2
                    Rectangle{anchors.fill:parent;anchors.margins:2;radius:1;border.color:"white";color:"transparent"}
                }
                from: 0
                to: 1
                Accessible.name:quickPopup.parameter.label || "Value"
                readonly property real displayPosition:pressed?fromValue(toValue(value)):position
                function toValue(t){return root.sliderValue(quickPopup.parameter,t)}
                function fromValue(v){return root.sliderFraction(quickPopup.parameter,v)}
                value: fromValue(Number(quickPopup.current)||0)
                onMoved: {
                    let next=toValue(value)
                    quickValue.text=quickPopup.formatNumber(next)
                    root.queueParameter(quickPopup.toolId,quickPopup.parameter.key,next)
                }
                onPressedChanged:if(!pressed)root.flushParameter(quickPopup.toolId,quickPopup.parameter.key)
            }
            RowLayout {
                visible: quickPopup.kind.type==="number"
                TextField {
                    id: quickValue
                    objectName:"quickNumericValue"
                    Layout.fillWidth: true
                    property real parsedValue:text.trim().length ? Number(text)/(quickPopup.parameter.percentage?100:1) : NaN
                    text: quickPopup.formatNumber(quickPopup.current)
                    Accessible.name:(quickPopup.parameter.label || "Value")+(quickPopup.parameter.percentage?" (percent)":"")
                    inputMethodHints: Qt.ImhFormattedNumbersOnly
                    onAccepted: if (quickApply.enabled) quickPopup.choose(quickPopup.parameter.integer ? Math.round(parsedValue) : parsedValue)
                }
                Label {visible:!!quickPopup.parameter.percentage;text:"%";color:root.uiOnSurfaceVariant}
                Button {
                    id: quickApply
                    text: "Apply"
                    enabled: Number.isFinite(quickValue.parsedValue) && quickValue.parsedValue>=quickPopup.kind.min && quickValue.parsedValue<=quickPopup.kind.max
                    onClicked: quickPopup.choose(quickPopup.parameter.integer ? Math.round(quickValue.parsedValue) : quickValue.parsedValue)
                }
            }
            }
        }
    }
    Dialog {
        id:paletteManager
        objectName:"paletteManager"
        parent:root.contentItem
        property rect anchorBox:Qt.rect(0,0,0,0)
        readonly property var selected:root.namedPalettes.find(p=>p.name===root.activePaletteName)||null
        property int selectedSwatch:-1
        function editSwatch(value) {
            if(!selected || selectedSwatch<0 || selectedSwatch>=selected.colors.length)return
            let colors=selected.colors.slice()
            colors[selectedSwatch]=value
            root.replacePalette(selected.name,colors)
        }
        function moveSwatch(delta) {
            if(!selected || selectedSwatch<0 || selectedSwatch+delta<0 || selectedSwatch+delta>=selected.colors.length)return
            let colors=selected.colors.slice()
            let moved=colors.splice(selectedSwatch,1)[0]
            colors.splice(selectedSwatch+delta,0,moved)
            selectedSwatch+=delta
            root.replacePalette(selected.name,colors)
        }
        width:Math.min(root.width-24,360)
        x:root.popupX(anchorBox,width,height,true)
        y:root.popupY(anchorBox,width,height,true)
        z:45;modal:true;focus:true
        title:"Manage palettes"
        standardButtons:Dialog.Close
        onOpened:{paletteName.text="";selectedSwatch=-1}
        background:Rectangle{radius:root.panelRadius;color:root.uiSurface;border.color:root.uiOutline}
        contentItem:ScrollView {
            id:paletteManagerScroll
            implicitHeight:Math.min(paletteBody.implicitHeight,Math.max(100,root.safeHeight-110))
            rightPadding:8
            contentWidth:availableWidth
            clip:true
            ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
            ColumnLayout {
                id:paletteBody
                objectName:"paletteManagerBody"
                width:paletteManagerScroll.availableWidth
                spacing:8
                ComboBox {
                    Layout.fillWidth:true
                    model:["Tool presets"].concat(root.namedPalettes.map(p=>p.name))
                    currentIndex:Math.max(0,root.namedPalettes.findIndex(p=>p.name===root.activePaletteName)+1)
                    Accessible.name:"Palette to edit"
                    onActivated:{root.savePalettes(root.namedPalettes,currentIndex===0?"":root.namedPalettes[currentIndex-1].name);paletteManager.selectedSwatch=-1}
                }
                TextField {
                    id:paletteName
                    objectName:"paletteNameField"
                    Layout.fillWidth:true
                    placeholderText:"New palette name"
                    Accessible.name:"Palette name"
                }
                RowLayout {
                    Layout.fillWidth:true
                    Button {
                        objectName:"createPaletteButton"
                        Layout.fillWidth:true;Layout.minimumWidth:0;Layout.preferredWidth:1
                        leftPadding:6;rightPadding:6
                        text:"Create"
                        enabled:root.paletteNameAvailable(paletteName.text)
                        onClicked:if(root.createPalette(paletteName.text,[])){paletteName.clear();paletteManager.selectedSwatch=-1}
                    }
                    Button {
                        objectName:"duplicatePaletteButton"
                        Layout.fillWidth:true;Layout.minimumWidth:0;Layout.preferredWidth:1
                        leftPadding:6;rightPadding:6
                        text:"Duplicate"
                        enabled:root.paletteNameAvailable(paletteName.text)
                        onClicked:if(root.createPalette(paletteName.text,root.paletteEntries(quickPopup.parameter).map(c=>c[1]))){paletteName.clear();paletteManager.selectedSwatch=-1}
                    }
                    Button {
                        objectName:"renamePaletteButton"
                        Layout.fillWidth:true;Layout.minimumWidth:0;Layout.preferredWidth:1
                        leftPadding:6;rightPadding:6
                        text:"Rename"
                        enabled:!!paletteManager.selected && root.paletteNameAvailable(paletteName.text)
                        onClicked:{
                            let name=paletteName.text.trim(),old=paletteManager.selected.name
                            root.savePalettes(root.namedPalettes.map(p=>p.name===old?{name:name,colors:p.colors}:p),name)
                            paletteName.clear()
                        }
                    }
                }
                Label {
                    Layout.fillWidth:true
                    wrapMode:Text.WordWrap
                    visible:!paletteManager.selected
                    text:"Tool presets are contributed by the tool. Duplicate them to edit a custom palette."
                }
                Label {
                    visible:!!paletteManager.selected
                    Layout.fillWidth:true
                    font.bold:true
                    text:"Swatches ("+(paletteManager.selected?paletteManager.selected.colors.length:0)+")"
                }
                Label {
                    visible:!!paletteManager.selected && paletteManager.selected.colors.length===0
                    Layout.fillWidth:true;wrapMode:Text.WordWrap
                    color:root.uiOnSurfaceVariant;text:"No swatches yet. Enter a color below to add one."
                }
                Flow {
                    Layout.fillWidth:true
                    spacing:4
                    Repeater {
                        model:paletteManager.selected?paletteManager.selected.colors:[]
                        delegate:ToolButton {
                            required property var modelData
                            required property int index
                            width:root.touchTarget;height:root.touchTarget
                            Accessible.name:root.hex(modelData)
                            checked:paletteManager.selectedSwatch===index
                            background:Rectangle {
                                radius:8;color:root.rgb(modelData)
                                border.width:paletteManager.selectedSwatch===index?3:1
                                border.color:root.uiOnSurfaceVariant
                            }
                            onClicked:{paletteManager.selectedSwatch=index;swatchHex.text=root.hex(modelData)}
                        }
                    }
                }
                RowLayout {
                    visible:!!paletteManager.selected
                    Layout.fillWidth:true
                    TextField {
                        id:swatchHex
                        Layout.fillWidth:true;Layout.minimumWidth:0
                        placeholderText:"#RRGGBB"
                        Accessible.name:"Swatch color hex"
                        text:root.hex(quickPopup.current)
                        readonly property bool validHex:/^#[0-9a-fA-F]{6}$/.test(text)
                        function rgbValue(){return [parseInt(text.slice(1,3),16),parseInt(text.slice(3,5),16),parseInt(text.slice(5,7),16)]}
                    }
                    Button {
                        text:"Add"
                        objectName:"paletteAddSwatch"
                        Layout.minimumWidth:0;Layout.preferredWidth:62
                        leftPadding:6;rightPadding:6
                        enabled:swatchHex.validHex
                        onClicked:root.replacePalette(paletteManager.selected.name,paletteManager.selected.colors.concat([swatchHex.rgbValue()]))
                    }
                    Button {
                        text:"Edit"
                        objectName:"paletteEditSwatch"
                        Layout.minimumWidth:0;Layout.preferredWidth:62
                        leftPadding:6;rightPadding:6
                        enabled:swatchHex.validHex && paletteManager.selectedSwatch>=0
                        onClicked:paletteManager.editSwatch(swatchHex.rgbValue())
                    }
                }
                RowLayout {
                    visible:!!paletteManager.selected
                    Layout.fillWidth:true
                    Button {
                        Layout.minimumWidth:48;Layout.preferredWidth:48
                        leftPadding:4;rightPadding:4
                        contentItem:ToolGlyph{svg:glyphs.arrowRight;rotation:180}
                        Accessible.name:"Move swatch earlier"
                        enabled:paletteManager.selectedSwatch>0
                        onClicked:paletteManager.moveSwatch(-1)
                    }
                    Button {
                        Layout.minimumWidth:48;Layout.preferredWidth:48
                        leftPadding:4;rightPadding:4
                        contentItem:ToolGlyph{svg:glyphs.arrowRight}
                        Accessible.name:"Move swatch later"
                        enabled:!!paletteManager.selected && paletteManager.selectedSwatch>=0 && paletteManager.selectedSwatch<paletteManager.selected.colors.length-1
                        onClicked:paletteManager.moveSwatch(1)
                    }
                    Button {
                        objectName:"paletteRemoveSwatch"
                        Layout.fillWidth:true;Layout.minimumWidth:0;leftPadding:6;rightPadding:6
                        text:"Remove swatch"
                        enabled:paletteManager.selectedSwatch>=0
                        onClicked:{
                            let colors=paletteManager.selected.colors.slice()
                            colors.splice(paletteManager.selectedSwatch,1);paletteManager.selectedSwatch=-1
                            root.replacePalette(paletteManager.selected.name,colors)
                        }
                    }
                }
                Button {
                    visible:!!paletteManager.selected
                    Layout.fillWidth:true
                    text:"Delete palette"
                    onClicked:deletePaletteConfirm.open()
                }
            }
        }
        Dialog {
            id:deletePaletteConfirm
            anchors.centerIn:parent
            modal:true
            title:"Delete palette?"
            standardButtons:Dialog.Cancel|Dialog.Ok
            onAccepted:{
                root.savePalettes(root.namedPalettes.filter(p=>p.name!==root.activePaletteName),"")
                paletteManager.selectedSwatch=-1
            }
        }
    }
    Dialog {
        id:advancedColor
        objectName:"advancedColorPopup"
        parent:root.contentItem
        property rect anchorBox:Qt.rect(0,0,0,0)
        property string targetTool:""
        property string targetKey:""
        property real hue:0
        property real saturation:0.5
        property real brightness:0.5
        readonly property color selected:Qt.hsva(hue,saturation,brightness,1)
        width:Math.min(root.width-24,320)
        x:root.popupX(anchorBox,width,height,true)
        y:root.popupY(anchorBox,width,height,true)
        z:40;modal:false;focus:true
        title:"Custom color"
        standardButtons:Dialog.Cancel|Dialog.Ok
        closePolicy:Popup.CloseOnEscape|Popup.CloseOnPressOutside
        onAccepted:{
            if(targetTool&&targetKey)root.applyParameter(targetTool,targetKey,[Math.round(selected.r*255),Math.round(selected.g*255),Math.round(selected.b*255)])
        }
        onClosed:if(quickPopup.opened)quickPopup.contentItem.forceActiveFocus();else canvas.forceActiveFocus()
        background:Rectangle{radius:root.panelRadius;color:root.uiSurface;border.color:root.uiOutline}
        contentItem:ColumnLayout {
            Rectangle {
                id:svPlane
                Layout.fillWidth:true;implicitHeight:150;radius:8;clip:true
                gradient:Gradient{orientation:Gradient.Horizontal;GradientStop{position:0;color:"white"} GradientStop{position:1;color:Qt.hsva(advancedColor.hue,1,1,1)}}
                Rectangle{anchors.fill:parent;gradient:Gradient{GradientStop{position:0;color:"transparent"} GradientStop{position:1;color:"black"}}}
                Rectangle{x:advancedColor.saturation*parent.width-width/2;y:(1-advancedColor.brightness)*parent.height-height/2;width:16;height:16;radius:8;color:"transparent";border.color:"white";border.width:2}
                MouseArea{
                    anchors.fill:parent
                    function updateColor(px,py){advancedColor.saturation=Math.max(0,Math.min(1,px/width));advancedColor.brightness=1-Math.max(0,Math.min(1,py/height))}
                    onPressed:mouse=>updateColor(mouse.x,mouse.y)
                    onPositionChanged:mouse=>{if(pressed)updateColor(mouse.x,mouse.y)}
                }
            }
            Slider {
                id:hueControl
                Layout.fillWidth:true;from:0;to:1;value:advancedColor.hue;onMoved:advancedColor.hue=value
                Accessible.name:"Hue"
                background:Rectangle {
                    x:hueControl.leftPadding;y:hueControl.height/2-height/2;width:hueControl.availableWidth;height:14;radius:7
                    gradient:Gradient{orientation:Gradient.Horizontal;GradientStop{position:0;color:"red"} GradientStop{position:1/6;color:"yellow"} GradientStop{position:2/6;color:"lime"} GradientStop{position:3/6;color:"cyan"} GradientStop{position:4/6;color:"blue"} GradientStop{position:5/6;color:"magenta"} GradientStop{position:1;color:"red"}}
                }
            }
            RowLayout{
                Layout.fillWidth:true
                Rectangle{Layout.fillWidth:true;implicitHeight:36;radius:8;color:root.rgb(quickPopup.current);border.color:"#c9ced4"}
                ToolGlyph{svg:glyphs.arrowRight}
                Rectangle{Layout.fillWidth:true;implicitHeight:36;radius:8;color:advancedColor.selected;border.color:"#c9ced4"}
            }
            TextField{
                Layout.fillWidth:true
                objectName:"customHexField"
                text:"#"+[advancedColor.selected.r,advancedColor.selected.g,advancedColor.selected.b].map(v=>Math.round(v*255).toString(16).padStart(2,"0")).join("")
                Accessible.name:"Hex color"
                onAccepted:if(/^#?[0-9a-fA-F]{6}$/.test(text)){
                    let s=text.replace("#","")
                    root.loadColor([parseInt(s.slice(0,2),16),parseInt(s.slice(2,4),16),parseInt(s.slice(4,6),16)])
                }
            }
        }
    }
    Dialog {
        id: contextDialog
        property var sections: []
        modal: true
        anchors.centerIn: parent
        title: "Canvas actions"
        width: Math.min(root.width - 24, 360)
        standardButtons: Dialog.Close
        onClosed: canvas.forceActiveFocus()
        contentItem: ColumnLayout {
            Repeater {
                model: contextDialog.sections
                delegate: ColumnLayout {
                    id: section
                    required property var modelData
                    Label { text: section.modelData.menu.title; font.bold: true }
                    Repeater {
                        model: section.modelData.menu.choices
                        delegate: Button {
                            required property var modelData
                            Layout.fillWidth: true
                            text: modelData.label
                            onClicked: {
                                const tool=section.modelData.tool
                                const input=modelData.input
                                contextDialog.close()
                                if(input.context==="properties") {
                                    objectInspector.openFor(tool,input)
                                } else {
                                    canvas.action(tool,input);canvas.forceActiveFocus()
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    // Instance properties are distinct from persistent insertion settings.
    // The catalog, reference choices, units and locks come from the provider.
    Popup {
        id: objectInspector
        objectName:"objectPropertyInspector"
        parent:root.contentItem
        modal:false
        focus:true
        z:31
        padding:12
        width:Math.min(340,Math.max(1,root.width-root.compactRailWidth-16))
        height:Math.min(root.safeHeight,body.implicitHeight+24)
        x:root.popupX(root.anchorRect(dock),width,height,true)
        y:root.popupY(root.anchorRect(dock),width,height,true)
        closePolicy:Popup.CloseOnEscape|Popup.CloseOnPressOutside
        property string toolId:""
        property string objectId:""
        property var descriptor:({})
        property string editError:""
        function refresh(){
            const next=canvas.objectProperties(toolId,objectId)
            if(!next.object){close();return}
            descriptor=next
        }
        function openFor(tool,input){
            const result=canvas.actionResult(tool,input)
            if(!result.ok)return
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
            const result=canvas.actionResult(toolId,{context:"set-property",object:objectId,change:change})
            editError=result.ok?"":String(result.error||"Edit rejected")
            if(result.ok)Qt.callLater(refresh)
        }
        onClosed:canvas.forceActiveFocus()
        background:Rectangle{radius:root.panelRadius;color:root.uiSurface;border.color:root.uiOutline}
        contentItem:ScrollView{
            clip:true
            contentWidth:availableWidth
            ColumnLayout{
                id:body
                width:parent.width
                spacing:8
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
                    color:root.uiOnSurfaceVariant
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
                        spacing:2
                        readonly property bool locked:!!modelData.read_only_reason
                        property var references:modelData.references||[]
                        RowLayout{
                            Layout.fillWidth:true
                            Label{Layout.fillWidth:true;text:propertyRow.modelData.label;wrapMode:Text.WordWrap}
                            TextField{
                                id:entry
                                Layout.preferredWidth:108
                                text:String(Number(Number(propertyRow.modelData.value).toPrecision(12)))
                                readOnly:propertyRow.locked
                                selectByMouse:true
                                inputMethodHints:Qt.ImhFormattedNumbersOnly
                                onAccepted:if(!propertyRow.locked)objectInspector.commit(propertyRow.modelData,text,referenceBox.currentValue)
                            }
                            Label{text:propertyRow.modelData.unit||"";color:root.uiOnSurfaceVariant}
                            Button{
                                visible:!propertyRow.locked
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
                            color:root.uiOnSurfaceVariant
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
            target:canvas
            function onToolChanged(){if(objectInspector.opened)objectInspector.close()}
            function onToolSettingsChanged(){if(objectInspector.opened)Qt.callLater(objectInspector.refresh)}
        }
    }
    Dialog {
        id:documentPalette
        objectName:"documentPaletteEditor"
        title:"Document colors"
        focus:true
        closePolicy:Popup.CloseOnEscape
        Material.background:root.uiSurface
        background:Rectangle{color:root.uiSurface;radius:20;border.color:root.uiOutline}
        parent:Overlay.overlay
        anchors.centerIn:parent
        width:Math.min(460,root.width-2*root.safeMargin)
        modal:true
        onClosed:canvas.forceActiveFocus()
        property var draft:({presets:{},active:null,paper:null})
        property string editing:""
        readonly property var presetNames:Object.keys(draft.presets||{})
        readonly property var slots:draft.active&&draft.presets[draft.active]?draft.presets[draft.active]:({})
        function has(map,key){return Object.prototype.hasOwnProperty.call(map,key)}
        function put(map,key,value){
            Object.defineProperty(map,key,{value:value,enumerable:true,configurable:true,writable:true})
        }
        function begin(){draft=root.paintDraft();presetName.text="";clearEditor();open()}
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
            put(next.presets[next.active],key,{label:slotLabel.text.trim()||key,rgb:root.parsePaintHex(slotHex.text)})
            draft=next;clearEditor()
        }
        contentItem: ColumnLayout {
            Label{Layout.fillWidth:true;wrapMode:Text.WordWrap;text:"Linked brushes and paper follow their keys. Fixed colors never change when you switch palettes."}
            ComboBox{
                objectName:"documentPaletteChooser"
                Layout.fillWidth:true
                Accessible.name:"Active document palette"
                model:documentPalette.presetNames
                currentIndex:documentPalette.presetNames.indexOf(documentPalette.draft.active)
                onActivated:documentPalette.selectPreset(currentText)
            }
            RowLayout {
                TextField{id:presetName;objectName:"documentPaletteName";Layout.fillWidth:true;placeholderText:"New palette name";maximumLength:64;Accessible.name:"New palette name"}
                Button{
                    objectName:"createDocumentPalette";text:"Create"
                    enabled:!!presetName.text.trim()&&!documentPalette.has(documentPalette.draft.presets,presetName.text.trim())
                    onClicked:documentPalette.makePreset()
                }
            }
            ScrollView {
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
                            text:swatch.label===modelData?modelData+"  "+root.hex(swatch.rgb):swatch.label+" ("+modelData+")  "+root.hex(swatch.rgb)
                            Rectangle{
                                x:12;anchors.verticalCenter:parent.verticalCenter;width:16;height:16;radius:8
                                color:root.rgb(slotButton.swatch.rgb);border.color:root.uiOutline
                            }
                            onClicked:{
                                documentPalette.editing=modelData;slotKey.text=modelData
                                const swatch=documentPalette.slots[modelData]
                                slotLabel.text=swatch.label;slotHex.text=root.hex(swatch.rgb)
                            }
                        }
                    }
                }
            }
            RowLayout{
                visible:!!documentPalette.draft.active
                TextField{id:slotKey;objectName:"documentSwatchKey";Layout.fillWidth:true;Layout.preferredWidth:70;placeholderText:"Key";maximumLength:96;readOnly:!!documentPalette.editing;Accessible.name:"Swatch key"}
                TextField{id:slotLabel;objectName:"documentSwatchLabel";Layout.fillWidth:true;placeholderText:"Label";maximumLength:96;Accessible.name:"Swatch label"}
                TextField{
                    id:slotHex;objectName:"documentSwatchHex";Layout.preferredWidth:96;placeholderText:"#000000";maximumLength:7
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
                    implicitHeight:root.touchTarget
                    background:Rectangle{radius:16;color:commitDocumentPalette.enabled?root.uiPrimary:root.uiContainer}
                    contentItem:Label{text:commitDocumentPalette.text;color:commitDocumentPalette.enabled?"white":root.uiOnSurface;horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter}
                    onClicked:if(canvas.setDocumentPaint(documentPalette.draft))documentPalette.close()
                }
            }
        }
    }

    Dialog {
        id:paperSettings
        objectName:"paperSettings"
        title:"Canvas paper"
        Material.background:root.uiSurface
        background:Rectangle{color:root.uiSurface;radius:20;border.color:root.uiOutline}
        property bool documentColor:false
        property string slot:""
        parent:Overlay.overlay
        anchors.centerIn:parent
        width:Math.min(380,root.width-2*root.safeMargin)
        modal:true
        onClosed:canvas.forceActiveFocus()
        contentItem:ColumnLayout {
            Label{ text:"Paper is only visible on the canvas. Spacing is in canvas units."; wrapMode:Text.WordWrap; Layout.fillWidth:true }
            ComboBox {
                id:paperPattern
                objectName:"paperPattern"
                Accessible.name:"Paper pattern"
                Layout.fillWidth:true
                model:["Plain","Ruled","Rectangular grid","Hexagonal grid","Dot grid"]
            }
            GridLayout {
                columns:2
                visible:paperPattern.currentIndex>0
                Label {
                    visible:paperX.visible
                    text:paperPattern.currentIndex===3?"Hex side length":"Horizontal spacing"
                }
                SpinBox {
                    id:paperX
                    objectName:"paperX"
                    Accessible.name:paperPattern.currentIndex===3?"Hex side length":"Horizontal spacing"
                    visible:paperPattern.currentIndex>1
                    editable:true;from:8;to:512
                }
                Label{visible:paperY.visible;text:paperPattern.currentIndex===1?"Line spacing":"Vertical spacing"}
                SpinBox {
                    id:paperY
                    objectName:"paperY"
                    Accessible.name:paperPattern.currentIndex===1?"Line spacing":"Vertical spacing"
                    visible:paperPattern.currentIndex!==3
                    editable:true;from:8;to:512
                }
            }
            ComboBox{
                objectName:"paperPaintSource"
                Accessible.name:"Paper color source"
                Layout.fillWidth:true
                model:["Device paper color","Fixed document RGB"].concat(root.documentSlotKeys.map(key=>root.documentSlot(key).label+" ("+key+")"),
                    paperSettings.slot&&!root.documentSlot(paperSettings.slot)?["Unavailable ("+paperSettings.slot+")"]:[])
                currentIndex:!paperSettings.documentColor?0:!paperSettings.slot?1:
                    root.documentSlot(paperSettings.slot)?2+root.documentSlotKeys.indexOf(paperSettings.slot):model.length-1
                onActivated:index=>{
                    paperSettings.documentColor=index>0
                    paperSettings.slot=index<2?"":(root.documentSlotKeys[index-2]||paperSettings.slot)
                    const chosen=root.documentSlot(paperSettings.slot)
                    if(chosen)paperColor.text=root.hex(chosen.rgb)
                }
            }
            Label{
                visible:paperSettings.documentColor&&!!paperSettings.slot&&!root.documentSlot(paperSettings.slot)
                Layout.fillWidth:true;wrapMode:Text.WordWrap
                text:"This palette lacks the selected Paper key. Using the saved fallback instead."
            }
            CheckBox{id:customPaper;objectName:"customPaper";visible:!paperSettings.documentColor;text:"Custom device color"}
            TextField {
                id:paperColor
                objectName:"paperColor"
                visible:paperSettings.documentColor||customPaper.checked
                Accessible.name:paperSettings.slot?"Paper fallback RGB hex":"Paper RGB hex"
                placeholderText:"#faf9f4"
                validator:RegularExpressionValidator{regularExpression:/#[0-9a-fA-F]{6}/}
                Layout.fillWidth:true
            }
            RowLayout {
                Item{Layout.fillWidth:true}
                Button{text:"Cancel";onClicked:paperSettings.close()}
                Button {
                    id:commitPaperStyle
                    objectName:"applyPaperSettings"
                    text:"Apply"
                    enabled:(!paperSettings.documentColor&&!customPaper.checked)||paperColor.acceptableInput
                    implicitHeight:root.touchTarget
                    background:Rectangle{radius:16;color:commitPaperStyle.enabled?root.uiPrimary:root.uiContainer}
                    contentItem:Label{text:commitPaperStyle.text;color:commitPaperStyle.enabled?"white":root.uiOnSurface;horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter}
                    onClicked:{
                        const draft=root.paintDraft()
                        const paper=paperSettings.documentColor?{slot:paperSettings.slot||null,fallback:root.parsePaintHex(paperColor.text)}:null
                        if(JSON.stringify(draft.paper)!==JSON.stringify(paper)){
                            draft.paper=paper
                            if(!canvas.setDocumentPaint(draft))return
                        }
                        if(!root.applyPaperStyle({pattern:paperPattern.currentIndex,
                            customColor:paperSettings.documentColor?root.paperStyle.customColor:customPaper.checked,
                            color:paperSettings.documentColor?root.paperStyle.color:paperColor.text,
                            x:paperX.value,y:paperY.value},true))return
                        paperSettings.close()
                    }
                }
            }
        }
    }

    Dialog {
        id:pagePicker
        objectName:"notebookPagePicker"
        title:"Notebook pages"
        parent:Overlay.overlay
        anchors.centerIn:parent
        modal:true
        width:Math.min(420,root.width-2*root.safeMargin)
        Material.background:root.uiSurface
        background:Rectangle{color:root.uiSurface;radius:20;border.color:root.uiOutline}
        contentItem:ColumnLayout {
            ListView {
                objectName:"notebookPageList"
                model:canvas.notebookPages.pages||[]
                Layout.fillWidth:true
                Layout.preferredHeight:Math.min(contentHeight,Math.max(110,root.safeHeight-230))
                clip:true
                ScrollBar.vertical:ScrollBar{policy:ScrollBar.AsNeeded}
                delegate:ItemDelegate {
                    required property var modelData
                    required property int index
                    objectName:"notebookPage-"+modelData.id
                    width:ListView.view.width
                    height:Math.max(root.touchTarget,implicitHeight)
                    highlighted:modelData.id===canvas.notebookPages.active
                    text:"Page "+(index+1)+" · "+(modelData.width_mm>0? modelData.width_mm+" × "+modelData.height_mm+" mm":"Infinite")
                    onClicked:if(canvas.selectNotebookPage(modelData.id))pagePicker.close()
                }
            }
            RowLayout {
                Button{text:"Close";onClicked:pagePicker.close()}
                Item{Layout.fillWidth:true}
                Button{objectName:"editNotebookPageButton";text:"Page size";onClicked:{pagePicker.close();pageSize.begin(false)}}
                Button{objectName:"addNotebookPageButton";text:"Add page";onClicked:{pagePicker.close();pageSize.begin(true)}}
            }
        }
    }

    Dialog {
        id:pageSize
        objectName:"notebookPageSizeDialog"
        title:adding?"Add notebook page":"Change page size"
        property bool adding:true
        parent:Overlay.overlay
        anchors.centerIn:parent
        modal:true
        width:Math.min(390,root.width-2*root.safeMargin)
        Material.background:root.uiSurface
        background:Rectangle{color:root.uiSurface;radius:20;border.color:root.uiOutline}
        function begin(add) {
            adding=add
            const current=(canvas.notebookPages.pages||[]).find(p=>p.id===canvas.notebookPages.active)
            sheetSize.currentIndex=add?5:current&&current.width_mm>0?12:0
            sheetOrientation.currentIndex=0
            pageWidth.text=String(!add&&current&&current.width_mm>0?current.width_mm:210)
            pageHeight.text=String(!add&&current&&current.height_mm>0?current.height_mm:297)
            open()
        }
        contentItem:ColumnLayout {
            Label{text:pageSize.adding?"Choose an infinite canvas or a sheet.":"Ink is kept beyond a smaller sheet’s edge.";Layout.fillWidth:true;wrapMode:Text.WordWrap}
            ComboBox {
                id:sheetSize
                objectName:"notebookSheetSize"
                Accessible.name:"Page size"
                Layout.fillWidth:true
                model:["Infinite","DIN A0","DIN A1","DIN A2","DIN A3","DIN A4","DIN A5","DIN A6","DIN A7","DIN A8","DIN A9","DIN A10","Custom size"]
            }
            ComboBox {
                id:sheetOrientation
                objectName:"notebookSheetOrientation"
                Accessible.name:"Page orientation"
                Layout.fillWidth:true
                visible:sheetSize.currentIndex>0&&sheetSize.currentIndex<12
                model:["Portrait","Landscape"]
            }
            GridLayout {
                Layout.fillWidth:true
                columns:2
                visible:sheetSize.currentIndex===12
                Label{text:"Width (mm)"}
                TextField{
                    id:pageWidth;objectName:"notebookSheetWidth";Accessible.name:"Width in millimetres"
                    Layout.fillWidth:true
                    inputMethodHints:Qt.ImhFormattedNumbersOnly
                    validator:DoubleValidator{bottom:1;top:10000;decimals:2;notation:DoubleValidator.StandardNotation}
                }
                Label{text:"Height (mm)"}
                TextField{
                    id:pageHeight;objectName:"notebookSheetHeight";Accessible.name:"Height in millimetres"
                    Layout.fillWidth:true
                    inputMethodHints:Qt.ImhFormattedNumbersOnly
                    validator:DoubleValidator{bottom:1;top:10000;decimals:2;notation:DoubleValidator.StandardNotation}
                }
            }
            RowLayout {
                Button{text:"Cancel";onClicked:pageSize.close()}
                Item{Layout.fillWidth:true}
                Button{
                    id:applySheet
                    objectName:"applyNotebookSheetSize"
                    text:pageSize.adding?"Add page":"Apply"
                    enabled:sheetSize.currentIndex!==12||(pageWidth.acceptableInput&&pageHeight.acceptableInput)
                    implicitHeight:root.touchTarget
                    background:Rectangle{radius:16;color:applySheet.enabled?root.uiPrimary:root.uiContainer}
                    contentItem:Label{text:applySheet.text;color:applySheet.enabled?"white":root.uiOnSurface;horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter}
                    onClicked:{
                        const index=sheetSize.currentIndex
                        const options=index===0?{size:"infinite"}:index===12?{size:"custom",
                            width_mm:Number.fromLocaleString(Qt.locale(),pageWidth.text),
                            height_mm:Number.fromLocaleString(Qt.locale(),pageHeight.text)}:
                            {size:"iso",number:index-1,landscape:sheetOrientation.currentIndex===1}
                        if(!((pageSize.adding?canvas.addNotebookPage(options):canvas.setNotebookPageSize(options))))return
                        pageSize.close()
                        canvas.forceActiveFocus()
                    }
                }
            }
        }
    }

    Dialog {
        id: inputSettings
        property var draft: []
        anchors.centerIn: parent
        width: Math.min(root.width-16,720)
        height: Math.min(root.height-24,640)
        modal: true
        title: "Input bindings"
        standardButtons: Dialog.Cancel
        onClosed: canvas.forceActiveFocus()
        contentItem: ColumnLayout {
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: "Use + to combine signals, e.g. key.space or mod.ctrl+key.z. Device scope is optional. Higher priority wins. Hold bindings select a tool for the next gesture only." }
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 8
                model: inputSettings.draft.length
                delegate: ColumnLayout {
                    id: bindingRow
                    required property int index
                    property var rule: inputSettings.draft[index]
                    width: ListView.view.width
                    RowLayout {
                        Layout.fillWidth: true
                        TextField { Layout.fillWidth: true; text: bindingRow.rule.chord.join("+"); placeholderText: "Chord"; onTextEdited: bindingRow.rule.chord=text.split("+").map(s=>s.trim()).filter(s=>s.length) }
                        ComboBox {
                            model: ["hold","select","toggle","action"]
                            currentIndex: model.indexOf(bindingRow.rule.mode)
                            onActivated: bindingRow.rule.mode=currentText
                        }
                        ToolButton { text: "Remove"; onClicked: { let d=inputSettings.draft.slice(); d.splice(bindingRow.index,1); inputSettings.draft=d } }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        TextField { Layout.fillWidth: true; text: bindingRow.rule.target; placeholderText: "Target ID"; onTextEdited: bindingRow.rule.target=text }
                        TextField { Layout.preferredWidth: 120; text: (bindingRow.rule.devices || []).join(","); placeholderText: "Devices"; onTextEdited: bindingRow.rule.devices=text.split(",").map(s=>s.trim()).filter(s=>s.length) }
                        SpinBox { from: -1000; to: 1000; value: bindingRow.rule.priority || 0; onValueModified: bindingRow.rule.priority=value }
                    }
                    TextField { Layout.fillWidth: true; text: (bindingRow.rule.tools || []).join(","); placeholderText: "Active tool scopes (optional, comma-separated IDs)"; onTextEdited: bindingRow.rule.tools=text.split(",").map(s=>s.trim()).filter(s=>s.length) }
                    CheckBox { text: "Exact modifiers"; checked: !!bindingRow.rule.exact_modifiers; onToggled: bindingRow.rule.exact_modifiers=checked }
                    MenuSeparator { Layout.fillWidth: true }
                }
            }
            RowLayout {
                Button { text: "Add"; onClicked: inputSettings.draft=inputSettings.draft.concat([{chord:["key.space"],devices:["mouse","pen"],mode:"hold",target:canvas.tool,input:null,priority:0,exact_modifiers:true,allow_during_gesture:false}]) }
                Button { text: "Defaults"; onClicked: inputSettings.draft=JSON.parse(JSON.stringify(canvas.defaultBindings())) }
                Item { Layout.fillWidth: true }
                Button { text: "Apply"; highlighted: true; onClicked: { if(canvas.setBindings(inputSettings.draft)) inputSettings.close() } }
            }
        }
    }
    Dialog {
        id: rowAction
        property var pending: ({})
        function openAction(action) {
            if (action.text || action.confirm) {
                pending = action
                actionText.text = action.text ? action.text.initial || "" : ""
                open()
            } else settings.applyAction(action)
        }
        anchors.centerIn: parent
        modal: true
        title: pending.label || "Confirm"
        standardButtons: Dialog.Ok | Dialog.Cancel
        ColumnLayout {
            Label { visible: !!rowAction.pending.confirm; text: rowAction.pending.confirm || "" }
            TextField { id: actionText; visible: !!rowAction.pending.text; Layout.fillWidth: true }
        }
        onClosed: if (!settings.opened) canvas.forceActiveFocus()
        onAccepted: {
            let action = Object.assign({}, pending)
            if (pending.text) {
                action.input = Object.assign({}, pending.input)
                action.input[pending.text.key] = actionText.text
            }
            settings.applyAction(action)
        }
    }
    // Context-only actions may still use a transient host; the dock's
    // quick and full presentations share one permanently anchored slot.
    Popup {
        id:contextSettingsHost
        parent:root.contentItem
        modal:false;focus:true;z:30;padding:0
        width:settings.panelWidth
        height:Math.min(root.safeHeight,Math.max(140,settingsBody.implicitHeight+84))
        x:root.popupX(root.anchorRect(dock),width,height,true)
        y:root.popupY(root.anchorRect(dock),width,height,true)
        closePolicy:(quickPopup.visible&&quickPopup.fromSettings)?Popup.NoAutoClose:Popup.CloseOnEscape|Popup.CloseOnPressOutside
        contentItem:Item {}
        background:Rectangle{radius:root.panelRadius;color:root.uiSurface;border.color:root.uiOutline}
        onClosed:{
            if(!settings.dockMode){
                settings.opened=false
                settings.advancedExpanded=false
                canvas.forceActiveFocus()
                Qt.callLater(root.syncToolSettings)
            }
        }
    }
    Pane {
        id: settings
        objectName: "toolSettingsPanel"
        parent:dockMode?settingsSlot:contextSettingsHost.contentItem
        anchors.fill:parent
        property bool dockMode:false
        property bool opened:false
        visible:opened
        function open(){
            opened=true
            if(!dockMode)contextSettingsHost.open()
        }
        function close(){
            opened=false
            advancedExpanded=false
            if(!dockMode)contextSettingsHost.close()
            dockMode=false
            canvas.forceActiveFocus()
        }
        property string toolId
        property var menuData: ({})
        property var descriptorParameters:[]
        onMenuDataChanged:{
            let next=menuData.panel?(menuData.panel.parameters||[]):[]
            if(JSON.stringify(next)!==JSON.stringify(descriptorParameters))descriptorParameters=next
        }
        property bool advancedExpanded:false
        onToolIdChanged:advancedExpanded=false
        readonly property var constructionModes:menuData.panel?(menuData.panel.construction_modes||[]):[]
        function isConstructionParameter(p){return constructionModes.length>0&&Object.prototype.hasOwnProperty.call(constructionModes[0].settings,p.key)}
        readonly property var primaryParameters:descriptorParameters.filter(p=>!p.advanced&&!isConstructionParameter(p))
        readonly property var additionalParameters:descriptorParameters.filter(p=>!!p.advanced&&!isConstructionParameter(p))
        readonly property var orderedParameters:primaryParameters.concat(additionalParameters)
        readonly property var toolDescriptor:canvas.tools.find(t=>t.id===toolId)||({})
        function applyParameter(key, value) { root.applyParameter(toolId,key,value) }
        function applyAction(action) {
            if (canvas.action(toolId, action.input))
                menuData = canvas.menu(toolId)
        }
        readonly property real preferredPanelWidth:root.preferredSettingsWidth(menuData)
        readonly property real maximumPanelWidth:Math.max(1,Math.min(root.width-root.compactRailWidth*2-(familyRail.visible?root.familyRailWidth:0),340,root.width>=720?Math.max(240,Math.floor(root.width*0.28)):340))
        readonly property real panelWidth:Math.min(preferredPanelWidth,maximumPanelWidth)
        readonly property real availablePanelHeight:root.safeHeight
        padding:12
        topPadding:root.touchTarget+12
        property string title:toolDescriptor.label || menuData.title || "Tool settings"
        property Item header:RowLayout {
            parent:settings
            x:12;y:4;width:Math.max(0,settings.width-24);height:root.touchTarget
            spacing:6
            DragHandler {
                enabled:settings.dockMode
                target:null
                property point movement:Qt.point(0,0)
                onActiveTranslationChanged:if(active)movement=activeTranslation
                onActiveChanged:{
                    if(active)movement=Qt.point(0,0)
                    else root.settingsDisclosureSwipe(movement.x,movement.y,false)
                }
            }
            ToolGlyph {
                Layout.leftMargin:12
                Layout.alignment:Qt.AlignVCenter
                svg:settings.toolDescriptor.icon||""
                colorSample:settings.toolDescriptor.icon_color_sample||""
                sampleColorHex:colorSample?root.hex(root.toolColor(settings.toolId,root.colorRevision)):""
                visible:svg.length>0
            }
            Label {
                text:settings.title
                font.bold:true
                Layout.leftMargin:settings.toolDescriptor.icon?0:12
                Layout.fillWidth:true
                elide:Text.ElideRight
            }
            IconButton {
                objectName:"inspectorPin"
                visible:!!settings.toolDescriptor.id
                glyph:root.pins.includes(settings.toolId)?glyphs.pushPin:glyphs.add
                label:root.pins.includes(settings.toolId)?"Unpin tool":"Pin tool"
                onClicked:root.togglePin(settings.toolId)
            }
            IconButton {
                objectName:"collapseFullSettings"
                visible:settings.dockMode
                label:"Collapse to quick settings"
                Accessible.description:"Tap or swipe toward dock to collapse"
                glyph:root.sideDock?(root.dockX>0.5?glyphs.chevronRight:glyphs.chevronLeft):glyphs.chevronDown
                implicitWidth:root.touchTarget;implicitHeight:root.touchTarget
                focusPolicy:Qt.NoFocus
                onClicked:root.toggleFullSettings()
            }
            IconButton {
                visible:!settings.dockMode
                label:"Close settings"
                glyph:glyphs.close
                onClicked:settings.close()
            }
        }
        background:Rectangle{radius:settings.dockMode?0:root.panelRadius;color:root.uiSurface}
        contentItem:ScrollView {
            id:settingsScroll
            objectName:"fullSettingsScroll"
            // Fit the available height rather than clipping at a fixed
            // 420px, with an always-visible cue whenever scrolling is needed.
            implicitHeight: Math.min(Math.max(80,settings.availablePanelHeight-96),settingsBody.implicitHeight)
            rightPadding:12
            contentWidth:availableWidth
            ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
            ScrollBar.vertical:ScrollBar {
                id:inspectorScrollbar
                objectName:"inspectorScrollbar"
                // Explicit geometry: custom attached bars must not fall
                // back to x=0 on Android's Material style.
                parent:settingsScroll
                x:settingsScroll.width-width
                y:0
                height:settingsScroll.height
                policy:settingsScroll.contentHeight>settingsScroll.availableHeight+1?ScrollBar.AlwaysOn:ScrollBar.AlwaysOff
                width:8
                padding:2
                contentItem:Rectangle {
                    implicitWidth:4;implicitHeight:24
                    radius:2
                    color:inspectorScrollbar.pressed?root.uiFocus:root.uiIndicator
                }
                background:Rectangle{color:root.uiIndicatorTrack;radius:4}
            }
            clip:true
            ColumnLayout {
                id: settingsBody
                width:settingsScroll.availableWidth
                spacing:6
                PreviewTrack {
                    objectName:"full-live-stroke"
                    Layout.fillWidth:true;Layout.preferredHeight:rendered.length>0?64:0
                    sample:true;toolId:settings.toolId
                    values:settings.menuData.panel?settings.menuData.panel.values:({})
                    previewEnabled:settings.opened
                }
                Label {
                    objectName:"inspectorReadiness"
                    visible:settings.toolDescriptor.readiness!=="approved"
                    Layout.fillWidth:true;text:"Work in progress";color:root.uiOnSurfaceVariant;font.pixelSize:11
                }
                Label {
                    visible:settings.toolId===canvas.tool && !!canvas.interaction.hint
                    Layout.fillWidth:true;wrapMode:Text.WordWrap;text:canvas.interaction.hint||"";color:root.uiOnSurfaceVariant;font.pixelSize:11
                }
                Label {
                    visible:settings.constructionModes.length>0
                    Layout.fillWidth:true
                    text:"Construction method"
                    color:root.uiOnSurfaceVariant
                    font.pixelSize:12
                }
                GridLayout {
                    objectName:"constructionModeStrip"
                    visible:settings.constructionModes.length>0
                    Layout.fillWidth:true
                    columns:Math.max(1,Math.min(settings.constructionModes.length,Math.floor(settingsBody.width/76)))
                    columnSpacing:4;rowSpacing:4
                    Repeater {
                        model:settings.constructionModes
                        delegate:ToolButton {
                            id:methodButton
                            required property var modelData
                            required property int index
                            objectName:"construction-mode-"+index
                            Layout.fillWidth:true;Layout.minimumWidth:0;Layout.preferredWidth:1;Layout.preferredHeight:72
                            checkable:true;checked:!!modelData.selected
                            Accessible.name:modelData.label
                            ToolTip.visible:hovered;ToolTip.text:modelData.label
                            background:Rectangle {
                                radius:8
                                color:methodButton.checked?root.uiSelected:"transparent"
                                border.color:methodButton.checked?root.uiPrimary:"#c9ced4"
                                border.width:methodButton.checked?2:1
                            }
                            contentItem:ColumnLayout {
                                spacing:2
                                ChoiceGlyph {
                                    objectName:"construction-glyph-"+methodButton.index
                                    Layout.alignment:Qt.AlignHCenter
                                    Layout.preferredWidth:36;Layout.preferredHeight:36
                                    presentation:methodButton.modelData.icon
                                }
                                Label {
                                    Layout.fillWidth:true
                                    text:methodButton.modelData.label
                                    horizontalAlignment:Text.AlignHCenter
                                    wrapMode:Text.WordWrap;maximumLineCount:2;elide:Text.ElideRight
                                    font.pixelSize:10;color:root.uiOnSurface
                                }
                            }
                            onClicked:settings.applyAction({"input":{"settings":modelData.settings}})
                        }
                    }
                }
                Label {
                    visible:!settings.dockMode&&root.related(settings.toolDescriptor).length>1
                    Layout.fillWidth:true
                    text:"Tool variants";color:root.uiOnSurfaceVariant;font.pixelSize:12
                }
                GridLayout {
                    objectName:"inspectorVariants"
                    visible:!settings.dockMode&&root.related(settings.toolDescriptor).length>1
                    Layout.fillWidth:true;columnSpacing:3;rowSpacing:3
                    columns:Math.max(1,Math.min(3,Math.floor(settingsBody.width/82)))
                    Repeater {
                        model:!settings.dockMode&&root.related(settings.toolDescriptor).length>1?root.related(settings.toolDescriptor):[]
                        delegate:IconButton{
                            required property var modelData
                            objectName:"inspector-variant-"+modelData.id
                            Layout.fillWidth:true;Layout.minimumWidth:0;Layout.preferredWidth:1
                            Layout.preferredHeight:64
                            showVariantLabel:true
                            glyph:modelData.icon||"";label:modelData.label||""
                            glyphColorSample:modelData.icon_color_sample||""
                            checked:settings.toolId===modelData.id
                            toolColor:root.toolColor(modelData.id,root.colorRevision)
                            onClicked:{
                                if(modelData.gesture && modelData.menu){
                                    root.setToolExpanded(modelData.id,true)
                                    canvas.activate(modelData.id)
                                    root.syncToolSettings()
                                }else{
                                    if(settings.dockMode)root.setToolExpanded(settings.toolId,false)
                                    settings.close()
                                    root.openTool(modelData)
                                }
                            }
                        }
                    }
                }
                Repeater {
                    model: settings.menuData.panel ? [] : (settings.menuData.choices || [])
                    delegate: Button {
                        required property var modelData
                        Layout.fillWidth: true
                        text: modelData.label
                        onClicked: {
                            canvas.action(settings.toolId, modelData.input)
                            settings.menuData = canvas.menu(settings.toolId)
                        }
                    }
                }
                Repeater {
                    model:settings.orderedParameters
                    delegate:ColumnLayout {
                        id:parameter
                        required property var modelData
                        required property int index
                        property var value:settings.menuData.panel.values[modelData.key]
                        property var kind:modelData.kind
                        Layout.fillWidth:true
                        spacing:2
                        visible:(!parameter.modelData.advanced || settings.advancedExpanded)
                            && (!parameter.modelData.visible_when || settings.menuData.panel.values[parameter.modelData.visible_when[0]] === parameter.modelData.visible_when[1])
                        RowLayout {
                            visible:!root.isToggle(parameter.modelData)
                            Layout.fillWidth:true
                            Label {
                                text:parameter.modelData.label
                                Layout.maximumWidth:Math.max(42,parent.width-(parameter.kind.type==="number"?160:parameter.kind.type==="range"?160:42))
                                wrapMode:Text.WordWrap
                                font.weight:Font.Medium
                                color:root.uiOnSurface
                            }
                            ParameterHelp {description:parameter.modelData.description||"";descriptor:parameter.modelData;toolId:settings.toolId;values:settings.menuData.panel?settings.menuData.panel.values:({})}
                            Item {Layout.fillWidth:true}
                            TextField {
                                id:fullInput
                                objectName:"full-input-"+parameter.modelData.key
                                visible:parameter.kind.type==="number"
                                Layout.preferredWidth:64
                                Layout.minimumHeight:root.touchTarget
                                horizontalAlignment:Text.AlignRight
                                inputMethodHints:Qt.ImhFormattedNumbersOnly
                                Accessible.name:parameter.modelData.label
                                readonly property string formatted:parameter.modelData.percentage?String(Number((Number(parameter.value)*100).toPrecision(5))):String(Number(Number(parameter.value).toPrecision(5)))
                                Binding {target:fullInput;property:"text";value:fullInput.formatted;when:!fullInput.activeFocus;restoreMode:Binding.RestoreNone}
                                function submit(){
                                    let v=text.trim().length?Number(text)/(parameter.modelData.percentage?100:1):NaN
                                    if(Number.isFinite(v)&&v>=numeric.lo&&v<=numeric.hi&&(!parameter.modelData.integer||Math.round(v)===v))
                                        settings.applyParameter(parameter.modelData.key,v)
                                    text=formatted
                                }
                                onAccepted:submit()
                                onEditingFinished:submit()
                            }
                            Label {visible:fullInput.visible&&!!parameter.modelData.percentage;text:"%";color:root.uiOnSurfaceVariant}
                            Button {
                                id:fullValue
                                objectName:"full-value-"+parameter.modelData.key
                                focusPolicy:Qt.NoFocus
                                visible:parameter.kind.type==="number"
                                Layout.preferredWidth:28
                                Layout.minimumHeight:root.touchTarget
                                property real shownValue:numeric.pressed?numeric.actual(numeric.value):Number(parameter.value)||0
                                text:parameter.modelData.percentage?Math.round(shownValue*100)+"%":String(Number(shownValue.toPrecision(3)))
                                Accessible.name:parameter.modelData.label+" presets"
                                contentItem:ToolGlyph{svg:glyphs.smallDown;ink:root.uiOnSurface}
                                background:Rectangle{radius:8;color:fullValue.down?root.uiSelected:"#eff3f7"}
                                onClicked:root.openParameter(settings.toolId,parameter.modelData,fullValue,true)
                            }

                            Label {
                                visible:parameter.kind.type==="range"
                                text:parameter.kind.type==="range"?root.parameterLabel(parameter.modelData,parameter.value):""
                                color:root.uiOnSurface; font.pixelSize:12
                            }
                        }
                        RowLayout {
                            visible:root.isToggle(parameter.modelData)
                            Layout.fillWidth:true
                            Label {
                                Layout.fillWidth:true
                                wrapMode:Text.WordWrap
                                text:parameter.modelData.label
                                color:root.uiOnSurface
                            }
                            ParameterHelp {description:parameter.modelData.description||"";descriptor:parameter.modelData;toolId:settings.toolId;values:settings.menuData.panel?settings.menuData.panel.values:({})}
                            Switch {
                                objectName:"full-toggle-"+parameter.modelData.key
                                checked:parameter.value===true
                                Accessible.name:parameter.modelData.label
                                onToggled:settings.applyParameter(parameter.modelData.key,checked)
                            }
                        }
                        Button {
                            id:fullChoice
                            objectName:"full-choice-"+parameter.modelData.key
                            Layout.fillWidth:true
                            visible:parameter.kind.type==="choice" && !root.isToggle(parameter.modelData) && !parameter.kind.icons
                            text:root.parameterLabel(parameter.modelData,parameter.value)
                            Accessible.name:parameter.modelData.label+": "+text
                            contentItem:RowLayout {
                                ChoiceGlyph{visible:!!parameter.kind.icons;presentation:root.choiceIcon(parameter.modelData,parameter.value)}
                                Label{Layout.fillWidth:true;elide:Text.ElideRight;text:fullChoice.text}
                                ToolGlyph{svg:glyphs.smallDown}
                            }
                            // The existing parameter popup excludes canvas input across its entire extent.
                            onClicked:root.openParameter(settings.toolId,parameter.modelData,fullChoice,true)
                        }
                        GridLayout {
                            objectName:"full-choice-grid-"+parameter.modelData.key
                            visible:parameter.kind.type==="choice" && !!parameter.kind.icons
                            Layout.fillWidth:true
                            columns:Math.max(1,Math.min((parameter.kind.choices||[]).length,Math.floor(width/76)))
                            columnSpacing:4;rowSpacing:4
                            Repeater {
                                model:parameter.kind.icons?parameter.kind.choices:[]
                                delegate:ToolButton {
                                    id:choiceCard
                                    required property var modelData
                                    required property int index
                                    objectName:"full-icon-choice-"+parameter.modelData.key+"-"+index
                                    Layout.fillWidth:true;Layout.minimumWidth:0;Layout.preferredWidth:1
                                    Layout.preferredHeight:68
                                    checkable:true
                                    checked:JSON.stringify(parameter.value)===JSON.stringify(modelData[1])
                                    Accessible.name:modelData[0]
                                    ToolTip.visible:hovered;ToolTip.text:modelData[0]
                                    background:Rectangle {
                                        radius:8;color:choiceCard.checked?root.uiSelected:"transparent"
                                        border.color:choiceCard.checked?root.uiPrimary:"#c9ced4"
                                        border.width:choiceCard.checked?2:1
                                    }
                                    contentItem:ColumnLayout {
                                        spacing:2
                                        ChoiceGlyph {
                                            Layout.alignment:Qt.AlignHCenter
                                            Layout.preferredWidth:32;Layout.preferredHeight:32
                                            presentation:parameter.kind.icons[choiceCard.index]
                                        }
                                        Label {
                                            Layout.fillWidth:true
                                            text:choiceCard.modelData[0];horizontalAlignment:Text.AlignHCenter
                                            wrapMode:Text.WordWrap;maximumLineCount:2;elide:Text.ElideRight
                                            font.pixelSize:11;color:root.uiOnSurface
                                        }
                                    }
                                    onClicked:settings.applyParameter(parameter.modelData.key,modelData[1])
                                }
                            }
                        }
                        TextField {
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
                                    settings.applyParameter(parameter.modelData.key,values)
                                text=formatted
                            }
                            onAccepted:submit()
                            onEditingFinished:submit()
                        }
                        RowLayout {
                            visible:parameter.kind.type==="number"
                            Layout.fillWidth:true
                            Slider {
                                id:numeric
                                objectName:"full-slider-"+parameter.modelData.key
                                Layout.fillWidth:true
                                Layout.minimumWidth:60;Layout.preferredHeight:48
                                leftPadding:7;rightPadding:7
                                background:SemanticTrack {
                                    objectName:"preview-track-"+parameter.modelData.key
                                    x:numeric.leftPadding+5;y:(numeric.height-height)/2
                                    width:numeric.availableWidth-10;height:36
                                    descriptor:parameter.modelData
                                    fraction:numeric.displayPosition
                                }
                                handle:Rectangle {
                                    x:numeric.leftPadding+(numeric.mirrored?1-numeric.displayPosition:numeric.displayPosition)*(numeric.availableWidth-width)
                                    y:(numeric.height-height)/2
                                    width:10;height:40;radius:3;color:"transparent"
                                    border.color:root.uiPrimary;border.width:2
                                    Rectangle{anchors.fill:parent;anchors.margins:2;radius:1;border.color:"white";color:"transparent"}
                                }
                                focusPolicy:Qt.NoFocus
                                Accessible.name:parameter.modelData.label
                                property real lo:Number(parameter.kind.min ?? 0)
                                property real hi:Number(parameter.kind.max ?? 1)
                                readonly property real displayPosition:pressed?normalized(actual(value)):position
                                function actual(t){return root.sliderValue(parameter.modelData,t)}
                                function normalized(v){return root.sliderFraction(parameter.modelData,v)}
                                from:0;to:1
                                enabled:hi>lo
                                value:normalized(Number(parameter.value)||0)
                                function commitValue(){settings.applyParameter(parameter.modelData.key,actual(value))}
                                onMoved:root.queueParameter(settings.toolId,parameter.modelData.key,actual(value))
                                onPressedChanged:if(!pressed){
                                    root.flushParameter(settings.toolId,parameter.modelData.key)
                                    if(visible&&Math.abs(actual(value)-Number(parameter.value))>0.000001)commitValue()
                                }
                            }
                        }
                        Item {
                            visible:parameter.kind.type==="number" && (parameter.modelData.marks||[]).length>0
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
                                    Rectangle {x:-0.5;width:1;height:5;color:root.uiOnSurfaceVariant}
                                    Label {
                                        y:6
                                        x:Math.max(-parent.x,Math.min(-implicitWidth/2,parent.parent.width-parent.x-implicitWidth))
                                        text:modelData[1]
                                        font.pixelSize:10;color:root.uiOnSurfaceVariant
                                    }
                                }
                            }
                        }
                        RowLayout {
                            visible:parameter.kind.type==="range"
                            Layout.fillWidth:true
                            RangeSlider {
                                id:rangeControl
                                objectName:"full-range-"+parameter.modelData.key
                                Layout.fillWidth:true
                                Layout.preferredHeight:48
                                from:Number(parameter.kind.min ?? 0)
                                to:Number(parameter.kind.max ?? 1)
                                first.value:parameter.kind.type==="range"?Number(parameter.value[0]):from
                                second.value:parameter.kind.type==="range"?Number(parameter.value[1]):to
                                live:true
                                first.onMoved:root.queueParameter(settings.toolId,parameter.modelData.key,[first.value,second.value])
                                second.onMoved:root.queueParameter(settings.toolId,parameter.modelData.key,[first.value,second.value])
                                first.onPressedChanged:if(!first.pressed)root.flushParameter(settings.toolId,parameter.modelData.key)
                                second.onPressedChanged:if(!second.pressed)root.flushParameter(settings.toolId,parameter.modelData.key)
                                Accessible.name:parameter.modelData.label
                            }
                        }
                        Flow {
                            id:fullColorRow
                            visible:parameter.kind.type==="color"
                            Layout.fillWidth:true
                            spacing:3
                            // Reserve a full-size palette disclosure target.
                            // Avoid stranding it alone on a second row.
                            readonly property int presetCount:Math.max(1,Math.min(4,Math.floor((width+spacing-root.touchTarget)/(root.touchTarget+spacing))))
                            Repeater {
                                model:parameter.kind.type==="color"?root.paletteEntries(parameter.modelData).slice(0,fullColorRow.presetCount):[]
                                delegate:ToolButton {
                                    id:fullSwatch
                                    required property var modelData
                                    required property int index
                                    objectName:"full-swatch-"+parameter.modelData.key+"-"+index
                                    width:root.touchTarget;height:root.touchTarget;focusPolicy:Qt.NoFocus
                                    Accessible.name:modelData[0]
                                    property bool selected:root.hex(modelData[1])===root.hex(parameter.value)
                                    background:Rectangle {
                                        anchors.centerIn:parent;width:32;height:32;radius:16
                                        color:root.rgb(fullSwatch.modelData[1])
                                        border.color:fullSwatch.selected?root.uiPrimary:"#c9ced4"
                                        border.width:fullSwatch.selected?3:1
                                    }
                                    contentItem:Item {
                                        ToolGlyph {
                                            anchors.centerIn:parent
                                            visible:fullSwatch.selected
                                            svg:glyphs.check
                                            ink:Number(fullSwatch.modelData[1][0])+Number(fullSwatch.modelData[1][1])+Number(fullSwatch.modelData[1][2])>480?"#182433":"white"
                                        }
                                    }
                                    onClicked:settings.applyParameter(parameter.modelData.key,modelData[1])
                                }
                            }
                            IconButton {
                                id:fullPalette
                                objectName:"full-palette-"+parameter.modelData.key
                                glyph:glyphs.add
                                label:"More colors"
                                focusPolicy:Qt.NoFocus
                                implicitWidth:root.touchTarget;implicitHeight:root.touchTarget
                                onClicked:root.openParameter(settings.toolId,parameter.modelData,fullPalette,true)
                            }
                        }
                    }
                }
                Button {
                    objectName:"advancedSettingsHeading"
                    visible:settings.additionalParameters.length>0
                    Layout.fillWidth:true
                    text:settings.advancedExpanded?"Hide advanced settings":"Show advanced settings"
                    onClicked:settings.advancedExpanded=!settings.advancedExpanded
                }
                Repeater {
                    model: settings.menuData.rows_panel ? settings.menuData.rows_panel.actions : []
                    delegate: Button {
                        required property var modelData
                        Layout.fillWidth: true
                        text: modelData.label
                        enabled: modelData.enabled !== false
                        onClicked: rowAction.openAction(modelData)
                    }
                }
                Repeater {
                    model: settings.menuData.rows_panel ? settings.menuData.rows_panel.rows : []
                    delegate: ColumnLayout {
                        id: row
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        function reorderTo(target) {
                            let r=settings.menuData.rows_panel.reorder
                            let input=Object.assign({},r.input)
                            input[r.source_key]=row.modelData.key
                            input[r.target_key]=target.key
                            settings.applyAction({input:input})
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            IconButton {
                                glyph:glyphs.arrowUp
                                visible:!!settings.menuData.rows_panel.reorder
                                enabled:row.index>0
                                label:"Move up"
                                onClicked: row.reorderTo(settings.menuData.rows_panel.rows[row.index-1])
                            }
                            IconButton {
                                glyph:glyphs.arrowDown
                                visible:!!settings.menuData.rows_panel.reorder
                                enabled:row.index+1<settings.menuData.rows_panel.rows.length
                                label:"Move down"
                                onClicked: row.reorderTo(settings.menuData.rows_panel.rows[row.index+1])
                            }
                        }
                        Button {
                            Layout.fillWidth: true
                            text: row.modelData.label
                            highlighted: !!row.modelData.selected
                            enabled: !!row.modelData.primary
                            onClicked: settings.applyAction({input: row.modelData.primary})
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 4
                            Repeater {
                                model: row.modelData.actions
                                delegate: Button {
                                    required property var modelData
                                    text: modelData.label
                                    enabled: modelData.enabled !== false
                                    highlighted: !!modelData.selected
                                    onClicked: rowAction.openAction(modelData)
                                }
                            }
                        }
                    }
                }
                Label {
                    visible: !!settings.menuData.rows_panel && !!settings.menuData.rows_panel.reorder
                    text: "Use the arrows to reorder rows."
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }
        }
    }
}
