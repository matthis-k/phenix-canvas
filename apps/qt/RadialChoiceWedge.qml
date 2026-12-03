import QtQuick

// A finite, mutually exclusive setting in one wedge. The group owns hit
// testing, pointer capture and state; a supplied delegate is presentation only.
Item {
    id: wedge
    required property real origin
    required property real scaleFactor
    required property var sector
    required property string title
    required property var options // array of { label, icon }
    required property int selectedIndex
    required property color accent
    required property var fitBox
    property Component optionContent
    signal chosen(int index)

    readonly property real bandInner:sector.inner+(sector.outer-sector.inner)*.44
    readonly property real bandOuter:sector.outer-8
    readonly property real angleInset:3
    readonly property real bandStart:sector.start+angleInset
    readonly property real bandEnd:sector.end-angleInset
    readonly property real step:(bandEnd-bandStart)/Math.max(1,options.length)
    readonly property var segments:options.map((option,i)=>{
        const start=bandStart+i*step,end=start+step
        const hasContent=option.icon&&optionContent
        const box=fitBox(start,end,hasContent?16:9,bandInner,bandOuter)
        return {option,index:i,start,end,box,hasContent}
    })
    property int candidate:-1

    function actionAt(px,py) {
        const x=px/scaleFactor-origin,y=py/scaleFactor-origin
        const radius=Math.hypot(x,y)
        if(!options.length||radius<bandInner||radius>bandOuter)return -1
        const deg=(Math.atan2(y,x)*180/Math.PI+450)%360
        const local=(deg-bandStart+360)%360
        if(local>=bandEnd-bandStart)return -1
        return Math.min(options.length-1,Math.floor(local/step))
    }
    onSegmentsChanged:surface.requestPaint()
    onSelectedIndexChanged:surface.requestPaint()
    onCandidateChanged:surface.requestPaint()
    onAccentChanged:surface.requestPaint()

    Canvas {
        id:surface
        anchors.fill:parent
        renderTarget:Canvas.Image
        antialiasing:true
        onWidthChanged:requestPaint()
        onHeightChanged:requestPaint()
        onVisibleChanged:if(visible)requestPaint()
        onPaint:{
            const ctx=getContext("2d");ctx.reset()
            ctx.clearRect(0,0,width,height)
            ctx.scale(wedge.scaleFactor,wedge.scaleFactor)
            const c=wedge.origin,rad=a=>(a-90)*Math.PI/180
            function arc(a,b,ri,ro,fill,outline){
                if(b<=a||ro<=ri)return
                ctx.beginPath();ctx.arc(c,c,ro,rad(a),rad(b),false)
                ctx.arc(c,c,ri,rad(b),rad(a),true)
                ctx.closePath();ctx.fillStyle=fill;ctx.fill()
                if(outline){ctx.strokeStyle=outline;ctx.lineWidth=1;ctx.stroke()}
            }
            function text(s,box,offset){
                if(box.halfWidth<3)return
                let str=String(s),tail=""
                const max=2*box.halfWidth-2
                while(str.length&&ctx.measureText(str+tail).width>max){str=str.slice(0,-1);tail="…"}
                if(str.length)ctx.fillText(str+tail,box.x,box.y+offset)
            }
            const entry=wedge.sector
            arc(entry.start+1,entry.end-1,entry.inner,entry.outer,"#37414d")
            arc(wedge.bandStart,wedge.bandEnd,wedge.bandInner,wedge.bandOuter,"#29323d","#718094")
            ctx.fillStyle="white";ctx.font="10px sans-serif"
            ctx.textAlign="center";ctx.textBaseline="middle"
            const titleBox=wedge.fitBox(entry.start,entry.end,12,entry.inner,wedge.bandInner)
            const words=wedge.title.split(" ")
            let lines=[wedge.title]
            if(ctx.measureText(wedge.title).width>titleBox.halfWidth*2-2&&words.length>1){
                const split=Math.ceil(words.length/2)
                lines=[words.slice(0,split).join(" "),words.slice(split).join(" ")]
            }
            for(let i=0;i<lines.length;i++)text(lines[i],titleBox,(i-(lines.length-1)/2)*11)

            for(const segment of wedge.segments){
                const active=segment.index===wedge.selectedIndex
                const hot=segment.index===wedge.candidate
                arc(segment.start+.65,segment.end-.65,wedge.bandInner+1,wedge.bandOuter-1,
                    active?wedge.accent.toString():hot?"#526576":"#29323d",
                    active?"white":hot?"#b9d1e8":null)
                if(!active&&!hot&&segment.index>0)
                    arc(segment.start-.35,segment.start+.35,wedge.bandInner+2,wedge.bandOuter-2,"#718094")
                ctx.fillStyle="white"
                text(segment.option.label,segment.box,segment.hasContent?10:0)
            }
        }
    }

    Repeater {
        model:wedge.segments
        delegate:Loader {
            id:slot
            required property var modelData
            active:!!modelData.hasContent&&modelData.box.halfWidth>=9
            sourceComponent:wedge.optionContent
            readonly property var presentation:modelData.option.icon
            readonly property string optionLabel:modelData.option.label
            readonly property int indexInWedge:modelData.index
            width:20*wedge.scaleFactor;height:width
            x:modelData.box.x*wedge.scaleFactor-width/2
            y:(modelData.box.y-6)*wedge.scaleFactor-height/2
        }
    }
    MouseArea {
        anchors.fill:parent
        preventStealing:true
        onPressed:mouse=>{
            const index=wedge.actionAt(mouse.x,mouse.y)
            mouse.accepted=index>=0
            wedge.candidate=index
        }
        onPositionChanged:mouse=>{
            if(pressed)wedge.candidate=wedge.actionAt(mouse.x,mouse.y)
        }
        onReleased:mouse=>{
            const index=wedge.actionAt(mouse.x,mouse.y)
            wedge.candidate=-1
            if(index>=0&&index!==wedge.selectedIndex)wedge.chosen(index)
        }
        onCanceled:wedge.candidate=-1
    }
}
