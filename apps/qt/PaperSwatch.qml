import QtQuick

// A small piece of paper with its pattern.
Canvas {
    id:swatch
    property color paper:"white"
    property color mark:"gray"
    property color frame:mark
    property int pattern:0
    // Distance of the lines in the swatch, not on the page.
    property real pitch:7
    // An endless page has no edge of its own.
    property bool open:false
    onPaperChanged:requestPaint()
    onMarkChanged:requestPaint()
    onFrameChanged:requestPaint()
    onPatternChanged:requestPaint()
    onPitchChanged:requestPaint()
    onPaint:{
        const c=getContext("2d"),step=Math.max(3,pitch)
        c.clearRect(0,0,width,height)
        c.fillStyle=paper
        c.fillRect(1,1,width-2,height-2)
        c.save()
        c.beginPath();c.rect(2,2,width-4,height-4);c.clip()
        c.strokeStyle=mark;c.fillStyle=mark
        if(pattern===4){
            for(let y=step;y<height;y+=step)for(let x=step;x<width;x+=step)c.fillRect(x-.75,y-.75,1.5,1.5)
        }else if(pattern===3){
            // Rows of hexagons, every second one shifted by one and a half sides.
            const side=step/1.5,rise=side*Math.sqrt(3)/2
            c.beginPath()
            for(let row=0;row*rise<height+rise;++row)for(let x=(row%2)*side*1.5-side;x<width+side;x+=side*3){
                const y=row*rise
                c.moveTo(x,y);c.lineTo(x+side/2,y-rise);c.lineTo(x+side*1.5,y-rise);c.lineTo(x+side*2,y)
                c.lineTo(x+side*3,y)
            }
            c.stroke()
        }else if(pattern>0){
            c.beginPath()
            for(let y=step;y<height;y+=step){c.moveTo(0,y);c.lineTo(width,y)}
            if(pattern===2)for(let x=step;x<width;x+=step){c.moveTo(x,0);c.lineTo(x,height)}
            c.stroke()
        }
        c.restore()
        c.strokeStyle=frame
        if(open)c.setLineDash([3,3])
        c.strokeRect(1,1,width-2,height-2)
    }
}
