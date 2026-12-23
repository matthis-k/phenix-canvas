import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Dialogs
import QtQuick.Shapes
import Phenix.Canvas 1.0
import "ThemePalette.js" as Colors
import "SettingsSpacing.js" as SettingGap
import "ToolLabels.js" as ToolLabels

import "SidebarLayout.js" as SidebarLayout

ApplicationWindow {
    id: root
    NotebookCloseGuard { id: closeGuard; editor: canvas; host: root }
    onClosing: event => closeGuard.allow(event)
    width: 1100
    height: 760
    visible: true
    title: canvas.notebookName ? canvas.notebookName + " · Phenix Canvas" : "Phenix Canvas"
    required property QtObject systemAppearance
    required property var frontendPresenters
    readonly property bool systemDark: systemAppearance.dark
    // UI tokens are independent of paper, linked document colors, and brush state.
    property string themePaletteName:""
    readonly property var themePalettes:namedPalettes.filter(Colors.hasTheme)
    readonly property var currentThemePalette:themePalettes.find(p=>p.name===themePaletteName)||null
    readonly property var themeRoles:currentThemePalette
        ? (systemDark?currentThemePalette.appearance.dark:currentThemePalette.appearance.light)
        : (systemDark?Colors.dark:Colors.light)
    readonly property string currentThemeVariant:currentThemePalette?currentThemePalette.name:
        systemSwatchPalette.label
    readonly property bool darkChrome:Colors.luminance(themeRoles.surface)<0.18
    readonly property color uiPrimary:themeRoles.accent
    readonly property color uiOnSurface:themeRoles.text
    readonly property color uiOnSurfaceVariant:themeRoles.muted
    readonly property color uiSurface:themeRoles.surface
    readonly property color uiPasteboard:currentThemePalette
        ? Colors.blend(themeRoles.container,themeRoles.outline,0.2) : themeRoles.pasteboard
    readonly property color uiContainer:themeRoles.container
    readonly property color uiSelected:Colors.selectedSurface(themeRoles)
    readonly property color uiOutline:themeRoles.outline
    readonly property color uiFocus:themeRoles.accent
    readonly property color uiIndicator:themeRoles.muted
    readonly property color uiIndicatorTrack:Colors.blend(themeRoles.surface,themeRoles.muted,0.16)
    function selectThemePalette(name) {
        themePaletteName=themePalettes.some(p=>p.name===name)?name:""
        canvas.setUiPreference("themePaletteName",themePaletteName)
    }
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
    property string geometryMode: "construct"
    function geometryModeFor(tool) {
        return ToolLabels.geometry(tool) || geometryMode
    }
    function geometryModeLabel(mode) {
        return mode==="draw" ? qsTr("Draw") : qsTr("Construct")
    }
    function selectGeometryMode(mode) {
        geometryMode=mode
    }
    // The root is permanent; branch visibility never deactivates a tool.
    SidebarNavigation {
        id: sidebarNavigation
        capacity: root.sidebarCapacity
        layouts: root.sidebarLayouts
        onBranchRemembered: branches => {
            if (root.preferencesReady) canvas.setUiPreference("dockBranches", JSON.stringify(branches))
        }
    }
    property alias openDockBranch: sidebarNavigation.branch
    property alias dockBranches: sidebarNavigation.remembered
    property bool dockActivating: false
    property alias sidebarSpan: sidebarNavigation.span
    property alias sidebarResizing: sidebarNavigation.resizing
    property alias sidebarSnapWidth: sidebarNavigation.snapWidth
    property var sidebarUtility: null
    property real toolSidebarSpan:0
    function supportsSidebar(t) {
        return sidebarHost.supports(t)
    }
    // Browse one item per family, but keep the actual tools reachable by name.
    function groupedTools(tools) {
        const seen=new Set()
        return tools.filter(t=>{
            const family=t.variant?.family
            if(!family)return true
            if(seen.has(family))return false
            seen.add(family)
            return true
        })
    }
    function familyLabel(tool) {
        return ToolLabels.family(tool)
    }
    readonly property string polygonSidesKey:"__polygon_sides"
    readonly property string nativePolygonSidesKey:"polygon_sides"
    function variantTools(id) {
        const family=canvas.tools.find(t=>t.id===id)?.variant?.family
        return family ? canvas.tools.filter(t=>t.variant?.family===family) : []
    }
    function polygonSides(menu) {
        return Number(menu.panel?.values?.[nativePolygonSidesKey] ?? 4)
    }
    function allowsPolygonSides(tool,n) {
        const bounds=tool.variant?.polygon?.sides
        return !!bounds&&n>=bounds[0]&&n<=bounds[1]
    }
    function eligibleVariants(tools,n) {
        return tools.filter(t=>!t.variant.polygon||
            (!t.variant.polygon.alias_for&&allowsPolygonSides(t,n)))
    }
    function menuWithVariants(id) {
        const menu=canvas.menu(id)
        const family=variantTools(id)
        if(family.length<2)return menu
        const current=family.find(t=>t.id===id)
        const polygon=current?.variant.polygon
        const n=polygonSides(menu)
        const tools=eligibleVariants(family,n)
        const panel=menu.panel || ({title:menu.title,parameters:[],values:{}})
        const radial=menu.radial || ({sectors:[],palettes:[]})
        const axes=current.variant.axes || []
        const choices=(key,label,options)=>({
            key,label,quick:true,defining:true,kind:{type:"choice",choices:options,
                icons:options.map(option=>({path:family.find(t=>t.id===option[1])?.icon||""}))}
        })
        const extra=axes.length ? axes.map(axis=>{
            const available=axis.choices.map((option,i)=>({option,icon:axis.icons?.[i]}))
                .filter(row=>family.some(t=>t.id===row.option[1]))
            const parameter=choices(axis.key,axis.label,available.map(row=>row.option))
            parameter.kind.icons=available.map((row,i)=>row.icon?{path:row.icon}:parameter.kind.icons[i])
            return parameter
        }).filter(p=>p.kind.choices.length>1)
            : [choices("__tool_variant",current.variant.selector||qsTr("Variant"),
                tools.map(t=>[t.variant.label,t.id]))]
        const values=Object.assign({},panel.values)
        for(const parameter of extra)
            values[parameter.key]=parameter.key==="__tool_variant" ? polygon?.alias_for||id : id
        // One family-wide control even when the current preset has fixed sides.
        // On commit it either updates the active N or selects an eligible preset.
        if(polygon){
            extra.unshift({key:polygonSidesKey,label:qsTr("Sides"),quick:true,defining:true,integer:true,commit_on_release:true,
                        kind:{type:"number",min:polygon.limits[0],max:polygon.limits[1]}})
            values[polygonSidesKey]=n
        }
        return Object.assign({},menu,{panel:Object.assign({},panel,{
            parameters:extra.concat((panel.parameters||[]).filter(p=>!polygon||p.key!==nativePolygonSidesKey)),
            values
        }),radial:Object.assign({},radial,{
            sectors:extra.map(parameter=>({parameter})).concat((radial.sectors||[]).filter(e=>!polygon||e.parameter.key!==nativePolygonSidesKey))
        })})
    }
    function dockMembers(t) { if(t?.directShortcut)return [t];return groupedTools(related(t).filter(x=>x.gesture&&supportsSidebar(x))) }
    function dockKey(t) {
        return t && t.id ? (t.directShortcut ? "shortcut:"+t.id : t.gesture && t.group && dockMembers(t).length>1 ? "group:"+t.group.id : "tool:"+t.id) : ""
    }
    function branchState(key) { return sidebarNavigation.branchState(key) }
    readonly property string currentBranch:openDockBranch||dockKey(activeToolDescriptor)
    readonly property var allFamilyMembers: {
        const representative=canvas.tools.find(t=>currentBranch==="tool:"+t.id||
            (t.group&&currentBranch==="group:"+t.group.id))
        return representative?dockMembers(representative):[]
    }
    readonly property var familyGeometryModes:ToolLabels.geometryModes(allFamilyMembers)
    readonly property var familyMembers:familyGeometryModes.length>1
        ? allFamilyMembers.filter(t=>ToolLabels.geometry(t)===geometryMode) : allFamilyMembers
    readonly property bool familyAvailable:allFamilyMembers.length>1&&sidebarHost.hasToolLayouts
    readonly property real familyInset:familyAvailable?familyRailWidth:0
    readonly property bool inspectorAvailable:sidebarHost.hasToolLayouts&&supportsSidebar(activeToolDescriptor)&&!!activeToolDescriptor.menu&&
        (dockKey(activeToolDescriptor)===currentBranch||currentBranch==="shortcut:"+activeToolDescriptor.id)
    readonly property real sidebarCapacity:Math.max(0,width-compactRailWidth-Math.min(180,Math.max(96,width*0.32)))
    readonly property var sidebarLayouts:SidebarLayout.compose(
        sidebarUtility ? [sidebarUtility.layouts] : [
            familyAvailable ? sidebarHost.familyLayouts : [],
            inspectorAvailable ? sidebarHost.settingsLayouts : []
        ])
    readonly property var sidebarPresentation:sidebarNavigation.presentation
    readonly property real sidebarExtent:sidebarPresentation.minimum
    readonly property var displayedSidebar:sidebarResizing&&!sidebarUtility
        ? sidebarNavigation.dragPresentation : sidebarPresentation
    readonly property real displayedSidebarExtent:displayedSidebar.minimum
    readonly property bool familyVisible:!sidebarUtility&&familyAvailable&&displayedSidebarExtent>=familyInset
    readonly property bool settingsVisible:!sidebarUtility&&(displayedSidebar.mode==="quick"||displayedSidebar.mode==="full")
    readonly property bool fullSettings:settingsVisible&&displayedSidebar.mode==="full"
    // A selected-object panel is an opt-in sidebar capability, not a
    // special case for wireframes. It reuses the normal settings mount.
    readonly property bool contextualInspector: (activeToolDescriptor?.surfaces||[])
        .includes("canvas.surface.selection-inspector")
    readonly property bool inspectorShown: fullSettings || (settingsVisible && contextualInspector)
    property string inspectorSelection: ""
    onInspectorShownChanged:syncToolSettings()
    // Leaving Full during the drag hides the mounted controls without
    // transferring focus off the grip or rebuilding the inspector.
    onSidebarResizingChanged:if(!sidebarResizing&&!inspectorShown)syncToolSettings()
    function followInspectorSelection() {
        if (!contextualInspector) {inspectorSelection="";return}
        const row=quickMenu.rows_panel?.rows?.find(item=>item.selected)
        const key=row ? JSON.stringify([canvas.tool,row.primary]) : ""
        if(key===inspectorSelection)return
        inspectorSelection=key
        if(key && !settingsVisible && !sidebarUtility){
            openDockBranch=dockKey(activeToolDescriptor)
            requestSidebar("quick")
        }
        if(key && settings.dockMode)settings.resetScroll()
    }
    function resizeSidebar(width) { sidebarNavigation.resizeTo(width) }
    function finishSidebarResize(width, dragged) {
        if(sidebarNavigation.settle(width,dragged)===0 && sidebarUtility){sidebarUtility.close();sidebarSpan=0}
        canvas.forceActiveFocus()
    }
    function requestSidebar(mode) { sidebarNavigation.request(mode) }
    function rememberVariant(t) {
        if(t?.variant && branchState("variant:"+t.variant.family).tool!==t.id)
            sidebarNavigation.remember("variant:"+t.variant.family,{tool:t.id})
    }
    function preferredVariant(t){
        if(!t?.variant||t.directShortcut)return t
        const remembered=branchState("variant:"+t.variant.family).tool
        return variantTools(t.id).find(x=>x.id===remembered)||t
    }
    function activateDockMember(t) {
        if(!t || !t.gesture)return
        rememberVariant(t)
        dockActivating=true
        if(canvas.tool!==t.id)canvas.activate(t.id)
        dockActivating=false
        if(canvas.tool===t.id){
            geometryMode=geometryModeFor(t)
            rememberDockTool(activeToolDescriptor)
        }
    }
    function rememberDockTool(t) {
        const key=dockKey(t)
        if(key&&branchState(key).tool!==t.id)sidebarNavigation.remember(key,{tool:t.id})
    }
    function recalledDockMember(t,state) {
        const key=dockKey(t)
        if(!state.tool||!key.startsWith("group:"))return null
        const member=canvas.tools.find(x=>x.id===state.tool)
        // Hidden presets can still be selected deliberately via search or a
        // shortcut. Restore those just like any other remembered family member.
        return member?.gesture&&!(member.file_input?.length)&&supportsSidebar(member)&&
            dockKey(member)===key ? member : null
    }
    function rememberedMember(t,state) {
        if(t.directShortcut)return t
        const active=activeToolDescriptor
        return active.id&&dockKey(active)===dockKey(t) ? active
            : recalledDockMember(t,state)||t
    }
    function closeSidebarUtility() { if(sidebarUtility)sidebarUtility.close() }
    // Show a panel in place of the tool settings; false while there is no room.
    function showUtility(panel) {
        if(!sidebarHost.utilityMount)return false
        const widthBefore=sidebarUtility?toolSidebarSpan:sidebarSpan
        closeSidebarUtility()
        toolSidebarSpan=widthBefore
        sidebarUtility=panel
        resizeSidebar(Math.min(panel.desiredWidth,sidebarCapacity))
        return true
    }
    function hideUtility() {
        sidebarUtility=null
        resizeSidebar(toolSidebarSpan)
    }
    function focusCanvas() { if(canvas.enabled)canvas.forceActiveFocus() }
    function selectDockRoot(t) {
        closeSidebarUtility()
        if(!t.gesture || (t.file_input && t.file_input.length)){openTool(t);return}
        const key=dockKey(t)
        if(dockMembers(t).length>1){
            const member=dockKey(activeToolDescriptor)!==key ? recalledDockMember(t,branchState(key)) : null
            const close=!member&&openDockBranch===key&&familyVisible
            if(member)activateDockMember(member)
            sidebarNavigation.selectFamily(key,close,familyRailWidth)
        }else{
            activateDockMember(t)
            sidebarNavigation.selectRoot(key,!!t.menu)
        }
        syncToolSettings()
        canvas.forceActiveFocus()
    }
    function selectDockLeaf(t) {
        if(t.file_input && t.file_input.length){openTool(t);return}
        const keepFull=fullSettings
        const key=dockKey(t)
        activateDockMember(t)
        sidebarNavigation.selectMember(key,!!t.menu,keepFull)
        syncToolSettings()
        canvas.forceActiveFocus()
    }
    function toggleDockSettings(t, fromRoot, toggle) {
        if(!t.gesture || (t.file_input && t.file_input.length))return
        const key=dockKey(t)
        const member=fromRoot?rememberedMember(t,branchState(key)):t
        if(!member.menu)return
        const fold=toggle&&settingsVisible&&canvas.tool===member.id
        closeSidebarUtility()
        activateDockMember(member)
        sidebarNavigation.toggleSettings(key,fold,familyInset)
        syncToolSettings()
        canvas.forceActiveFocus()
    }
    function dockInward(dx) { return dockX>0.5?-dx:dx }
    function followExternalTool() {
        if(dockActivating)return
        const t=canvas.tools.find(x=>x.id===canvas.tool)
        if(!t)return
        rememberVariant(t)
        geometryMode=geometryModeFor(t)
        const layer=sidebarUtility?"":sidebarPresentation.mode
        const key=dockKey(t)
        rememberDockTool(t)
        sidebarNavigation.followTool(key,layer,!!t.menu,familyInset)
        syncToolSettings()
    }
    function syncToolSettings() {
        if(!preferencesReady||!settings)return
        const wanted=inspectorShown&&canvas.tool
        if(!wanted){
            if(settings.dockMode && settings.opened && !sidebarResizing)settings.close()
            return
        }
        settings.dockMode=true
        settings.toolId=canvas.tool
        settings.menuData=menuWithVariants(canvas.tool)
        if(!settings.opened)settings.open()
    }
    function refreshFullSettings() {
        if(inspectorShown && settings.toolId===canvas.tool)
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
    readonly property var systemSwatchPalette:Colors.systemSwatches(systemDark)
    // An empty selection means contributed tool presets. Only the reserved
    // system selection follows the OS; old saved names remain explicit.
    property string activePaletteName:Colors.defaultSwatches
    readonly property var paletteChoices:[
        {label:qsTr("Tool presets"),key:""},
        {label:qsTr("System · %1").arg(systemSwatchPalette.label),
            shortLabel:qsTr("System · %1").arg(systemDark?qsTr("Mocha"):qsTr("Latte")),key:Colors.defaultSwatches}
    ].concat(namedPalettes.map(p=>({label:p.name,key:p.name})),builtInPaletteChoices)
    // Keep an old custom name valid even if it used our newly reserved prefix.
    readonly property var builtInPaletteChoices:Colors.builtInSwatches.map(p=>{
        let key=p.key
        while(namedPalettes.some(custom=>custom.name===key))key="@"+key
        return {key:key,label:p.label,shortLabel:p.label.slice("Catppuccin ".length),colors:p.colors}
    })
    function paletteEntries(parameter,name=undefined) {
        if(name===undefined){
            if(!parameter)return []
            name=activePaletteName
        }
        const builtIn=name===Colors.defaultSwatches?systemSwatchPalette:
            builtInPaletteChoices.find(p=>p.key===name)
        if(builtIn)return builtIn.colors.map(c=>[c,parsePaintHex(c)])
        const palette=namedPalettes.find(p=>p.name===name)
        return palette ? palette.colors.map(c=>[root.hex(c),c]) : (parameter?.kind.choices||[])
    }
    function selectSwatchPalette(name) {
        if(activePaletteName===name)return
        activePaletteName=name
        canvas.setUiPreference("activePaletteName",name)
    }
    function savePalettes(palettes,name) {
        namedPalettes=palettes
        activePaletteName=name
        canvas.setUiPreference("namedPalettes",JSON.stringify(palettes))
        canvas.setUiPreference("activePaletteName",name)
        if(themePaletteName && !themePalettes.some(p=>p.name===themePaletteName))selectThemePalette("")
    }
    function paletteNameAvailable(name) {
        const key=name.trim()
        return key.length>0 && key!==Colors.defaultSwatches &&
            !Colors.builtInSwatches.some(p=>p.key===key) && !builtInPaletteChoices.some(p=>p.key===key) &&
            !namedPalettes.some(p=>p.name===key)
    }
    function createPalette(name,colors) {
        name=name.trim()
        if(!paletteNameAvailable(name))return false
        savePalettes(namedPalettes.concat([{name:name,colors:colors.map(c=>Array.from(c))}]),name)
        return true
    }
    function replacePalette(name,colors) {
        savePalettes(namedPalettes.map(p=>p.name===name?Object.assign({},p,{colors:colors}):p),activePaletteName)
    }
    function renamePalette(oldName,newName) {
        if(!paletteNameAvailable(newName))return
        const wasTheme=themePaletteName===oldName
        savePalettes(namedPalettes.map(p=>p.name===oldName?Object.assign({},p,{name:newName}):p),newName)
        if(wasTheme)selectThemePalette(newName)
    }
    function setPaletteTheme(name,appearance) {
        if(appearance && !Colors.hasTheme({appearance:appearance}))return
        savePalettes(namedPalettes.map(p=>{
            if(p.name!==name)return p
            let updated=Object.assign({},p)
            if(appearance)updated.appearance=appearance
            else delete updated.appearance
            return updated
        }),activePaletteName)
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
    property bool firstDrawing: false
    // ApplicationWindow already pads its content for the status bar. Lay out
    // against that content, not the window, or its bottom leaves the screen.
    readonly property real contentHeight: contentItem.height
    readonly property int safeMargin: 8
    // Android reports the part of its bottom inset that overlaps the window.
    readonly property real safeBottomMargin: 8 + Math.max(0,canvas.systemBottomInset-bottomPadding)
    readonly property real safeHeight:Math.max(0,contentHeight-safeMargin-safeBottomMargin)
    readonly property var paperStyle: canvas.pagePaperStyle
    readonly property color previewPaper:canvas.effectivePaperColor
    function applyPaperStyle(style, save) {
        if(!canvas.setPaperStyle(style))return false
        if(save)canvas.setUiPreference("paperStyle",JSON.stringify({customColor:style.customColor,color:style.color}))
        return true
    }
    Component.onCompleted: loadPalettePreferences()
    function loadPalettePreferences() {
        const savedPalettes=String(canvas.uiPreference("namedPalettes",""))
        try {
            const parsed=JSON.parse(savedPalettes||"[]")
            namedPalettes=Array.isArray(parsed)?parsed.filter(p=>p && typeof p.name==="string" &&
                p.name!==Colors.defaultSwatches && Array.isArray(p.colors)):[]
        } catch(e) { namedPalettes=[] }
        const savedName=String(canvas.uiPreference("activePaletteName",Colors.defaultSwatches))
        activePaletteName=paletteChoices.some(p=>p.key===savedName)?savedName:Colors.defaultSwatches
        const savedTheme=String(canvas.uiPreference("themePaletteName",""))
        themePaletteName=themePalettes.some(p=>p.name===savedTheme)?savedTheme:""
    }
    function loadPreferences() {
        if (preferencesReady || canvas.tools.length === 0) return
        // The notebook is added to recents after the first successful open.
        firstDrawing=canvas.uiPreference("recentNotebooks",[]).length===0
        pins=canvas.sidebarPins()
        recentColors=JSON.parse(String(canvas.uiPreference("recentColors","[]")))
        variants=JSON.parse(String(canvas.uiPreference("variants","{}")))
        try {
            const branches=JSON.parse(String(canvas.uiPreference("dockBranches","{}"))) || ({})
            const geometry="group:phenix.geometry.tools"
            if(!branches[geometry]){
                const legacy=branches["group:canvas.construction.references"] || branches["group:phenix.geometry.shapes"]
                if(legacy)branches[geometry]=legacy
            }
            dockBranches=branches
        }
        catch(e) { dockBranches=({}) }
        openDockBranch=""
        sidebarSpan=0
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
        canvas.saveSidebarPins(pins)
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
        if(canvas.tool && !ids.includes(canvas.tool)) ids.push(canvas.tool)
        let seen=new Set()
        return ids.map(id=>{
            const t=canvas.tools.find(t=>t.id===id)
            return t?.variant && pins.includes(id) && !t.variant.group_pin
                ? Object.assign({},t,{directShortcut:true}) : t
        }).filter(t=>{
            if(!supportsSidebar(t))return false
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
        return Math.max(safeMargin,Math.min(root.contentHeight-h-safeBottomMargin,y))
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
        quickPopup.menuData=menuWithVariants(id)
        quickPopup.fromSettings=!!fromSettings
        quickPopup.open()
    }
    // Each input event updates the local thumb immediately. Only the
    // newest value for a property is applied at the next display tick.
    property var pendingParameterValues:({})
    function parameterQueueKey(id,key){return JSON.stringify([id,key])}
    function textSizeParameter(id,key){return id==="phenix.text.edit" && key==="size"}
    function queueParameter(id,key,value){
        pendingParameterValues[parameterQueueKey(id,key)]={id:id,key:key,value:value}
        // Preview text in the native editor but keep one document edit per drag.
        if(textSizeParameter(id,key)){inlineText.previewSize=value; return}
        // Changing sides can switch tools. Wait until pointer release.
        if(key!==polygonSidesKey&&!parameterFrameTimer.running)parameterFrameTimer.start()
    }
    function flushParameter(id,key){
        const k=parameterQueueKey(id,key),entry=pendingParameterValues[k]
        if(entry){delete pendingParameterValues[k];applyParameter(entry.id,entry.key,entry.value)}
    }
    function discardParameter(id,key){
        delete pendingParameterValues[parameterQueueKey(id,key)]
    }
    function flushParameters(){
        const queued=pendingParameterValues
        pendingParameterValues={}
        for(const k in queued){
            const entry=queued[k]
            if(entry.key===polygonSidesKey||textSizeParameter(entry.id,entry.key))pendingParameterValues[k]=entry
            else applyParameter(entry.id,entry.key,entry.value)
        }
    }
    Timer{id:parameterFrameTimer;interval:16;repeat:false;onTriggered:root.flushParameters()}
    function activateVariant(id,next,n) {
        const sides=next.variant.polygon?.sides
        if(sides&&sides[0]!==sides[1]&&!canvas.setParameter(next.id,nativePolygonSidesKey,n))return false
        if(canvas.tool!==next.id){
            if (next.id!==id && next.variant.shared_parameters?.length) {
                const from=canvas.menu(id).panel?.values || {}
                const to=canvas.menu(next.id).panel?.values || {}
                for(const key of next.variant.shared_parameters) {
                    if(from[key]!==undefined && to[key]!==undefined && JSON.stringify(from[key])!==JSON.stringify(to[key]) &&
                       !canvas.setParameter(next.id,key,from[key]))return false
                }
            }
            canvas.activate(next.id)
            if(settings.opened && settings.toolId===id){
                settings.toolId=next.id
                settings.menuData=menuWithVariants(next.id)
            }
            if(quickPopup.opened&&quickPopup.toolId===id)quickPopup.close()
        }else if(sides){
            const menu=menuWithVariants(next.id)
            if(settings.opened&&settings.toolId===next.id&&!settings.dockMode)settings.menuData=menu
            if(quickPopup.opened&&quickPopup.toolId===next.id)quickPopup.menuData=menu
        }
        return canvas.tool===next.id
    }
    function applyParameter(id,key,value) {
        delete pendingParameterValues[parameterQueueKey(id,key)]
        if(key==="__tool_variant"||key===polygonSidesKey||key.startsWith("__preset_")){
            const tools=variantTools(id)
            const current=tools.find(t=>t.id===id)
            if(!current)return false
            if(key.startsWith("__preset_")){
                const axis=current.variant.axes?.find(a=>a.key===key)
                const next=tools.find(t=>t.id===value)
                return !!next && !!axis?.choices.some(option=>option[1]===value) && activateVariant(id,next)
            }
            if(key==="__tool_variant"){
                if(current.variant.axes?.length)return false
                const n=polygonSides(canvas.menu(id))
                const next=eligibleVariants(tools,n).find(t=>t.id===value)
                return !!next&&activateVariant(id,next,n)
            }
            const n=Number(value),policy=current.variant.polygon
            if(!policy||!Number.isInteger(n)||n<policy.limits[0]||n>policy.limits[1])return false
            if(allowsPolygonSides(current,n))return activateVariant(id,current,n)
            const target=policy.side_fallbacks.find(entry=>entry[0]===n)?.[1]||policy.default_fallback
            const next=eligibleVariants(tools,n).find(t=>t.id===target)
            return !!next&&activateVariant(id,next,n)
        }
        const applied=canvas.setParameter(id,key,value)
        if (textSizeParameter(id,key)){inlineText.previewSize=NaN}
        if (!applied) return false
        // toolSettingsChanged has already synchronously refreshed the
        // active menu. Reuse it instead of rebuilding the radial catalog.
        let menu=id===canvas.tool?quickMenu:menuWithVariants(id)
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
        settings.toolId=t.id; settings.menuData=menuWithVariants(t.id); settings.open()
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
    function loadColor(v) {
        let r=Number(v[0])/255,g=Number(v[1])/255,b=Number(v[2])/255
        let hi=Math.max(r,g,b),lo=Math.min(r,g,b),delta=hi-lo
        let h=delta===0?0:hi===r?((g-b)/delta+6)%6:hi===g?(b-r)/delta+2:(r-g)/delta+4
        advancedColor.hue=h/6
        advancedColor.saturation=hi===0?0:delta/hi
        advancedColor.brightness=hi
    }
    readonly property alias glyphSet:glyphs
    // Shared application chrome; tool and mode glyphs stay plugin-owned.
    QtObject {
        id:glyphs
        readonly property string notebook:"M 7 19 V 5 Q 7 3 9 3 H 18 Q 20 3 20 5 V 19 Q 20 21 18 21 H 9 Q 7 21 7 19 Z M 4 7 H 9 M 4 12 H 9 M 4 17 H 9 M 11 8 H 16 M 11 12 H 16 M 11 16 H 14"
        readonly property string folder:"M 4 5 H 9 L 11 7 H 20 Q 21 7 21 8 V 18 Q 21 19 20 19 H 4 Q 3 19 3 18 V 6 Q 3 5 4 5 Z"
        readonly property string allTools:"M 5 4 H 9 Q 10 4 10 5 V 9 Q 10 10 9 10 H 5 Q 4 10 4 9 V 5 Q 4 4 5 4 Z M 15 4 H 19 Q 20 4 20 5 V 9 Q 20 10 19 10 H 15 Q 14 10 14 9 V 5 Q 14 4 15 4 Z M 5 14 H 9 Q 10 14 10 15 V 19 Q 10 20 9 20 H 5 Q 4 20 4 19 V 15 Q 4 14 5 14 Z M 15 14 H 19 Q 20 14 20 15 V 19 Q 20 20 19 20 H 15 Q 14 20 14 19 V 15 Q 14 14 15 14 Z"
        readonly property string palette:"M 12 3 C 7 3 3 7 3 12 S 7 21 12 21 H 13 C 15 21 16 19 14.5 17.8 C 13.4 16.8 14.1 15 15.5 15 H 18 C 20 15 21 13.5 21 12 C 21 7 17 3 12 3 Z M 7.4 12 H 7.6 M 9.4 7.6 H 9.6 M 14.4 7.6 H 14.6 M 17.4 11 H 17.6"
        readonly property string panHand:"M 8 13.5 V 6 A 1.5 1.5 0 0 1 11 6 V 10 M 11 10 V 4.5 A 1.5 1.5 0 0 1 14 4.5 V 10.5 V 6 A 1.5 1.5 0 0 1 17 6 V 11 V 8.5 A 1.5 1.5 0 0 1 20 8.5 V 14.5 C 20 18.5 17 21 13.5 21 C 10.5 21 8.5 19.5 6.5 17 L 4 14 A 1.5 1.5 0 0 1 6.1 11.9 L 8 13.5"
        readonly property string undo:"M 9 5 L 4 10 L 9 15 M 4 10 H 14 Q 20 10 20 16 V 18"
        readonly property string redo:"M 15 5 L 20 10 L 15 15 M 20 10 H 10 Q 4 10 4 16 V 18"
        readonly property string smallDown:"M 7.5 10 L 12 14.5 L 16.5 10"
        readonly property string check:"M 5.5 12 L 10 16.5 L 19 7.5"
        readonly property string chevronLeft:"M 14.5 6.5 L 9 12 L 14.5 17.5"
        readonly property string chevronRight:"M 9.5 6.5 L 15 12 L 9.5 17.5"
        readonly property string close:"M 6.5 6.5 L 17.5 17.5 M 17.5 6.5 L 6.5 17.5"
        readonly property string bookmark:"M 7 4 H 17 Q 18 4 18 5 V 20 L 12 16 L 6 20 V 5 Q 6 4 7 4 Z"
        readonly property string pushPin:"M 8 4 H 16 M 9 4 V 10 L 6.5 13 V 14.5 H 17.5 V 13 L 15 10 V 4 M 12 14.5 V 20.5"
        readonly property string addSmall:"M 12 5.5 V 18.5 M 5.5 12 H 18.5"
        readonly property string adjustments:"M 4 6 H 9 M 13 6 H 20 M 11 4 V 8 M 4 12 H 14 M 18 12 H 20 M 16 10 V 14 M 4 18 H 7 M 11 18 H 20 M 9 16 V 20"
        readonly property string arrowRight:"M 4.5 12 H 19.5 M 14 6.5 L 19.5 12 L 14 17.5"
        readonly property string add:"M 12 4.5 V 19.5 M 4.5 12 H 19.5"
        readonly property string save:"M 5 4 H 17 L 20 7 V 20 H 4 V 4 Z M 8 4 V 10 H 16 V 4 M 8 20 V 14 H 16 V 20"
        readonly property string share:"M 6 12 V 20 H 18 V 12 M 12 15 V 4 M 8 8 L 12 4 L 16 8"
        readonly property string more:"M 6 12 H 6.5 M 11.75 12 H 12.25 M 17.5 12 H 18"
    }
    component ToolGlyph: CanvasToolIcon { theme:root }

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
                if(preview.frame!==undefined || track.signature===entry.signature){
                    track.setPreviewFrame(preview.frame)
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
    component SettingField: CanvasSettingField { services:root }
    component SettingOptionCard: CanvasOptionCard { services:root }

    component PreviewTrack: CanvasStrokePreview { services:root }

    component SemanticTrack: CanvasSemanticTrack { services:root }

    // All contributed choice/gesture icons share the same cached asset source.
    component ChoiceGlyph: CanvasChoiceIcon {theme:root}

    // Qt ScrollView flicks with touch and still handles wheel/trackpad
    // input. Tablet events are separate: only a pen drag adds scrolling.
    component PenScroll: CanvasPenScroll {}

    // Route a tablet's horizontal drag to a horizontal slider instead of
    // using the synthesized mouse stream or the panel's vertical scroll.
    component StylusSlider: CanvasStylusSlider {}

    component SidebarScrollView: CanvasScrollView {}

    component SidebarFlickable: CanvasFlickable {}

    component SidebarListView: CanvasListView {}

    component IconButton: CanvasRailButton { services:root }
    component ViewStat: CanvasViewStat { services:root;editor:canvas }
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
    // An option disappears together with the option that it depends on.
    function parameterVisible(p,values,all) {
        if(!p.visible_when)return true
        const owner=(all||[]).find(q=>q.key===p.visible_when[0])
        if(owner&&owner.key!==p.key&&!parameterVisible(owner,values,all))return false
        const current=values[p.visible_when[0]],expected=p.visible_when[1]
        return current===expected||(expected&&typeof expected==="object"&&
            typeof expected.length==="number"&&Array.from(expected).includes(current))
    }
    function refreshQuick() {
        quickMenu=canvas.tool ? menuWithVariants(canvas.tool) : ({})
        // The dock popover remains scalar/choice-only; ranges are available
        // in full settings and in the radial wheel.
        const panel=quickMenu.panel
        let descriptors=panel?panel.parameters.filter(p=>p.quick && p.kind.type!=="range"
            && parameterVisible(p,panel.values,panel.parameters)
            && (!activeColorParameter || p.key!==activeColorParameter.key)):[]
        if(JSON.stringify(descriptors)!==JSON.stringify(quickParameters))quickParameters=descriptors
        followInspectorSelection()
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
    function sliderStops(p) {
        const kind=p.kind||{}
        if(kind.type!=="number")return []
        const lo=Number(kind.min),hi=Number(kind.max)
        const stops=(kind.choices||[]).map(Number).filter(x=>Number.isFinite(x)&&x>=lo&&x<=hi&&(!p.integer||Number.isInteger(x)))
        if(stops.length)return [...new Set(stops)].sort((a,b)=>a-b)
        if(p.snap_marks)return (p.marks||[]).map(mark=>Number(mark[0]))
        if(p.integer&&Math.floor(hi)-Math.ceil(lo)<12)
            return Array.from({length:Math.max(0,Math.floor(hi)-Math.ceil(lo)+1)},(_,i)=>Math.ceil(lo)+i)
        return []
    }
    function sliderValue(p, fraction) {
        const kind=p.kind||{},lo=Number(kind.min ?? 0),hi=Number(kind.max ?? 1)
        const t=Math.max(0,Math.min(1,fraction))
        const v=t===0?lo:t===1?hi:p.logarithmic&&lo>0?lo*Math.pow(hi/lo,t):lo+(hi-lo)*t
        if(p.integer)return Math.max(Math.ceil(lo),Math.min(Math.floor(hi),Math.round(v)))
        if(p.snap_marks){
            // A small magnet around each tick, without discretizing the slider.
            const stops=(p.marks||[]).map(mark=>({value:Number(mark[0]),at:sliderFraction(p,mark[0])}))
            for(const stop of stops){
                const neighbor=stops.reduce((gap,other)=>other===stop?gap:Math.min(gap,Math.abs(other.at-stop.at)),Infinity)
                if(Math.abs(stop.at-t)<=Math.min(.027,neighbor/3))return stop.value
            }
        }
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
        function onHistoryAvailabilityChanged() { if (canvas.canUndo) root.firstDrawing=false }
        function onFingerDrawChanged() { root.firstDrawing=false }
        function onToolsChanged() { root.previewContext++;root.loadPreferences();root.refreshDockModel();root.colorRevision++ }
        function onParameterPreviewsReady(results,valid){root.finishPreviewBatch(results,valid)}
        function onToolChanged() {
            inlineText.previewSize=NaN
            toolPopupHost.dismiss()
            root.followExternalTool()
            root.refreshDockModel()
            root.refreshQuick()
            // Reconcile after the active descriptor and visible branch bindings settle.
            Qt.callLater(root.syncToolSettings)
        }
        function onToolSettingsChanged() { root.colorRevision++;root.refreshQuick();root.refreshFullSettings() }
        function onDocumentPaintChanged(){root.previewContext++;root.colorRevision++;root.refreshQuick();root.refreshFullSettings()}
        function onInteractionChanged() {
            root.refreshQuick()
            const tool=canvas.tool, prompt=canvas.interaction.prompt
            if (prompt?.input && inlineText.editing && inlineText.tool===tool)
                inlineText.prompt=prompt
            if (prompt?.input && !inlineText.editing)
                Qt.callLater(()=>{if(canvas.tool===tool && canvas.interaction.prompt?.input && !inlineText.editing)
                    inlineText.begin(tool,canvas.interaction.prompt,canvas.interaction.cancel)})
        }
        function onInlineEditCommitRequested() { if (inlineText.editing) inlineText.finish(false) }
        // Inspector actions may target the current selection even when the
        // main interaction hint and parameter values did not change.
        function onToolMenuContextChanged() {
            if(root.contextualInspector||(root.fullSettings&&settings.menuData.rows_panel)){
                root.refreshQuick()
                root.refreshFullSettings()
            }
            // Utility row panels can stay open alongside a different active
            // canvas tool. Their data follows the current editing context too.
            if(settings.opened&&settings.toolId!==canvas.tool&&settings.menuData.rows_panel)
                settings.menuData=root.menuWithVariants(settings.toolId)
        }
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
        const modes=ToolLabels.geometryModes(canvas.tools)
        const mode=modes.length===1 ? modes[0] : geometryMode
        const matches=canvas.tools.filter(t=>{
            const category=t.group?t.group.label:"Other"
            if(term)return ToolLabels.matches(t,term)
            if(toolGroup==="All")return true
            return category===toolGroup&&(!ToolLabels.geometry(t)||ToolLabels.geometry(t)===mode)
        })
        return term ? matches : groupedTools(matches)
    }
    function openLibrary() {
        let active=canvas.tools.find(t=>t.id===canvas.tool)
        toolGroup=active && active.group ? active.group.label : "All"
        toolLibrary.query=""
        toolLibrary.open()
    }
    function openTool(t,anchor) {
        if (t.file_input && t.file_input.length) {
            mediaDialog.importTool = t
            mediaDialog.open()
        } else if (t.menu && t.gesture && canvas.tool === t.id && anchor) {
            root.openToolOptions(t,anchor)
        } else if (t.menu && !t.gesture) {
            root.openSettings(t)
        } else { canvas.activate(t.id); canvas.forceActiveFocus() }
    }
    Material.theme: root.darkChrome?Material.Dark:Material.Light
    Material.accent:root.uiPrimary
    Material.primary:root.uiPrimary
    Material.foreground:root.uiOnSurface
    Material.background:root.uiSurface
    function applyPasteChoice(choice,at) {
        const result=choice.clipboardSlot
            ? framePresenters.invokeClipboard(choice.clipboardSlot,choice.input,at)
            : canvas.actionResult(choice.clipboardTool,choice.input)
        if(result?.error) {root.exportNotice=result.error;exportNoticeTimer.restart()}
    }
    function pasteOnCanvas(tool) {
        const area=visibleViewArea()
        const mouse=canvasHover.point.position
        const at=canvasHover.hovered&&mouse.x>=area.x&&mouse.x<=area.x+area.width&&
            mouse.y>=area.y&&mouse.y<=area.y+area.height
            ? mouse : Qt.point(area.x+area.width/2,area.y+area.height/2)
        const external=framePresenters.clipboardSections().reduce((rows,s)=>rows.concat(s.menu.choices),[])
        const local=canvas.clipboardObjectChoices(tool,at).map(row=>
            Object.assign({},row,{label:external.length ? qsTr("Paste Canvas objects") : row.label}))
        const choices=external.concat(local)
        if(choices.length===1)applyPasteChoice(choices[0],at)
        else if(choices.length>1)contextBubble.openAt([{menu:{title:qsTr("Paste"),choices}}],at)
        else {root.exportNotice=qsTr("Clipboard has no supported Canvas content.");exportNoticeTimer.restart()}
        if(choices.length<2)framePresenters.releaseClipboardSnapshot()
    }
    CanvasSurface {
        id: canvas
        objectName: "canvasSurface"
        HoverHandler {
            id:canvasHover
            acceptedDevices:PointerDevice.Mouse|PointerDevice.TouchPad
        }
        extensionPasteHandler:function(tool){root.pasteOnCanvas(tool)}
        onNotebookPageSwiped:{
            if(pagePicker.opened)pagePicker.revealActivePage()
            pageTurnNoticeTimer.restart()
        }
        onNotebookAddPageRequested:pageSize.begin(true)
        paletteDrawingDefaults: ({
            paper:root.themeRoles.paper||root.themeRoles.surface,
            pencil:root.themeRoles.pencil||root.themeRoles.text,
            pasteboard:root.uiPasteboard
        })
        inputExclusion: dock
        secondaryInputExclusion: root.inspectorShown ? settings : null
        auxiliaryInputExclusion:interactionStrip
        extensionInputHitTest:function(x,y){
            // The outer grip straddles the dock. Its canvas-side half
            // must claim pen contact before CanvasItem treats it as ink.
            return dock.edgeGripContainsScene(x,y)||framePresenters.interceptsSceneInput(Qt.point(x,y))
        }
        extensionContextProvider:framePresenters.hasContextActions
            ? function(x,y,selected,allowCreation){return framePresenters.clipboardSections().concat(framePresenters.contextSections(Qt.point(x,y),selected,allowCreation))} : undefined
        extensionDestinationHandler:function(provider,schema,target,area,checkOnly){
            return framePresenters.resolveDestination(provider,schema,target,area,checkOnly)
        }
        inlineInputExclusion:inlineText.editing ? inlineText : null
        inlineHiddenObject:inlineText.visible ? inlineText.displayed?.object || "" : ""
        Accessible.role: Accessible.Pane
        Accessible.name: "Drawing surface"
        Accessible.description:pagePicker.pages.length>1 ? qsTr("Page Up and Page Down move between notebook pages.") : ""
        enabled: !openDialog.visible && !notebookCopyFile.visible && !diagnosticSave.visible && !diagnosticConsent.opened && !diagnosticDiscard.opened && !contextBubble.opened && !mediaDialog.visible && !framePresenters.dialogVisible && !rowAction.opened && !advancedColor.opened && !toolPopupHost.opened && !exportFile.visible && !root.framingExport && !newNotebook.opened && !renamePage.opened && !paperSnapMenu.opened && !paperSettings.opened
        focus: true
        // Use the focused drawing surface, not a window shortcut: text
        // fields and tool bindings keep their own keyboard behavior.
        Keys.priority:Keys.AfterItem
        Keys.onPressed:event=>{
            if(event.modifiers!==Qt.NoModifier ||
               (event.key!==Qt.Key_PageUp && event.key!==Qt.Key_PageDown))return
            if(!event.isAutoRepeat && pagePicker.step(event.key===Qt.Key_PageUp ? -1 : 1)){
                pageTurnNoticeTimer.restart()
                event.accepted=true
            }
        }
        toolPopupCapability:toolPopupHost.capability
        onToolPopupRequested:(tool,position)=>toolPopupHost.present(tool,position)
        onContextRequested: (sections, position) => {
            const direct=sections.find(section=>!!section.open_settings)
            if(direct){
                if(canvas.action(direct.tool,direct.open_settings)){
                    if(direct.tool===canvas.tool){
                        root.requestSidebar("full")
                        root.syncToolSettings()
                    }
                    if(!root.fullSettings||direct.tool!==canvas.tool)root.openSettings({id:direct.tool})
                }
            }else{
                const frame=sections.reduce((all,s)=>all.concat(s.menu?.choices||[]),[]).find(c=>c.frame)?.frame
                // A frame has dedicated Duplicate/Delete actions. Keep the
                // ordinary selection actions for groups and other objects.
                const filtered=frame ? sections.map(s=>{
                    const list=s.menu?.choices||[]
                    return Object.assign({},s,{menu:Object.assign({},s.menu,{choices:list.filter(c=>{
                        const cmd=c.input
                        if(cmd?.ids?.length!==1||!Number.isSafeInteger(cmd.ids[0])||String(cmd.ids[0])!==frame.id)
                            return true
                        return cmd.context!=="duplicate"&&cmd.context!=="delete"&&
                            (frame.portable!==false||(cmd.context!=="cut"&&cmd.context!=="copy"))
                    })})})
                }).filter(s=>s.menu.choices.length) : sections
                contextBubble.openAt(filtered,position)
            }
        }
        anchors.fill: parent
    }
    CanvasInlineText {
        id:inlineText
        anchors.fill:canvas
        z:5
        surface:canvas
        selectionPrompt:canvas.interaction.prompt?.input ? null : canvas.interaction.prompt || null
        accent:root.uiPrimary
        panel:root.uiSurface
        onEnded:canvas.forceActiveFocus()
    }
    // Frontend services, not a reference to the editor or the shell's
    // private item tree. Both built-in and alternate presenters see these.
    QtObject {
        id:toolPopupServices
        readonly property string geometryMode:root.geometryMode
        function selectGeometryMode(mode){root.selectGeometryMode(mode)}
        readonly property Item contentItem:root.contentItem
        readonly property real width:root.width
        readonly property real height:root.contentHeight
        readonly property real safeHeight:root.safeHeight
        readonly property real safeMargin:root.safeMargin
        readonly property real safeBottomMargin:root.safeBottomMargin
        readonly property var themeRoles:root.themeRoles
        readonly property color uiSurface:root.uiSurface
        readonly property color uiContainer:root.uiContainer
        readonly property color uiOutline:root.uiOutline
        readonly property color uiSelected:root.uiSelected
        readonly property color uiFocus:root.uiFocus
        readonly property color uiOnSurface:root.uiOnSurface
        readonly property color uiOnSurfaceVariant:root.uiOnSurfaceVariant
        readonly property color uiPrimary:root.uiPrimary
        readonly property color uiIndicatorTrack:root.uiIndicatorTrack
        readonly property color previewPaper:root.previewPaper
        readonly property int previewContext:root.previewContext
        readonly property int colorRevision:root.colorRevision
        readonly property string activeTool:canvas.tool
        readonly property var tools:canvas.tools.filter(t=>toolPopupHost.supports(t))
        readonly property var documentSlotKeys:root.documentSlotKeys
        function owns(id){return tools.some(t=>t.id===id)}
        function menu(id){return owns(id)?root.menuWithVariants(id):({})}
        function activate(id){if(owns(id))canvas.activate(id)}
        function preferredVariant(tool){return root.preferredVariant(tool)}
        function returnFocus(){if(canvas.enabled)canvas.forceActiveFocus()}
        function applyParameter(id,key,value){return owns(id)&&root.applyParameter(id,key,value)}
        function textSizeParameter(id,key){return id==="phenix.text.edit" && key==="size"}
    function queueParameter(id,key,value){if(owns(id))root.queueParameter(id,key,value)}
        function flushParameter(id,key){root.flushParameter(id,key)}
        function discardParameter(id,key){root.discardParameter(id,key)}
        function openParameter(id,p,anchor){if(owns(id))root.openParameter(id,p,anchor,false)}
        function resolvedBrushColor(values,key){return root.resolvedBrushColor(values,key)}
        function paletteEntries(p){return root.paletteEntries(p)}
        function parameterLabel(p,v){return root.parameterLabel(p,v)}
        function choiceIndex(p,v){return root.choiceIndex(p,v)}
        function hex(v){return root.hex(v)}
        function toolColor(id,revision){return owns(id)?root.toolColor(id,revision):null}
        function sliderValue(p,f){return root.sliderValue(p,f)}
        function sliderFraction(p,v){return root.sliderFraction(p,v)}
        function requestPreview(track){if(owns(track.toolId))root.requestPreview(track)}
    }
    ToolPopupPresenterHost {
        id:toolPopupHost
        objectName:"toolPopupPresenterHost"
        registration:root.frontendPresenters["tool-popup"]||null
        services:toolPopupServices
    }
    FileDialog {
        id: openDialog
        nameFilters: ["Canvas documents (*.canvas)"]
        onAccepted: { canvas.openNotebookFile(selectedFile); canvas.forceActiveFocus() }
        onRejected: canvas.forceActiveFocus()
    }
    property bool framingExport:false
    property string exportNotice:""
    Timer {id:exportNoticeTimer;interval:4400;onTriggered:root.exportNotice=""}
    Connections {
        target:canvas
        function onPageExportFinished(ok,url){
            root.exportNotice=ok?qsTr("%1 saved").arg(exportFile.formatLabel):""
            if(ok)exportNoticeTimer.restart()
        }
        function onNotebookCopyFinished(ok,url){
            root.exportNotice=ok?qsTr("Editable notebook copy saved"):""
            if(ok)exportNoticeTimer.restart()
        }
    }
    FileDialog {
        id:notebookCopyFile
        objectName:"notebookCopyFileDialog"
        fileMode:FileDialog.SaveFile
        title:qsTr("Save editable notebook copy")
        defaultSuffix:"canvas"
        nameFilters:[qsTr("Canvas notebook (*.canvas)")]
        onAccepted:{
            if(canvas.saveNotebookCopy(selectedFile)){
                exportNoticeTimer.stop()
                root.exportNotice=qsTr("Saving notebook copy…")
            }
            canvas.forceActiveFocus()
        }
        onRejected:canvas.forceActiveFocus()
    }
    FileDialog {
        id:exportFile
        objectName:"pageExportFileDialog"
        fileMode:FileDialog.SaveFile
        property string formatKey:"png"
        property string formatLabel:"PNG"
        property var pageIds:[]
        property rect region:Qt.rect(0,0,0,0)
        property bool includePaper:true
        title:qsTr("Save %1").arg(formatLabel)
        defaultSuffix:formatKey==="jpeg"?"jpg":formatKey
        nameFilters:formatKey==="pdf"?[qsTr("PDF document (*.pdf)")]:
            formatKey==="jpeg"?[qsTr("JPEG image (*.jpg *.jpeg)")]:[qsTr("PNG image (*.png)")]
        onAccepted:{
            if(canvas.exportPages(selectedFile,formatKey,pageIds,region,includePaper)){
                exportNoticeTimer.stop()
                root.exportNotice=qsTr("Exporting…")
            }
            canvas.forceActiveFocus()
        }
        onRejected:{sharePanel.open();canvas.forceActiveFocus()}
    }
    Rectangle {
        id:exportFrameOverlay
        anchors.fill:parent
        visible:root.framingExport
        color:"transparent"
        z:50
        focus:visible
        Keys.onEscapePressed:{root.framingExport=false;sharePanel.open()}
        MouseArea {
            id:exportArea
            objectName:"exportFrameArea"
            anchors.fill:parent
            cursorShape:Qt.CrossCursor
            property point start:Qt.point(0,0)
            onPressed:m=>{start=Qt.point(m.x,m.y)}
            onReleased:m=>{
                if(Math.abs(m.x-start.x)<12||Math.abs(m.y-start.y)<12)return
                const a=mapToItem(canvas,start.x,start.y),b=mapToItem(canvas,m.x,m.y)
                sharePanel.frame=canvas.exportPlane(a.x,a.y,b.x,b.y)
                root.framingExport=false
                sharePanel.open()
            }
        }
        Rectangle{
            visible:exportArea.pressed
            x:Math.min(exportArea.start.x,exportArea.mouseX);y:Math.min(exportArea.start.y,exportArea.mouseY)
            width:Math.abs(exportArea.mouseX-exportArea.start.x);height:Math.abs(exportArea.mouseY-exportArea.start.y)
            color:Qt.rgba(root.uiPrimary.r,root.uiPrimary.g,root.uiPrimary.b,.15)
            border.width:2;border.color:root.uiPrimary
        }
        Pane {
            anchors.top:parent.top;anchors.topMargin:Math.max(10,root.safeMargin);anchors.horizontalCenter:parent.horizontalCenter
            contentItem:RowLayout{
                Label{text:qsTr("Drag a rectangle to export")}
                Button{text:qsTr("Cancel");implicitHeight:root.touchTarget;onClicked:{root.framingExport=false;sharePanel.open()}}
            }
        }
    }
    Pane {
        z:40;visible:root.exportNotice!==""||canvas.pageExportBusy
        anchors.bottom:parent.bottom;anchors.bottomMargin:12;anchors.horizontalCenter:parent.horizontalCenter
        contentItem:Label{text:canvas.pageExportBusy?qsTr("Preparing export…"):root.exportNotice}
    }
    FileDialog {
        id: diagnosticSave
        objectName:"diagnosticSaveFileDialog"
        title:"Save diagnostic recording"
        fileMode:FileDialog.SaveFile
        defaultSuffix:"json"
        nameFilters:["Diagnostic recording (*.json)"]
        onAccepted:{canvas.saveDiagnostic(selectedFile);canvas.forceActiveFocus()}
        onRejected:canvas.forceActiveFocus()
    }
    Dialog {
        id:diagnosticConsent
        objectName:"diagnosticConsentDialog"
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
        objectName:"diagnosticDiscardDialog"
        title:"Discard unsaved recording?"
        modal:true;anchors.centerIn:parent
        footer:DialogButtonBox {
            Button {
                text:"Cancel"
                DialogButtonBox.buttonRole:DialogButtonBox.RejectRole
            }
            Button {
                objectName:"confirmDiscardDiagnosticButton"
                text:"Discard recording"
                DialogButtonBox.buttonRole:DialogButtonBox.DestructiveRole
                onClicked:{canvas.discardDiagnostic();diagnosticDiscard.close()}
            }
        }
        onClosed:canvas.forceActiveFocus()
    }
    FileDialog {
        id: mediaDialog
        property var importTool
        readonly property bool pdf: !!importTool?.file_input?.includes("application/pdf")
        objectName:"canvasMediaDialog"
        title: importTool?.label ?? qsTr("Import file")
        nameFilters: pdf ? [qsTr("PDF files (*.pdf)")] : canvas.imageImportFilters()
        onAccepted: {
            if(!importTool)return
            if(pdf)pdfImportPanel.begin(selectedFile,importTool.id)
            else {canvas.importFile(importTool.id,selectedFile);canvas.forceActiveFocus()}
        }
        onRejected: canvas.forceActiveFocus()
    }
    PdfImportPanel {
        id:pdfImportPanel
        services:root
        editor:canvas
    }
    property string importNotice:""
    Timer {id:importNoticeTimer;interval:4400;onTriggered:root.importNotice=""}
    Connections {
        target:canvas
        function onFileImportFinished(ok,name){
            if(ok){
                root.importNotice=qsTr("Imported %1").arg(name)
                importNoticeTimer.restart()
            }
        }
    }
    Pane {
        z:40;visible:canvas.fileImportBusy||root.importNotice.length>0
        anchors.bottom:parent.bottom;anchors.bottomMargin:12;anchors.horizontalCenter:parent.horizontalCenter
        contentItem:Label{text:canvas.fileImportBusy?qsTr("Importing file…"):root.importNotice}
    }
    // Full canvas remains stable; edge-anchored chrome excludes its own input.
    readonly property Item dock:sidebarHost.presenter
    readonly property Item settingsSlot:sidebarHost.inspectorMount||unmountedSidebarContent
    readonly property Item sidebarUtilitySlot:sidebarHost.utilityMount||unmountedSidebarContent
    Item {id:unmountedSidebarContent;visible:false}
    QtObject {
        id:sidebarApi
        readonly property real width:sidebarServices.width
        readonly property real height:sidebarServices.height
        readonly property real dockX:sidebarServices.dockX
        readonly property color uiSurface:sidebarServices.uiSurface
        readonly property color uiOnSurface:sidebarServices.uiOnSurface
        readonly property int touchTarget:sidebarServices.touchTarget
        readonly property string activeTool:sidebarServices.activeTool
        readonly property var tools:sidebarServices.tools
        function dockTools(){return sidebarServices.dockTools()}
        function activateTool(id){sidebarServices.activateTool(id)}
        function toolMenu(id){return sidebarServices.toolMenu(id)}
        function invokeToolAction(id,action){return sidebarServices.invokeToolAction(id,action)}
        function returnFocus(){sidebarServices.returnFocus()}
        // Rich rails can reuse this layout controller without making every
        // alternate presenter depend on the built-in rail's layout state.
        readonly property QtObject adaptive:sidebarServices
    }
    QtObject {
        id:sidebarServices
        readonly property real width:root.width
        readonly property real height:root.contentHeight
        readonly property color uiPrimary:root.uiPrimary
        readonly property color uiFocus:root.uiFocus
        readonly property color uiOnSurfaceVariant:root.uiOnSurfaceVariant
        readonly property color uiOutline:root.uiOutline
        readonly property color uiSurface:root.uiSurface
        readonly property color uiSelected:root.uiSelected
        readonly property color uiOnSurface:root.uiOnSurface
        readonly property color uiContainer:root.uiContainer
        readonly property color uiIndicator:root.uiIndicator
        readonly property color uiIndicatorTrack:root.uiIndicatorTrack
        readonly property color previewPaper:root.previewPaper
        readonly property int previewContext:root.previewContext
        readonly property bool sideDock:root.sideDock
        readonly property real dockX:root.dockX
        readonly property real sidebarExtent:root.sidebarExtent
        readonly property real displayedSidebarExtent:root.displayedSidebarExtent
        readonly property bool sidebarResizing:root.sidebarResizing
        readonly property real sidebarSnapWidth:root.sidebarSnapWidth
        readonly property real sidebarCapacity:root.sidebarCapacity
        readonly property var sidebarLayouts:root.sidebarLayouts
        readonly property var sidebarUtility:root.sidebarUtility
        readonly property int touchTarget:root.touchTarget
        readonly property int compactRailWidth:root.compactRailWidth
        readonly property real familyInset:root.familyInset
        readonly property int familyTileHeight:root.familyTileHeight
        readonly property int familyTileWidth:root.familyTileWidth
        readonly property int familyRailWidth:root.familyRailWidth
        readonly property bool familyVisible:root.familyVisible
        readonly property var familyMembers:root.familyMembers
        readonly property var familyGeometryModes:root.familyGeometryModes
        readonly property string geometryMode:root.geometryMode
        function geometryModeLabel(mode){return root.geometryModeLabel(mode)}
        function selectGeometryMode(mode){root.selectGeometryMode(mode)}
        readonly property bool settingsVisible:root.settingsVisible
        readonly property bool fullSettings:root.fullSettings
        readonly property bool contextualInspector:root.contextualInspector
        readonly property bool inspectorShown:root.inspectorShown
        readonly property real safeMargin:root.safeMargin
        readonly property real safeBottomMargin:root.safeBottomMargin
        readonly property var activeToolDescriptor:root.activeToolDescriptor
        readonly property var activeColor:root.activeColor
        readonly property var activeColorParameter:root.activeColorParameter
        readonly property int colorRevision:root.colorRevision
        readonly property var pendingActions:root.pendingActions
        readonly property var quickMenu:root.quickMenu
        readonly property var quickValues:root.quickValues
        readonly property var quickParameters:root.quickParameters
        readonly property Item contentItem:root.contentItem
        readonly property var glyphs:root.presenterGlyphs
        readonly property string activeTool:canvas.tool
        readonly property var tools:canvas.tools.filter(t=>sidebarHost.supports(t))
        readonly property bool fingerDrawing:canvas.fingerDraw
        readonly property bool notebookOpen:fileMenu.opened&&fileMenu.notebookSection||notebookExplorerPanel.opened
        readonly property bool toolLibraryOpen:toolLibrary.opened
        readonly property bool colorsOpen:colorsPanel.opened||paletteManager.opened||documentPalette.opened
        readonly property bool appSettingsOpen:fileMenu.opened&&!fileMenu.notebookSection
        function activateTool(id){
            const tool=tools.find(t=>t.id===id)
            if(tool)root.activateDockMember(tool)
        }
        function returnFocus(){if(canvas.enabled)canvas.forceActiveFocus()}
        function setFingerDrawing(enabled){canvas.fingerDraw=enabled}
        readonly property bool canUndo:canvas.canUndo
        readonly property bool canRedo:canvas.canRedo
        function undo(){canvas.undo()}
        function redo(){canvas.redo()}
        function toggleNotebook(){fileMenu.openSection("notebook")}
        function toggleNotebookExplorer(){notebookExplorerPanel.showExplorer()}
        function toggleAppSettings(){fileMenu.openSection("settings")}
        function toggleColors(){if(colorsPanel.opened)colorsPanel.close();else colorsPanel.open()}
        function toggleToolLibrary(){
            if(toolLibrary.opened)toolLibrary.close()
            else {if(settings.opened)settings.close();fileMenu.close();root.openLibrary()}
        }
        function toolMenu(id){return tools.some(t=>t.id===id)?root.menuWithVariants(id):({})}
        function invokeToolAction(id,action){
            if(!tools.some(t=>t.id===id)||!action||!action.enabled)return false
            return rowAction.openAction(id,action)
        }
        function measureLabel(text){return settingsMetrics.advanceWidth(text)}
        function beginResize(floor){sidebarNavigation.begin(floor)}
        function previewResize(width){sidebarNavigation.preview(width)}
        function cancelResize(){root.sidebarResizing=false}
        function dockTools(){return root.dockTools()}
        function dockMembers(tool){return root.dockMembers(tool)}
        function familyLabel(tool){return root.familyLabel(tool)}
        function preferredVariant(tool){return root.preferredVariant(tool)}
        function activeFamilyMember(tool) {
            return tool.id===canvas.tool||!!tool.variant &&
                tool.variant.family===root.activeToolDescriptor.variant?.family
        }
        function activateFamily(tool){root.selectDockLeaf(root.preferredVariant(tool))}
        function branchState(key){return root.branchState(key)}
        function dockKey(tool){return root.dockKey(tool)}
        function rememberedMember(tool,branch){return root.rememberedMember(tool,branch)}
        function recalledDockMember(tool,branch){return root.recalledDockMember(tool,branch)}
        function applyParameter(id,key,value){return root.applyParameter(id,key,value)}
        function textSizeParameter(id,key){return id==="phenix.text.edit" && key==="size"}
    function queueParameter(id,key,value){return root.queueParameter(id,key,value)}
        function flushParameter(id,key){return root.flushParameter(id,key)}
        function openParameter(id,p,anchor,fromSettings){return root.openParameter(id,p,anchor,fromSettings)}
        function paletteEntries(p){return root.paletteEntries(p)}
        function choiceIcon(p,value){return root.choiceIcon(p,value)}
        function quickLabel(p,value){return root.quickLabel(p,value)}
        function cycleChoice(p,delta){return root.cycleChoice(p,delta)}
        function hex(value){return root.hex(value)}
        function rgb(value){return root.rgb(value)}
        function isToggle(p){return root.isToggle(p)}
        function sliderFraction(p,value){return root.sliderFraction(p,value)}
        function sliderValue(p,fraction){return root.sliderValue(p,fraction)}
        function sliderStops(p){return root.sliderStops(p)}
        function toolColor(id,revision){return root.toolColor(id,revision)}
        function preferredSettingsWidth(menu){return root.preferredSettingsWidth(menu)}
        function selectDockRoot(tool){return root.selectDockRoot(tool)}
        function selectDockLeaf(tool){return root.selectDockLeaf(tool)}
        function toggleDockSettings(tool,fromRoot,toggle){return root.toggleDockSettings(tool,fromRoot,toggle)}
        function resizeSidebar(width){return root.resizeSidebar(width)}
        function finishSidebarResize(width,dragged){return root.finishSidebarResize(width,dragged)}
        function dockInward(dx){return root.dockInward(dx)}
        function requestPreview(track){return root.requestPreview(track)}
        function closeSidebarUtility(){return root.closeSidebarUtility()}
    }
    readonly property QtObject presenterGlyphs:glyphs
    SidebarPresenterHost {
        id:sidebarHost
        objectName:"sidebarPresenterHost"
        registration:root.frontendPresenters["sidebar"]||null
        services:sidebarApi
        onCapabilityChanged:root.refreshDockModel()
        z:5
    }
    // Center guidance within the unobstructed canvas, not beside the
    // dock. ApplicationWindow headers already reserve content-item space.
    // An in-content horizontal top dock additionally reserves its bottom edge.
    readonly property bool sidebarAtLeft:!!dock&&dock.x+dock.width/2<=contentItem.width/2
    readonly property real guidanceLeft: dock&&dock.visible&&sideDock&&sidebarAtLeft?dock.x+dock.width:0
    readonly property real guidanceRight: dock&&dock.visible&&sideDock&&!sidebarAtLeft?dock.x:contentItem.width
    readonly property real guidanceTop: dock&&dock.visible&&!sideDock&&dock.y<=safeMargin?dock.y+dock.height:0
    // On platforms with an overlaid system bar, extend the tab background
    // to the top edge but keep its controls inside the safe area.
    readonly property real guidanceContentInset: Math.max(0,safeMargin-guidanceTop)
    property var paperSnapPanel: ({})
    function refreshPaperSnapPanel() {
        root.paperSnapPanel=canvas.tool ? canvas.menu(canvas.tool).panel||{} : {}
    }
    Connections {
        target:canvas
        function onToolChanged(){root.refreshPaperSnapPanel()}
        function onToolsChanged(){root.refreshPaperSnapPanel()}
        function onToolSettingsChanged(){root.refreshPaperSnapPanel()}
    }
    readonly property var paperSnapModes: {
        const controls=root.paperSnapPanel.parameters||[]
        const spec=controls.find(parameter=>parameter.key==="snap_to_paper")
        return spec&&spec.kind.choices ? spec.kind.choices : []
    }
    function visibleViewArea() {
        return Qt.rect(root.guidanceLeft,root.safeMargin,
            Math.max(1,root.guidanceRight-root.guidanceLeft),
            Math.max(1,canvas.height-root.safeMargin-root.safeBottomMargin))
    }
    FramePresenterHost {
        id:framePresenters
        anchors.fill:canvas
        z:1
        registrations:root.frontendPresenters
        services:canvas
        chrome:QtObject {
            readonly property color surface:root.uiSurface
            readonly property color text:root.uiOnSurface
            readonly property color secondaryText:root.uiOnSurfaceVariant
            readonly property color accent:root.uiPrimary
            readonly property color accentInk:"#191b22"
            readonly property color accentFill:{
                const hue=root.themeRoles.accent
                // Give a reverse glyph a readable fill even on darker accent palettes.
                for(let step=0;step<10;step++){
                    const fill=Colors.blend(hue,"#ffffff",step/10)
                    if(Colors.contrast(fill,"#191b22")>=5.2)return fill
                }
                return "#ffffff"
            }
            readonly property color container:root.uiContainer
            readonly property color sectionSurface:Colors.blend(root.themeRoles.surface,root.themeRoles.container,0.65)
            readonly property color sectionRow:Colors.blend(root.themeRoles.surface,root.themeRoles.outline,0.22)
            readonly property color selected:root.uiSelected
            readonly property color outline:root.uiOutline
            readonly property int touchTarget:root.touchTarget
            readonly property rect viewArea:root.visibleViewArea()
            readonly property bool allowInteractiveOverlay:!root.sidebarUtility&&!root.sidebarResizing&&
                !toolPopupHost.opened&&!quickPopup.opened&&!contextBubble.opened&&!root.framingExport&&
                !openDialog.visible&&!mediaDialog.visible&&!exportFile.visible&&!newNotebook.opened&&
                !renamePage.opened&&!pageSize.opened&&!advancedColor.opened&&
                !diagnosticConsent.opened&&!diagnosticDiscard.opened
            function requestInsertMenu(at,slot){
                if(!allowInteractiveOverlay||!canvas.enabled) return
                const entries=framePresenters.insertionSections(slot)
                if(entries.length)contextBubble.openAt(entries,at)
            }
            function dismissNotebook(){fileMenu.close()}
            function resourceChoices(){return framePresenters.resourceChoices()}
            function resourceTextType(source){return framePresenters.resourceTextType(source)}
            function resourceFormat(mime){return framePresenters.resourceFormat(mime)?.format ?? null}
            function placeResourceText(mime,source,at){return framePresenters.invokeResourceText(mime,source,at)}
            function releaseClipboard(){framePresenters.releaseClipboardSnapshot()}
            function showPanel(component){framePresenters.panel=component;frameExtensionPanel.open()}
            function hidePanel(){frameExtensionPanel.close()}
            function requestAction(label,initial,confirm,apply){
                return rowAction.openCallback(label,initial,confirm,apply)
            }
            function notice(message){root.exportNotice=message;exportNoticeTimer.restart()}
            function openTool(id){
                const tool=canvas.tools.find(t=>t.id===id)
                if(!tool)return false
                root.openTool(tool,null)
                return true
            }
        }
    }
    DockUtilityPanel {
        id:frameExtensionPanel
        desiredWidth:360
        onClosed:framePresenters.panel=null
        contentItem:Loader {sourceComponent:framePresenters.panel}
    }

    FramesIndexPanel {
        id:framesIndexPanel
        services:root
        editor:canvas
        frames:framePresenters
    }

    Timer{id:pageTurnNoticeTimer;interval:1200}
    Label {
        objectName:"pageTurnNotice"
        visible:pageTurnNoticeTimer.running
        text:pagePicker.positionLabel
        x:(root.guidanceLeft+root.guidanceRight-width)/2
        y:parent.height-root.safeBottomMargin-height-12
        z:6
        padding:8
        leftPadding:14;rightPadding:14
        color:root.uiOnSurface
        background:Rectangle{
            color:root.uiSurface;radius:12;border.color:root.uiOutline
        }
    }
    // Alignment feedback is independent of the finger-anchored radial guide.
    Repeater {
        model:canvas.viewPanGuides
        delegate:Rectangle {
            required property var modelData
            z:5;enabled:false;color:root.uiPrimary;opacity:.8
            x:modelData.vertical?Math.max(0,Math.min(canvas.width-2,modelData.position-1)):0
            y:modelData.vertical?0:Math.max(0,Math.min(canvas.height-2,modelData.position-1))
            width:modelData.vertical?2:canvas.width
            height:modelData.vertical?canvas.height:2
        }
    }
    readonly property bool hasViewportRotation:Math.abs(canvas.viewRotation)>0.000001
    readonly property real viewRotationDegrees:Number(((canvas.viewRotation*180/Math.PI+360)%360).toFixed(2))%360
    readonly property bool hasViewportZoom:Math.abs(canvas.viewScale-1)>0.000001
    function zoomPercent(scale) {
        return qsTr("%1%").arg(Number((scale*100).toFixed(scale<0.1?2:1)))
    }
    // Only the landmark geometry spans the page. The blue contact HUD
    // stays a compact texture and its scale comes from the actual fingers.
    Item {
        id:zoomLandmarksCanvas
        objectName:"viewportZoomLandmarksCanvas"
        readonly property rect area:root.visibleViewArea()
        x:area.x;y:area.y;width:area.width;height:area.height
        z:5.5;clip:true;enabled:false;visible:viewportFeedback.zooming
        readonly property point center:Qt.point(viewportFeedback.pivot.x-x,viewportFeedback.pivot.y-y)
        readonly property real farRadius:Math.hypot(Math.max(Math.abs(center.x),Math.abs(width-center.x)),
                                                   Math.max(Math.abs(center.y),Math.abs(height-center.y)))
        readonly property real nearRadius:Math.hypot(Math.max(0,-center.x,center.x-width),
                                                    Math.max(0,-center.y,center.y-height))
        readonly property real currentZoom:viewportFeedback.currentZoom
        readonly property var stops:canvas.viewZoomGuides
        readonly property real below:{
            for(let i=stops.length-1;i>=0;--i)if(stops[i]<currentZoom*(1-1e-8))return stops[i]
            return 0
        }
        readonly property real above:{
            for(let i=0;i<stops.length;++i)if(stops[i]>currentZoom*(1+1e-8))return stops[i]
            return 0
        }
        function smoothFade(from, to, value) {
            const t=Math.max(0,Math.min(1,(value-from)/(to-from)))
            return t*t*(3-2*t)
        }
        function majorStop(stop) { return [.25,.5,1,2,4,8].includes(stop) }
        function detailOpacity(stop, radius) {
            // Fade by separation on the screen, not by zoom ratio alone.
            // Keep a quiet major scaffold and preserve the adjacent stops.
            const gap=Math.abs(radius-viewportFeedback.activeRadius)
            if(stop===below||stop===above)
                return .76-.44*smoothFade(30,156,gap)
            if(majorStop(stop))
                return .18+.42*(1-smoothFade(34,160,gap))
            const scaleGap=Math.abs(Math.log2(stop/currentZoom))
            return .52*smoothFade(8,21,gap)*(1-smoothFade(38,90,gap))*
                (1-smoothFade(.45,1.05,scaleGap))
        }
        function labelOpacity(stop, radius) {
            const gap=Math.abs(radius-viewportFeedback.activeRadius)
            if(stop===below||stop===above)
                return smoothFade(0.9,6,gap)*(1-smoothFade(68,120,gap))
            if(majorStop(stop))
                return .84*smoothFade(16,28,gap)*(1-smoothFade(60,106,gap))
            return .55*smoothFade(14,24,gap)*(1-smoothFade(32,56,gap))
        }
        function ringOpacity(r) {
            // Clip to the actual viewport, not a circle near the fingers.
            // Suppress sub-pixel strokes and the landmark under the blue ring.
            return Math.max(0,Math.min(1,(r-1)/5,(farRadius+4-r)/8,(r-nearRadius+4)/8,
                (Math.abs(r-viewportFeedback.activeRadius)-0.75)/6))
        }
        Repeater {
            model:canvas.viewZoomGuides
            delegate:Item {
                id:zoomGuide
                required property int index
                required property real modelData
                readonly property real ringRadius:viewportFeedback.zooming?viewportFeedback.ringRadius(modelData):0
                opacity:zoomLandmarksCanvas.ringOpacity(ringRadius)*zoomLandmarksCanvas.detailOpacity(modelData,ringRadius)
                visible:opacity>0
                anchors.fill:parent
                CanvasDialRing {
                    objectName:"viewportZoomGuide-"+zoomGuide.modelData
                    x:zoomLandmarksCanvas.center.x-zoomGuide.ringRadius
                    y:zoomLandmarksCanvas.center.y-zoomGuide.ringRadius
                    width:zoomGuide.visible?2*zoomGuide.ringRadius:0
                    ink:root.uiOnSurfaceVariant;opacity:0.64
                }
                Label {
                    id:guideLabel
                    objectName:"viewportZoomGuideLabel-"+zoomGuide.modelData
                    text:root.zoomPercent(zoomGuide.modelData)
                    padding:1;leftPadding:4;rightPadding:4
                    color:root.uiOnSurfaceVariant;font.pixelSize:11
                    background:Rectangle {radius:5;color:root.uiSurface;opacity:.72}
                    // Alternate between four slots, stable for each landmark.
                    // Solve for the farthest corner of the entire pill to
                    // sit just inside its own ring, even for long labels.
                    readonly property real angle:{
                        const slot=[-2.20,0.94,-0.94,2.20][zoomGuide.index%4]
                        const vertical=slot<0?-Math.PI/2:Math.PI/2
                        const t=Math.max(0,Math.min(1,(zoomGuide.ringRadius-32)/26))
                        return vertical+t*(slot-vertical)
                    }
                    readonly property real dx:Math.cos(angle)
                    readonly property real dy:Math.sin(angle)
                    readonly property real projection:Math.abs(dx)*width/2+Math.abs(dy)*height/2
                    readonly property real labelRadius:Math.max(0,Math.sqrt(Math.max(0,
                        Math.pow(zoomGuide.ringRadius-2,2)-width*width/4-height*height/4+
                        projection*projection))-projection)
                    x:zoomLandmarksCanvas.center.x+dx*labelRadius-width/2
                    y:zoomLandmarksCanvas.center.y+dy*labelRadius-height/2
                    // A clipped or crowded label cannot hide its ring.
                    opacity:zoomLandmarksCanvas.labelOpacity(zoomGuide.modelData,zoomGuide.ringRadius)*
                        Math.max(0,Math.min(1,(Math.abs(dy*labelRadius)
                        -(height+zoomValue.height)/2+2)/5,
                        (x-2)/6,(y-2)/6,(parent.width-x-width-2)/6,
                        (parent.height-y-height-2)/6))
                    visible:opacity>0
                }
            }
        }
    }
    Item {
        id:viewportFeedback
        objectName:"viewportFeedback"
        z:6
        enabled:false // Navigation retains ownership of its contacts.
        readonly property bool zooming:canvas.viewZoomGestureActive
        readonly property bool rotating:canvas.viewRotationGestureActive
        visible:zooming||rotating
        width:2*Math.max(100,activeRadius+24)
        height:width
        readonly property point pivot:canvas.mapToItem(root.contentItem,
            zooming?canvas.viewZoomGestureCenter:canvas.viewRotationGestureCenter)
        readonly property real currentZoom:canvas.viewScale
        readonly property real activeRadius:zooming?canvas.viewGuideRadius:44
        // Blend finger-following and camera-relative motion in log space.
        // Equal zoom still meets the blue ring; higher stops remain outside.
        function ringRadius(ratio) { return activeRadius*Math.sqrt(ratio/currentZoom) }
        x:pivot.x-width/2
        y:pivot.y-height/2
        Item {
            id:zoomRings
            objectName:"viewportZoomRings"
            visible:viewportFeedback.visible
            anchors.centerIn:parent
            width:parent.width;height:parent.height
            Canvas {
                objectName:"viewportContactAxis"
                anchors.fill:parent
                z:1
                readonly property real extension:12
                readonly property bool withContacts:viewportFeedback.zooming
                readonly property real angle:withContacts?canvas.viewGuideAngle:canvas.viewRotation
                readonly property real radius:viewportFeedback.activeRadius
                readonly property real orientation:canvas.viewRotation
                readonly property color ink:root.uiOnSurfaceVariant
                readonly property color accent:root.uiPrimary
                readonly property color keyline:root.uiSurface
                readonly property bool rotationSnap:canvas.viewRotationSnapLatched
                onWithContactsChanged:requestPaint()
                onAngleChanged:requestPaint()
                onRadiusChanged:requestPaint()
                onOrientationChanged:requestPaint()
                onInkChanged:requestPaint()
                onAccentChanged:requestPaint()
                onKeylineChanged:requestPaint()
                onRotationSnapChanged:requestPaint()
                onWidthChanged:requestPaint()
                onHeightChanged:requestPaint()
                onVisibleChanged:if(visible)requestPaint()
                onPaint:{
                    const c=getContext("2d"), x=width/2, y=height/2, r=radius
                    c.clearRect(0,0,width,height)
                    if(r<=0)return
                    c.save();c.translate(x,y)
                    c.strokeStyle=ink.toString()
                    // Use a screen-fixed protractor: 0° points right and
                    // clockwise-positive angles match the camera.
                    const step=r<55?45:15
                    for(let degrees=0;degrees<360;degrees+=step){
                        const cardinal=degrees%90===0
                        const diagonal=!cardinal&&degrees%45===0
                        const a=degrees*Math.PI/180
                        const inner=Math.max(0,r-(cardinal?7:diagonal?5:3))
                        c.beginPath();c.moveTo(Math.cos(a)*inner,Math.sin(a)*inner)
                        c.lineTo(Math.cos(a)*r,Math.sin(a)*r)
                        c.globalAlpha=cardinal?.88:diagonal?.65:.40
                        c.lineWidth=cardinal?1.5:1;c.stroke()
                        if(cardinal&&r>=65){
                            const at=r+13
                            c.fillStyle=ink.toString();c.font="10px sans-serif"
                            c.textAlign="center";c.textBaseline="middle"
                            c.fillText(degrees+"°",Math.cos(a)*at,Math.sin(a)*at)
                        }
                    }
                    // Draw a dotted line on the raw contact axis. A fine
                    // keyline keeps it legible where it crosses dense artwork.
                    c.save();c.rotate(angle);c.lineCap="round"
                    c.setLineDash([1,5]);c.beginPath()
                    c.moveTo(-r-extension,0);c.lineTo(r+extension,0)
                    c.globalAlpha=.78;c.strokeStyle=keyline.toString();c.lineWidth=3.5;c.stroke()
                    c.globalAlpha=.92;c.strokeStyle=ink.toString();c.lineWidth=1.5;c.stroke()
                    c.setLineDash([])
                    if(withContacts&&r>=8) {
                        for(const end of [-r,r]) {
                            c.beginPath();c.arc(end,0,3.8,0,2*Math.PI)
                            c.globalAlpha=.98;c.fillStyle=keyline.toString();c.fill()
                            c.strokeStyle=accent.toString();c.lineWidth=1.5;c.stroke()
                        }
                    }
                    c.restore()
                    // Applied camera orientation is distinct from the raw
                    // input. Highlight only the locked angular stop.
                    c.save();c.rotate(orientation)
                    if(rotationSnap) {
                        c.globalAlpha=.95;c.strokeStyle=accent.toString();c.lineWidth=3
                        c.beginPath();c.arc(0,0,r,-.09,.09);c.stroke()
                    }
                    c.globalAlpha=1;c.strokeStyle=accent.toString();c.lineWidth=rotationSnap?3:2
                    c.beginPath();c.moveTo(Math.max(0,r-10),0);c.lineTo(r+4,0);c.stroke()
                    c.restore()
                    c.restore()
                }
            }
            CanvasDialRing {
                anchors.centerIn:parent
                width:2*viewportFeedback.activeRadius+2
                ink:root.uiSurface;thickness:4;opacity:.70
            }
            CanvasDialRing {
                objectName:"viewportZoomActiveRing"
                anchors.centerIn:parent
                width:2*viewportFeedback.activeRadius
                ink:root.uiPrimary
                thickness:canvas.viewZoomSnapLatched||canvas.viewRotationSnapLatched?3:2
            }
            CanvasDialRing {
                id:zoomSnapCue
                objectName:"viewportZoomSnapCue"
                anchors.centerIn:parent
                property real expansion:0
                width:2*(viewportFeedback.activeRadius+expansion)
                opacity:0;ink:root.uiPrimary
                ParallelAnimation {
                    id:zoomSnapPulse
                    NumberAnimation { target:zoomSnapCue;property:"expansion";from:0;to:6;duration:180;easing.type:Easing.OutCubic }
                    NumberAnimation { target:zoomSnapCue;property:"opacity";from:0.72;to:0;duration:180;easing.type:Easing.OutQuad }
                }
                Connections {
                    target:canvas
                    function onViewZoomGestureChanged() {
                        const latched=viewportFeedback.zooming&&canvas.viewZoomSnapLatched
                        if(latched&&(!zoomSnapCue.wasLatched||zoomSnapCue.lastStop!==canvas.viewScale))
                            zoomSnapPulse.restart()
                        else if(!latched) {
                            zoomSnapPulse.stop()
                            zoomSnapCue.opacity=0
                        }
                        zoomSnapCue.wasLatched=latched
                        zoomSnapCue.lastStop=canvas.viewScale
                    }
                }
                property bool wasLatched:false
                property real lastStop:0
            }
            Label {
                anchors.centerIn:parent
                id:zoomValue
                z:2
                objectName:"viewportZoomCenterValue"
                text:viewportFeedback.zooming?root.zoomPercent(canvas.viewScale):root.viewRotationDegrees+"°"
                color:canvas.viewZoomSnapLatched||canvas.viewRotationSnapLatched?root.uiPrimary:root.uiOnSurface
                font.pixelSize:18;font.bold:true
                padding:3
                style:Text.Outline
                styleColor:Qt.rgba(root.uiSurface.r,root.uiSurface.g,root.uiSurface.b,.72)
            }
        }
    }
    readonly property bool canFinishAdjustment:!!canvas.interaction.accept_adjustment
    readonly property string paperSnapMode: (root.paperSnapPanel.values||{}).snap_to_paper||"off"
    // A provider can publish a non-interactive first-step hint before it
    // has a pending edit. Keep the tool's readiness information alongside it.
    readonly property string interactionHint:canvas.interaction.hint||""
    readonly property bool activeToolWip:!!root.activeToolDescriptor.id && root.activeToolDescriptor.readiness!=="approved"
    readonly property bool hasToolGuidance:!!root.interactionHint||root.canFinishAdjustment||
        !!canvas.interaction.pending||!!canvas.interaction.secondary||root.activeToolWip
    Rectangle {
        id:interactionStrip
        objectName:"interactionStatusStrip"
        z:6
        readonly property bool inUse:root.paperSnapModes.length>1||canvas.diagnosticRecording||root.hasToolGuidance||
            inlineText.editing
        readonly property bool showTip:root.firstDrawing && !inUse && sidebarHost.hasToolLayouts &&
            !!root.activeToolDescriptor.requires_finger_ink && canvas.enabled && !root.sidebarResizing &&
            !root.sidebarUtility && root.sidebarExtent===0 && root.guidanceRight-root.guidanceLeft>=272 && root.safeHeight>=300
        visible:inUse||showTip||canvas.enabled
        width:Math.max(1,Math.min(statusBody.implicitWidth+12,root.guidanceRight-root.guidanceLeft-16))
        height:statusBody.implicitHeight+6
        x:(root.guidanceLeft+root.guidanceRight-width)/2
        y:root.guidanceTop+root.guidanceContentInset
        radius:10;topLeftRadius:root.guidanceContentInset>0?10:0;topRightRadius:topLeftRadius
        color:root.uiSurface;border.color:root.uiOutline
        // The U-shaped tab joins the edge only where there's no safe-area inset.
        Rectangle {visible:root.guidanceContentInset===0;anchors.top:parent.top;anchors.left:parent.left;anchors.right:parent.right;height:1;color:parent.color}
        RowLayout {
            id:statusBody
            CanvasDrawingTips {
                objectName:"firstDrawingTip"
                visible:interactionStrip.showTip
                compact:true
                theme:sidebarServices
                fingerDrawing:canvas.fingerDraw
                onToggleDrawing:{canvas.fingerDraw=!canvas.fingerDraw;canvas.forceActiveFocus()}
                Layout.topMargin:6
                Layout.bottomMargin:6
                Layout.preferredWidth:380
                Layout.minimumWidth:0
                Layout.fillWidth:true
            }
            IconButton {
                objectName:"dismissDrawingTip"
                visible:interactionStrip.showTip
                label:qsTr("Dismiss drawing tip")
                glyph:glyphs.close
                Layout.minimumWidth:root.touchTarget
                onClicked:{root.firstDrawing=false;canvas.forceActiveFocus()}
            }
            ToolButton {
                objectName:"canvasInlineDone"
                visible:inlineText.editing
                text:qsTr("Done")
                font.pixelSize:13;padding:8;implicitHeight:root.touchTarget
                implicitWidth:Math.max(root.touchTarget, implicitContentWidth+leftPadding+rightPadding)
                onClicked:inlineText.finish(false)
            }
            objectName:"interactionStatusRow"
            anchors.left:parent.left;anchors.right:parent.right;anchors.top:parent.top
            anchors.leftMargin:6;anchors.rightMargin:6;anchors.topMargin:3
            spacing:4
            Label {
                visible:canvas.diagnosticRecording
                text:"● REC";color:"#a32020";font.pixelSize:11;font.bold:true
                Accessible.name:"Diagnostic recording active"
                Layout.alignment:Qt.AlignVCenter
            }
            ToolButton {
                objectName:"stopDiagnosticRecording"
                visible:canvas.diagnosticRecording;text:qsTr("Stop");font.pixelSize:13;padding:8;implicitHeight:root.touchTarget;implicitWidth:root.touchTarget
                onClicked:if(canvas.stopDiagnostic())diagnosticSave.open()
            }
            ToolButton {
                objectName:"paperSnapToggle"
                visible:root.paperSnapModes.length>1
                checked:root.paperSnapMode!=="off"
                readonly property var choice: root.paperSnapModes.find(entry=>entry[1]===root.paperSnapMode)
                text:"Paper snap: "+(choice?choice[0]:"Off")
                Accessible.name:text
                Accessible.description:qsTr("Choose what the active tool snaps to. Freehand is unaffected.")
                font.pixelSize:13
                implicitHeight:root.touchTarget
                onClicked:paperSnapMenu.open()
                Menu {
                    id:paperSnapMenu
                    objectName:"paperSnapMenu"
                    x:0;y:parent.height
                    width:180
                    background:Rectangle{
                        radius:12;color:root.uiSurface
                        border.color:root.uiOutline
                    }
                    Instantiator {
                        model:root.paperSnapModes
                        onObjectAdded:(index,item)=>paperSnapMenu.insertItem(index,item)
                        onObjectRemoved:(index,item)=>paperSnapMenu.removeItem(item)
                        delegate:MenuItem {
                            required property var modelData
                            objectName:"paperSnapChoice-"+modelData[1]
                            text:modelData[0];checkable:true;checked:root.paperSnapMode===modelData[1]
                            implicitHeight:root.touchTarget
                            onTriggered:canvas.setParameter(canvas.tool,"snap_to_paper",modelData[1])
                        }
                    }
                }
            }
            Label {
                id:statusText
                visible:root.hasToolGuidance
                objectName:"interactionStatusText"
                Layout.fillWidth:true;Layout.minimumWidth:0
                Layout.alignment:Qt.AlignVCenter
                elide:Text.ElideRight;maximumLineCount:1;font.pixelSize:11
                text:{
                    const readiness=root.activeToolWip
                        ?(ToolLabels.name(root.activeToolDescriptor)||qsTr("Tool"))+" · WIP"
                         +(canvas.tool==="phenix.ink.pencil"?" · "+canvas.graphitePath:"")
                        :""
                    return root.interactionHint&&readiness
                        ?root.interactionHint+"  ·  "+readiness
                        :root.interactionHint||readiness
                }
                color:root.uiOnSurfaceVariant
                ToolTip.visible:statusHover.hovered&&truncated
                ToolTip.text:text
                HoverHandler{id:statusHover}
            }
            ViewStat {
                key:"Zoom"
                locked:!canvas.zoomEnabled
                value:root.zoomPercent(canvas.viewScale)
                changed:root.hasViewportZoom
                lockLabel:locked?qsTr("Unlock canvas zoom"):qsTr("Lock canvas zoom")
                lockHelp:qsTr("Keep the current zoom. Pan and rotation still work.")
                resetLabel:qsTr("Canvas zoom %1. Reset zoom").arg(value)
                onToggleLock:canvas.zoomEnabled=locked
                onReset:canvas.resetViewZoom()
            }
            ViewStat {
                key:"Rotation"
                locked:!canvas.rotationEnabled
                value:root.viewRotationDegrees+"°"
                changed:root.hasViewportRotation
                lockLabel:locked?qsTr("Unlock canvas rotation"):qsTr("Lock canvas rotation")
                lockHelp:qsTr("Keep the current angle. Pan and zoom still work.")
                resetLabel:qsTr("Canvas rotation %1 degrees. Reset rotation").arg(root.viewRotationDegrees)
                onToggleLock:canvas.rotationEnabled=locked
                onReset:canvas.resetViewRotation()
            }
            ToolButton {
                objectName:"interactionStatusBack"
                text:"Back";visible:!!canvas.interaction.pending&&!!canvas.interaction.back
                font.pixelSize:13;padding:8;implicitHeight:root.touchTarget
                implicitWidth:Math.max(root.touchTarget, implicitContentWidth+leftPadding+rightPadding)
                Layout.minimumWidth:implicitWidth
                Layout.alignment:Qt.AlignVCenter
                onClicked:canvas.action(canvas.tool,canvas.interaction.back)
            }
            ToolButton {
                id:statusSecondary
                objectName:"interactionStatusSecondary"
                readonly property var choice:canvas.interaction.secondary
                text:choice?choice.label:""
                visible:!!choice
                font.pixelSize:13;padding:8;implicitHeight:root.touchTarget
                implicitWidth:Math.max(root.touchTarget, implicitContentWidth+leftPadding+rightPadding)
                Layout.minimumWidth:implicitWidth
                Layout.alignment:Qt.AlignVCenter
                function invoke(){
                    if(choice){canvas.action(canvas.tool,choice.input);canvas.forceActiveFocus()}
                }
                onClicked:invoke()
                TapHandler {
                    acceptedDevices:PointerDevice.TouchScreen
                    onTapped:statusSecondary.invoke()
                }
            }
            ToolButton {
                id:statusConfirm
                objectName:"interactionStatusConfirm"
                text:root.canFinishAdjustment?qsTr("Done"):qsTr("Confirm")
                visible:root.canFinishAdjustment||(!!canvas.interaction.pending&&!!canvas.interaction.confirm)
                checked:root.canFinishAdjustment
                font.pixelSize:13;padding:8;implicitHeight:root.touchTarget
                implicitWidth:Math.max(root.touchTarget, implicitContentWidth+leftPadding+rightPadding)
                Layout.minimumWidth:implicitWidth
                Layout.alignment:Qt.AlignVCenter
                function complete(){
                    const command=canvas.interaction.accept_adjustment||canvas.interaction.confirm
                    if(command){canvas.action(canvas.tool,command);canvas.forceActiveFocus()}
                }
                onClicked:complete()
                TapHandler {
                    acceptedDevices:PointerDevice.TouchScreen
                    onTapped:statusConfirm.complete()
                }
            }
            ToolButton {
                objectName:"interactionStatusCancel"
                text:"Cancel";visible:!!canvas.interaction.pending&&!!canvas.interaction.cancel
                font.pixelSize:13;padding:8;implicitHeight:root.touchTarget
                implicitWidth:Math.max(root.touchTarget, implicitContentWidth+leftPadding+rightPadding)
                Layout.minimumWidth:implicitWidth
                Layout.alignment:Qt.AlignVCenter
                onClicked:if(inlineText.editing)inlineText.finish(true);else canvas.action(canvas.tool,canvas.interaction.cancel)
            }
        }
    }
    Label {
        objectName:"canvasErrorStatus"
        width:Math.max(1,Math.min(implicitWidth,root.guidanceRight-root.guidanceLeft-16))
        x:(root.guidanceLeft+root.guidanceRight-width)/2
        y:interactionStrip.visible?interactionStrip.y+interactionStrip.height+8:root.guidanceTop+root.guidanceContentInset
        visible:canvas.error.length>0; text:canvas.error; color:"#a32020";z:6
        wrapMode:Text.WordWrap;horizontalAlignment:Text.AlignHCenter
        padding:8
        background:Rectangle{radius:8;color:"#fff1f0"}
    }
    component SwatchPaletteSelector: CanvasPaletteSelector { services:root }
    component DockUtilityPanel: CanvasDockPanel { services:root }
    component UtilityRow: CanvasUtilityRow { services:root }
    SharePanel {
        id:sharePanel
        services:root
        editor:canvas
        frameOverlay:exportFrameOverlay
        copyDialog:notebookCopyFile
        exportDialog:exportFile
    }
    Dialog {
        id:newNotebook
        objectName:"newNotebookDialog"
        parent:Overlay.overlay;anchors.centerIn:parent
        modal:true;title:qsTr("New notebook")
        standardButtons:Dialog.NoButton
        property string problem:""
        onOpened:{problem="";notebookNameInput.clear();notebookNameInput.forceActiveFocus()}
        ColumnLayout {
            TextField {
                id:notebookNameInput;objectName:"notebookNameInput"
                placeholderText:qsTr("Notebook name");Accessible.name:placeholderText
                maximumLength:80;implicitWidth:Math.min(root.width-72,300);implicitHeight:root.touchTarget
                Layout.fillWidth:true
                onTextEdited:newNotebook.problem=""
                onAccepted:if(createNotebookButton.enabled)createNotebookButton.clicked()
            }
            Label{visible:!!newNotebook.problem;text:newNotebook.problem;Layout.fillWidth:true;wrapMode:Text.WordWrap}
        }
        footer:DialogButtonBox {
            Button{text:qsTr("Cancel");implicitHeight:root.touchTarget;onClicked:newNotebook.close()}
            Button{
                id:createNotebookButton;objectName:"createNotebookButton"
                text:qsTr("Create");highlighted:true;implicitHeight:root.touchTarget
                enabled:!!notebookNameInput.text.trim()
                onClicked:{
                    if(canvas.createNotebook(notebookNameInput.text)){newNotebook.close();notebookExplorerPanel.close();fileMenu.close()}
                    else newNotebook.problem=canvas.error
                }
            }
        }
    }
    component UtilitySection: CanvasUtilitySection { services:root }
    NotebookExplorerPanel {
        id:notebookExplorerPanel
        services:root
        editor:canvas
        newDialog:newNotebook
        fileDialog:openDialog
        notebookMenu:fileMenu
        library:toolLibrary
    }

    DockUtilityPanel {
        id:fileMenu
        objectName:"notebookSidebar"
        property string section:"notebook"
        readonly property bool notebookHome:section==="notebook"&&notebookTabs.currentIndex===0
        readonly property bool notebookTransfer:section==="notebook"&&notebookTabs.currentIndex===1
        readonly property bool notebookResources:section==="notebook"&&notebookTabs.currentIndex===2
        readonly property bool notebookMore:section==="notebookMore"
        readonly property bool appSettings:section==="settings"
        readonly property bool drawingTips:section==="tips"
        readonly property bool diagnostics:section==="diagnostics"
        readonly property bool notebookSection:section==="notebook"||notebookMore
        function openSection(target) {
            if(opened&&section===target){close();return}
            if(settings.opened)settings.close()
            toolLibrary.close()
            paletteManager.close()
            section=target
            if(target==="notebook")notebookTabs.currentIndex=0
            open()
        }
        function showNotebookTab(){
            if(notebookMore)section="notebook"
            if(utilityScroll.contentItem)utilityScroll.contentItem.contentY=0
        }
        onSectionChanged:{
            if(utilityScroll.contentItem)utilityScroll.contentItem.contentY=0
        }
        contentItem:ColumnLayout {
            spacing:8
            RowLayout {
                Layout.fillWidth:true
                IconButton {
                    visible:fileMenu.diagnostics||fileMenu.drawingTips||fileMenu.notebookMore
                    glyph:glyphs.arrowRight
                    rotation:180
                    label:fileMenu.diagnostics||fileMenu.drawingTips?"Back to app settings":"Back to notebook"
                    onClicked:fileMenu.section=fileMenu.diagnostics||fileMenu.drawingTips?"settings":"notebook"
                }
                Label {
                    text:fileMenu.notebookSection ? qsTr("Notebook") : ({
                        settings:qsTr("App settings"),tips:qsTr("Drawing tips"),diagnostics:qsTr("Diagnostics")
                    })[fileMenu.section]
                    font.pixelSize:23;font.weight:Font.Medium;Layout.fillWidth:true
                    Layout.minimumWidth:0;elide:Text.ElideRight
                }
                ToolButton {
                    objectName:"openDrawingTips"
                    visible:fileMenu.appSettings && sidebarHost.hasToolLayouts
                    text:qsTr("Tips")
                    Accessible.name:qsTr("Drawing tips")
                    implicitHeight:root.touchTarget
                    Layout.minimumWidth:root.touchTarget
                    onClicked:fileMenu.section="tips"
                }
                Button {
                    objectName:"openNotebookSidebarButton"
                    visible:fileMenu.notebookSection
                    text:qsTr("Notebooks")
                    implicitHeight:root.touchTarget
                    onClicked:notebookExplorerPanel.showExplorer()
                }
                IconButton{glyph:glyphs.close;label:"Close panel";onClicked:fileMenu.close()}
            }
            TabBar {
                id:notebookTabs
                objectName:"notebookTabs"
                visible:fileMenu.notebookSection
                Layout.fillWidth:true
                onCurrentIndexChanged:fileMenu.showNotebookTab()
                TabButton{objectName:"notebookPagesTab";text:qsTr("Pages");onClicked:fileMenu.showNotebookTab()}
                TabButton{objectName:"notebookTransferTab";text:qsTr("Import/Export");onClicked:fileMenu.showNotebookTab()}
                TabButton{objectName:"notebookResourcesTab";text:qsTr("Resources");onClicked:fileMenu.showNotebookTab()}
            }
            RowLayout {
                visible:fileMenu.notebookHome
                Layout.fillWidth:true
                spacing:0
                IconButton{
                    objectName:"saveNotebookSidebarButton";glyph:glyphs.save;label:qsTr("Save notebook")
                    onClicked:canvas.saveWithInlineEdit()
                }
                IconButton{
                    objectName:"shareNotebookButton";glyph:glyphs.share;label:qsTr("Share / Export")
                    enabled:!canvas.diagnosticRecording
                    onClicked:{fileMenu.close();sharePanel.begin()}
                }
                IconButton {
                    objectName:"openSavedViews"
                    glyph:glyphs.bookmark
                    label:qsTr("Saved views")
                    onClicked:savedViewsPanel.open()
                }
                IconButton{
                    objectName:"openFramesIndex"
                    glyph:"M 4 4 H 20 V 20 H 4 Z M 8 8 H 16 V 16 H 8 Z"
                    label:qsTr("Frames")
                    onClicked:framesIndexPanel.begin()
                }
                Item{Layout.fillWidth:true}
                IconButton{
                    objectName:"moreNotebookActionsButton";glyph:glyphs.more;label:qsTr("More notebook actions")
                    onClicked:fileMenu.section="notebookMore"
                }
            }
            ColumnLayout {
                visible:fileMenu.notebookHome
                Layout.fillWidth:true
                spacing:2
                Label {
                    objectName:"currentNotebookName";text:canvas.notebookName
                    Layout.fillWidth:true;elide:Text.ElideRight;font.pixelSize:18;font.weight:Font.DemiBold
                }
                Label {
                    text:canvas.notebookStatus;color:root.uiOnSurfaceVariant;font.pixelSize:12
                    Layout.fillWidth:true;elide:Text.ElideRight
                }
            }
            PagePicker {
                id:pagePicker
                services:root
                editor:canvas
                renameDialog:renamePage
                sizePanel:pageSize
                statusStrip:interactionStrip
                notebookMenu:fileMenu
            }
            Loader {
                objectName:"notebookResourceLibrary"
                visible:fileMenu.notebookResources
                Layout.fillWidth:true
                Layout.fillHeight:true
                active:fileMenu.opened&&visible
                sourceComponent:framePresenters.notebookResources
            }
            SidebarScrollView {
                id:utilityScroll
                visible:!fileMenu.notebookHome&&!fileMenu.notebookResources
                Layout.fillWidth:true;Layout.fillHeight:true
                clip:true
                contentWidth:availableWidth

                ColumnLayout {
                    width:parent ? fileMenu.availableWidth : 0
                    spacing:2
                    CanvasDrawingTips {
                        objectName:"drawingTips"
                        visible:fileMenu.drawingTips
                        Layout.fillWidth:true
                        Layout.topMargin:8
                        theme:sidebarServices
                        fingerDrawing:canvas.fingerDraw
                        onToggleDrawing:canvas.fingerDraw=!canvas.fingerDraw
                        pageSwipe:canvas.threeFingerPageSwipe
                        toolPopup:!!toolPopupHost.capability
                    }
                    UtilitySection{text:qsTr("IMPORT");visible:fileMenu.notebookTransfer}
                    Repeater {
                        model:canvas.tools.filter(t=>t.file_input && t.file_input.length)
                        delegate:UtilityRow {
                            required property var modelData
                            objectName:modelData.file_input.includes("application/pdf")?"importPdfNotebookButton":""
                            visible:fileMenu.notebookTransfer
                            enabled:!canvas.fileImportBusy&&!canvas.pageExportBusy
                            text:modelData.label + "…"
                            onClicked:{fileMenu.close();root.openTool(modelData,null)}
                        }
                    }
                    UtilitySection{text:qsTr("EXPORT");visible:fileMenu.notebookTransfer}
                    UtilityRow {
                        objectName:"exportFromNotebookTab"
                        visible:fileMenu.notebookTransfer
                        text:qsTr("Share / Export…")
                        enabled:!canvas.diagnosticRecording
                        onClicked:{fileMenu.close();sharePanel.begin()}
                    }
                    Repeater {
                        model:framePresenters.actions
                        delegate:UtilityRow {
                            required property var modelData
                            objectName:modelData.id
                            visible:modelData.notebookTab!=="media"&&fileMenu.notebookMore
                            text:modelData.label
                            enabled:!canvas.diagnosticRecording
                            onClicked:{fileMenu.close();framePresenters.invokeAction(modelData.slot,modelData.id)}
                        }
                    }
                    UtilitySection{text:"APPEARANCE";visible:fileMenu.notebookMore}
                    UtilityRow{objectName:"paperSettingsButton";visible:fileMenu.notebookMore;text:"Canvas paper";disclosure:true;onClicked:{fileMenu.close();paperSettings.begin()}}
                    UtilityRow {
                        objectName:"notebookPalettesButton"
                        visible:fileMenu.notebookMore
                        text:"Palettes · Manage swatches";disclosure:true
                        onClicked:{fileMenu.close();paletteManager.begin(false)}
                    }
                    UtilityRow{objectName:"documentPalettesButton";visible:fileMenu.notebookMore;text:"Document colors · Linked swatches";disclosure:true;Accessible.name:"Document colors";onClicked:{fileMenu.close();documentPalette.begin()}}
                    UtilityRow{text:"Undo";visible:fileMenu.notebookMore&&root.width<400;enabled:canvas.canUndo;onClicked:{fileMenu.close();canvas.undo()}}
                    UtilityRow{text:"Redo";visible:fileMenu.notebookMore&&root.width<400;enabled:canvas.canRedo;onClicked:{fileMenu.close();canvas.redo()}}
                    Label {
                        visible:fileMenu.diagnostics
                        Layout.fillWidth:true;Layout.leftMargin:12;Layout.rightMargin:12
                        text:"Record a reproducible drawing or pen interaction for troubleshooting. The recording stays on this device until you share it."
                        wrapMode:Text.WordWrap;color:root.uiOnSurfaceVariant
                    }
                    UtilityRow {
                        objectName:"diagnosticRecordButton"
                        visible:fileMenu.diagnostics
                        text:canvas.diagnosticRecording?"Stop diagnostic recording":"Record diagnostic"
                        enabled:!canvas.diagnosticAvailable
                        onClicked:{
                            fileMenu.close()
                            if(canvas.diagnosticRecording){if(canvas.stopDiagnostic())diagnosticSave.open()}
                            else diagnosticConsent.open()
                        }
                    }
                    UtilityRow {
                        text:canvas.diagnosticPartial===true?"Save partial diagnostic":"Save pending diagnostic";visible:fileMenu.diagnostics&&canvas.diagnosticAvailable
                        onClicked:{fileMenu.close();diagnosticSave.open()}
                    }
                    UtilityRow {
                        objectName:"discardDiagnosticSidebarButton"
                        text:"Discard pending diagnostic";visible:fileMenu.diagnostics&&canvas.diagnosticAvailable
                        onClicked:{fileMenu.close();diagnosticDiscard.open()}
                    }
                    UtilitySection{text:"INTERACTION";visible:fileMenu.appSettings}
                    UtilityRow{text:root.dockX>0.5?"Move sidebar to left":"Move sidebar to right";visible:fileMenu.appSettings;onClicked:root.changeDockSide()}
                    UtilityRow{objectName:"appInputBindings";text:"Input bindings";visible:fileMenu.appSettings;onClicked:{fileMenu.close();inputSettings.draft=JSON.parse(JSON.stringify(canvas.bindings));inputSettings.open()}}
                    ColumnLayout {
                        visible:fileMenu.appSettings
                        Layout.fillWidth:true
                        Layout.bottomMargin:SettingGap.setting
                        spacing:SettingGap.related
                        Switch {
                            objectName:"quickDrawSetting"
                            text:qsTr("Quick draw");checked:canvas.quickDraw;visible:fileMenu.appSettings
                            enabled:!canvas.diagnosticRecording
                            Accessible.description:quickDrawDescription.text
                            onToggled:canvas.quickDraw=checked
                        }
                        Label {
                            id:quickDrawDescription
                            visible:fileMenu.appSettings
                            Layout.fillWidth:true;Layout.leftMargin:12;Layout.rightMargin:12
                            wrapMode:Text.WordWrap;font.pixelSize:11;color:root.uiOnSurfaceVariant
                            text:qsTr("Skip selection after placing shapes or construction geometry. Required steps and confirmation still apply.")
                        }
                    }
                    Switch {
                        text:"Finger drawing";checked:canvas.fingerDraw;visible:fileMenu.appSettings
                        onToggled:canvas.fingerDraw=checked
                    }
                    Switch {
                        objectName:"threeFingerPageSwipe"
                        text:qsTr("Three-finger page swipe");checked:canvas.threeFingerPageSwipe;visible:fileMenu.appSettings
                        Accessible.description:qsTr("Swipe left or right across the canvas. Turn off if the system reserves this gesture.")
                        onToggled:canvas.threeFingerPageSwipe=checked
                    }
                    Switch {
                        text:"Allow canvas rotation";checked:canvas.rotationEnabled;visible:fileMenu.appSettings
                        onToggled:canvas.rotationEnabled=checked
                    }
                    Switch {
                        text:qsTr("Allow canvas zoom");checked:canvas.zoomEnabled;visible:fileMenu.appSettings
                        onToggled:canvas.zoomEnabled=checked
                    }
                    Switch {
                        objectName:"snapViewportRotation"
                        text:qsTr("Snap near quarter turns");checked:canvas.snapViewRotation;visible:fileMenu.appSettings
                        enabled:canvas.rotationEnabled
                        Accessible.description:qsTr("Magnetically align near 0°, 90°, 180°, or 270° while leaving other angles free.")
                        onToggled:canvas.snapViewRotation=checked
                    }
                    UtilityRow {
                        text:"Reset canvas rotation";visible:fileMenu.appSettings
                        enabled:Math.abs(canvas.viewRotation)>0.000001
                        onClicked:{fileMenu.close();canvas.resetViewRotation()}
                    }
                    Switch {
                        objectName:"snapViewportZoom"
                        text:qsTr("Snap to common zoom levels");checked:canvas.snapViewZoom;visible:fileMenu.appSettings
                        Accessible.description:qsTr("Gently snap near familiar zoom ratios without limiting free zoom.")
                        onToggled:canvas.snapViewZoom=checked
                    }
                    Switch {
                        objectName:"snapViewportPan"
                        text:qsTr("Snap to page alignment");checked:canvas.snapViewPan;visible:fileMenu.appSettings
                        Accessible.description:qsTr("Slowly align a finite page to viewport centre or edges. Infinite pages move freely.")
                        onToggled:canvas.snapViewPan=checked
                    }
                    UtilitySection{text:qsTr("APPEARANCE");visible:fileMenu.appSettings}
                    ComboBox {
                        id:appAppearanceChoice
                        objectName:"appAppearancePalette"
                        visible:fileMenu.appSettings
                        Layout.fillWidth:true
                        Accessible.name:qsTr("App theme palette")
                        textRole:"label";valueRole:"key"
                        model:[{label:qsTr("System · Catppuccin"),key:""}].concat(
                            root.themePalettes.map(p=>({label:p.name,key:p.name})))
                        currentIndex:Math.max(0,root.themePalettes.findIndex(p=>p.name===root.themePaletteName)+1)
                        onActivated:root.selectThemePalette(currentValue)
                    }
                    Label {
                        visible:fileMenu.appSettings
                        Layout.fillWidth:true;wrapMode:Text.WordWrap
                        color:root.uiOnSurfaceVariant
                        text:qsTr("%1 · %2 system mode").arg(root.currentThemeVariant)
                            .arg(root.systemDark?qsTr("dark"):qsTr("light"))
                    }
                    UtilitySection{text:"TROUBLESHOOTING";visible:fileMenu.appSettings}
                    UtilityRow {
                        objectName:"openDiagnosticsSidebarButton"
                        visible:fileMenu.appSettings
                        text:canvas.diagnosticRecording?"Diagnostics · Recording":canvas.diagnosticAvailable?"Diagnostics · Unsaved recording":"Diagnostics"
                        disclosure:true
                        onClicked:fileMenu.section="diagnostics"
                    }
                    Label {
                        Layout.fillWidth:true;visible:fileMenu.diagnostics
                        text:canvas.rendererVersion+" · "+(canvas.gpuTexturesActive?"Accelerated":"Software")
                        font.pixelSize:11;wrapMode:Text.WordWrap;color:root.uiOnSurfaceVariant
                    }
                }
            }
        }
    }
    ToolLibraryPanel {
        id:toolLibrary
        services:root
        editor:canvas
    }
    // A single wheel layout consumes the same plugin parameter descriptors
    // and shared palette as the rest of the UI. Angular sectors are stable
    // throughout an invocation; radial movement changes only the latched key.
    QuickSettingPanel {
        id:quickPopup
        services:root
        editor:canvas
        swatchManager:paletteManager
        pagePalette:documentPalette
        colorDialog:advancedColor
    }
    ColorsPanel {
        id:colorsPanel
        services:root
        editor:canvas
        swatchManager:paletteManager
        pagePalette:documentPalette
    }

    PaletteManagerPanel {
        id:paletteManager
        services:root
        colors:colorsPanel
        quickSetting:quickPopup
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
            spacing:SettingGap.related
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
                Layout.topMargin:SettingGap.setting
                Rectangle{Layout.fillWidth:true;implicitHeight:36;radius:8;color:root.rgb(quickPopup.current);border.color:root.uiOutline}
                ToolGlyph{svg:glyphs.arrowRight}
                Rectangle{Layout.fillWidth:true;implicitHeight:36;radius:8;color:advancedColor.selected;border.color:root.uiOutline}
            }
            SettingField{
                Layout.alignment:Qt.AlignHCenter
                widthSample:"#WWWWWW"
                Layout.minimumWidth:implicitWidth
                maximumLength:7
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
    ContextBubble {
        id:contextBubble
        services:root
        editor:canvas
        paperPanel:paperSettings
        inspector:objectInspector
        frames:framePresenters
    }
    // Instance properties are distinct from persistent insertion settings.
    // The catalog, reference choices, units and locks come from the provider.
    ObjectInspectorPanel {
        id:objectInspector
        services:root
        editor:canvas
    }
    DocumentPalettePanel {
        id:documentPalette
        services:root
        editor:canvas
    }

    PaperPanel {
        id:paperSettings
        services:root
        editor:canvas
    }


    Dialog {
        id:renamePage
        objectName:"renamePageDialog"
        parent:Overlay.overlay;anchors.centerIn:parent
        title:qsTr("Rename page");modal:true
        standardButtons:Dialog.Ok|Dialog.Cancel
        property string pageId:""
        onOpened:{
            pageId=canvas.notebookPages.active
            renameText.text=canvas.pageTitle(pageId)
            renameText.forceActiveFocus();renameText.selectAll()
        }
        onAccepted:canvas.renameNotebookPage(pageId,renameText.text)
        TextField {
            id:renameText;objectName:"pageTitleInput";maximumLength:80
            placeholderText:qsTr("Page name");Accessible.name:placeholderText
            implicitWidth:Math.min(root.width-72,300);implicitHeight:root.touchTarget
            onAccepted:renamePage.accept()
        }
    }
    PageSizePanel {
        id:pageSize
        services:root
        editor:canvas
        notebookMenu:fileMenu
        pages:pagePicker
    }

    SavedViewsPanel {
        id:savedViewsPanel
        services:root
        editor:canvas
        frames:framePresenters
    }

    InputSettingsPanel {
        id:inputSettings
        services:root
        editor:canvas
    }
    Dialog {
        id: rowAction
        objectName:"rowActionDialog"
        property var pending: ({})
        property string targetTool: ""
        property string actionError: ""
        property var callback: null
        function openCallback(label,initial,confirm,apply){
            if(opened)return false
            pending={label,confirm,text:initial===null?null:{key:"name",initial}}
            actionError=""
            callback=apply
            actionText.text=initial||""
            open()
            Qt.callLater(()=>{if(opened&&pending.text){actionText.forceActiveFocus();actionText.selectAll()}})
            return true
        }
        readonly property bool multiline: !!pending.text?.multiline
        readonly property bool readOnly: !!pending.text?.read_only
        function openAction(toolId, action) {
            if (opened || !toolId) return false
            if (action.text || action.confirm) {
                targetTool = toolId
                actionError = ""
                pending = action
                let field = multiline ? actionArea : actionText
                field.text = action.text ? action.text.initial || "" : ""
                open()
                Qt.callLater(function() { if (rowAction.opened && pending.text) field.forceActiveFocus() })
                return true
            }
            return apply(toolId,action)
        }
        function apply(toolId,action) {
            if(!canvas.action(toolId,action.input))return false
            if(settings.opened&&settings.toolId===toolId)settings.menuData=menuWithVariants(toolId)
            return true
        }
        function submit() {
            if(readOnly){close();return}
            let action = Object.assign({}, pending)
            if (pending.text) {
                action.input = Object.assign({}, pending.input)
                action.input[pending.text.key] = multiline ? actionArea.text : actionText.text
            }
            if(callback){
                const result=callback(actionText.text.trim())
                if(!result.ok){actionError=result.error||qsTr("Unable to apply change");return}
                close();return
            }
            const result=canvas.actionResult(targetTool,action.input)
            if(!result.ok){actionError=result.error || qsTr("Unable to apply change");return}
            if(settings.opened&&settings.toolId===targetTool)settings.menuData=menuWithVariants(targetTool)
            close()
        }
        anchors.centerIn: parent
        modal: true
        width: Math.min(parent.width - 36, multiline ? 560 : 380)
        background:Rectangle { color:root.uiSurface; radius:root.panelRadius }
        Overlay.modal:Rectangle { color:Qt.rgba(0,0,0,0.43) }
        title: pending.label || "Confirm"
        contentItem: ColumnLayout {
            spacing:SettingGap.related
            Label { visible: !!rowAction.pending.confirm; text: rowAction.pending.confirm || ""; Layout.fillWidth:true; wrapMode:Text.WordWrap }
            SettingField {
                id: actionText; objectName:"rowActionLineInput"
                visible: !!rowAction.pending.text && !rowAction.multiline
                Layout.fillWidth: true
                onAccepted:rowAction.submit()
            }
            ScrollView {
                visible: rowAction.multiline
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(290, root.height * 0.39)
                contentWidth:availableWidth
                TextArea {
                    id:actionArea; objectName:"rowActionMultilineInput"
                    font.family:"monospace"; wrapMode: TextEdit.Wrap; textFormat:TextEdit.PlainText
                    color:root.uiOnSurface; selectionColor:root.uiPrimary; selectedTextColor:root.uiSurface
                    readOnly:rowAction.readOnly; selectByMouse:true
                    Accessible.name:rowAction.title
                }
            }
            Label { objectName:"rowActionError"; visible:!!rowAction.actionError; text:rowAction.actionError; color:root.uiOnSurface; Layout.fillWidth:true; wrapMode:Text.WordWrap }
        }
        footer: DialogButtonBox {
            Button {
                text:qsTr("Copy")
                visible:rowAction.readOnly
                objectName:"rowActionCopy"
                onClicked:{ actionArea.selectAll(); actionArea.copy() }
            }
            Button { objectName:"rowActionClose"; text: rowAction.readOnly ? qsTr("Close") : qsTr("Cancel"); onClicked: rowAction.close() }
            Button {
                text:rowAction.callback&&rowAction.pending.confirm ? qsTr("Delete") : qsTr("Apply"); visible:!rowAction.readOnly; highlighted:true
                objectName:"rowActionApply"; onClicked:rowAction.submit()
            }
        }
        onClosed: {callback=null;canvas.forceActiveFocus()}
    }
    // Context-only actions may still use a transient host; the dock's
    // quick and full presentations share one permanently anchored slot.
    DockUtilityPanel {
        id:contextSettingsHost
        objectName:"sidebarToolSettingsHost"
        z:30;padding:0
        desiredWidth:settings.panelWidth
        contentItem:Item {}
        onClosed:{
            if(!settings.dockMode){
                settings.opened=false
                canvas.forceActiveFocus()
                Qt.callLater(root.syncToolSettings)
            }
        }
    }
    ToolSettingsPanel {
        id:settings
        services:root
        editor:canvas
        rowDialog:rowAction
        floatingHost:contextSettingsHost
        parent:dockMode?settingsSlot:contextSettingsHost.contentItem
    }
}
