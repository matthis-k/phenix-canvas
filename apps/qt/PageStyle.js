.pragma library

// Names and measures of pages, shared by the page list and its menus.
const patterns = ["Plain", "Ruled", "Grid", "Hexagons", "Dots"]
const unitsPerMillimetre = 96 / 25.4
const closest = 8, widest = 512
const iso = [[841, 1189], [594, 841], [420, 594], [297, 420], [210, 297],
    [148, 210], [105, 148], [74, 105], [52, 74], [37, 52], [26, 37]]

const sizes = [
    {label: "Infinite", options: {size: "infinite"}},
    {label: "A3", number: 3}, {label: "A4", number: 4}, {label: "A5", number: 5}, {label: "A6", number: 6},
    {label: "Letter", mm: [215.9, 279.4]}
]

function bounded(page) { return !!page && page.width_mm > 0 && page.height_mm > 0 }
function landscape(page) { return bounded(page) && page.width_mm > page.height_mm }

function sizeName(page) {
    if (!bounded(page)) return "Infinite"
    const w = Math.min(page.width_mm, page.height_mm), h = Math.max(page.width_mm, page.height_mm)
    const number = iso.findIndex(pair => pair[0] === w && pair[1] === h)
    if (number >= 0) return "A" + number
    if (w === 215.9 && h === 279.4) return "Letter"
    return page.width_mm + " × " + page.height_mm + " mm"
}

function sheetLabel(page) {
    if (!bounded(page)) return "Infinite canvas"
    return sizeName(page) + (/^[AL]/.test(sizeName(page)) ? (landscape(page) ? " landscape" : " portrait") : "")
}

function sizeOptions(size, wide) {
    if (size.options) return size.options
    if (size.number !== undefined) return {size: "iso", number: size.number, landscape: wide}
    return turned(size.mm, wide)
}

function turned(mm, wide) {
    const short = Math.min(mm[0], mm[1]), long = Math.max(mm[0], mm[1])
    return {size: "custom", width_mm: wide ? long : short, height_mm: wide ? short : long}
}

// The distance of lines on a slider: equal steps are equal ratios, in half
// millimetres. Wider spacing than fits paper is left to the exact fields.
const slider = [2.5, 34]
function scaleFraction(spacing) {
    const mm = Math.max(slider[0], Math.min(slider[1], spacing / unitsPerMillimetre))
    return Math.log(mm / slider[0]) / Math.log(slider[1] / slider[0])
}
function scaleSpacing(fraction) {
    const mm = slider[0] * Math.pow(slider[1] / slider[0], Math.max(0, Math.min(1, fraction)))
    return Math.round(mm * 2) / 2 * unitsPerMillimetre
}
function millimetres(spacing) {
    const mm = spacing / unitsPerMillimetre
    return (mm < 10 ? mm.toFixed(1) : Math.round(mm)) + " mm"
}

// Both distances of a grid grow together and keep their ratio.
function scaled(style, spacing) {
    const main = style.pattern === 1 ? style.y : style.x, ratio = spacing / main
    const fit = value => Math.max(closest, Math.min(widest, value))
    return Object.assign({}, style, {x: fit(style.x * ratio), y: fit(style.y * ratio)})
}
