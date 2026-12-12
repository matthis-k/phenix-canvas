.pragma library

const motionTimeout=90

// A column declares its ordered local minimum widths. The path to a
// secondary column reserves the first layout of each preceding column.
function compose(columns) {
    const stops=[{mode:"rail",minimum:0}]
    let offset=0
    for(const variants of columns){
        for(const layout of variants){
            const width=offset+layout.minimum
            if(width>stops[stops.length-1].minimum)
                stops.push({mode:layout.mode,minimum:width})
        }
        if(variants.length)offset+=variants[0].minimum
    }
    return stops
}
function fitting(variants, width) {
    for (let i=variants.length-1;i>=0;--i)
        if (variants[i].minimum<=width)
            return variants[i]
    return variants[0]
}

function adjacent(variants, width, direction, floor, capacity) {
    const index=variants.indexOf(fitting(variants,width))
    const next=variants[index+direction]
    return next && next.minimum>=floor && next.minimum<=capacity ? next : null
}

function caption(layout, variants) {
    switch(layout?.mode) {
    case "rail": return qsTr("Icons only")
    case "family": return qsTr("Tool picker")
    case "quick": return qsTr("Quick settings")
    case "full": return qsTr("Full settings")
    case "utility": return layout.minimum===variants[1]?.minimum && variants.length>2
        ? qsTr("Compact panel") : qsTr("Panel")
    }
    return ""
}

function settled(variants, width, velocity, capacity) {
    const limit=Math.min(width,capacity)
    const current=fitting(variants,limit)
    const index=variants.indexOf(current)
    const next=variants[index+1]
    // A flick is intentional input, not a velocity projection past more
    // than one stop. A pause or inward release only uses the fitting stop.
    return next && next.minimum<=capacity && limit>current.minimum &&
        velocity>=0.35 ? next.minimum : current.minimum
}

function velocity(samples, position, now) {
    const last=samples[samples.length-1]
    if(!last || now-last.time>=motionTimeout)
        return 0
    // Do not dilute a flick with the stationary portion before motion.
    const previous=samples[samples.length-2]
    if(!previous)return 0
    const ref=samples.find(sample=>sample.time>=now-105 && sample!==last)
    if(!ref)return 0
    if((last.x-previous.x)*(position-ref.x)<=0)return 0
    return (position-ref.x)/Math.max(16,now-ref.time)
}
