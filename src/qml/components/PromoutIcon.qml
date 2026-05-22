import QtQuick

Item {
    id: root

    property string name: "prompt"
    property color color: "#0c0d10"
    property real strokeWidth: 1.8

    implicitWidth: 16
    implicitHeight: 16

    Canvas {
        id: canvas
        anchors.fill: parent
        antialiasing: true

        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)

            const w = width
            const h = height
            const s = Math.min(w, h)
            const ox = (w - s) / 2
            const oy = (h - s) / 2

            function x(v) { return ox + v * s }
            function y(v) { return oy + v * s }

            ctx.lineWidth = root.strokeWidth
            ctx.lineCap = "round"
            ctx.lineJoin = "round"
            ctx.strokeStyle = root.color
            ctx.fillStyle = root.color

            function strokeRoundedRect(x0, y0, ww, hh, rr) {
                ctx.beginPath()
                ctx.moveTo(x0 + rr, y0)
                ctx.lineTo(x0 + ww - rr, y0)
                ctx.quadraticCurveTo(x0 + ww, y0, x0 + ww, y0 + rr)
                ctx.lineTo(x0 + ww, y0 + hh - rr)
                ctx.quadraticCurveTo(x0 + ww, y0 + hh, x0 + ww - rr, y0 + hh)
                ctx.lineTo(x0 + rr, y0 + hh)
                ctx.quadraticCurveTo(x0, y0 + hh, x0, y0 + hh - rr)
                ctx.lineTo(x0, y0 + rr)
                ctx.quadraticCurveTo(x0, y0, x0 + rr, y0)
                ctx.stroke()
            }

            function line(x1, y1, x2, y2) {
                ctx.beginPath()
                ctx.moveTo(x1, y1)
                ctx.lineTo(x2, y2)
                ctx.stroke()
            }

            function circle(cx, cy, r, fill) {
                ctx.beginPath()
                ctx.arc(cx, cy, r, 0, Math.PI * 2)
                fill ? ctx.fill() : ctx.stroke()
            }

            switch (root.name) {
            case "navigator":
                strokeRoundedRect(x(0.12), y(0.13), s * 0.76, s * 0.74, s * 0.09)
                line(x(0.32), y(0.30), x(0.74), y(0.30))
                line(x(0.32), y(0.50), x(0.74), y(0.50))
                line(x(0.32), y(0.70), x(0.62), y(0.70))
                circle(x(0.23), y(0.30), s * 0.025, true)
                circle(x(0.23), y(0.50), s * 0.025, true)
                circle(x(0.23), y(0.70), s * 0.025, true)
                break
            case "prompt":
                ctx.beginPath()
                ctx.moveTo(x(0.22), y(0.12))
                ctx.lineTo(x(0.62), y(0.12))
                ctx.lineTo(x(0.78), y(0.28))
                ctx.lineTo(x(0.78), y(0.86))
                ctx.lineTo(x(0.22), y(0.86))
                ctx.closePath()
                ctx.stroke()
                line(x(0.62), y(0.12), x(0.62), y(0.30))
                line(x(0.62), y(0.30), x(0.78), y(0.30))
                line(x(0.34), y(0.45), x(0.66), y(0.45))
                line(x(0.34), y(0.60), x(0.66), y(0.60))
                line(x(0.34), y(0.75), x(0.55), y(0.75))
                break
            case "overview":
                circle(x(0.24), y(0.30), s * 0.08, false)
                circle(x(0.72), y(0.28), s * 0.08, false)
                circle(x(0.42), y(0.72), s * 0.08, false)
                line(x(0.32), y(0.31), x(0.64), y(0.29))
                line(x(0.28), y(0.38), x(0.39), y(0.64))
                line(x(0.68), y(0.36), x(0.47), y(0.66))
                break
            case "inspector":
                circle(x(0.50), y(0.50), s * 0.36, false)
                circle(x(0.50), y(0.34), s * 0.025, true)
                line(x(0.50), y(0.47), x(0.50), y(0.69))
                break
            case "stats":
                line(x(0.18), y(0.82), x(0.84), y(0.82))
                line(x(0.28), y(0.72), x(0.28), y(0.50))
                line(x(0.50), y(0.72), x(0.50), y(0.28))
                line(x(0.72), y(0.72), x(0.72), y(0.40))
                break
            case "link":
                strokeRoundedRect(x(0.15), y(0.35), s * 0.34, s * 0.24, s * 0.10)
                strokeRoundedRect(x(0.51), y(0.41), s * 0.34, s * 0.24, s * 0.10)
                line(x(0.42), y(0.48), x(0.58), y(0.52))
                break
            case "preview":
                ctx.beginPath()
                ctx.moveTo(x(0.12), y(0.50))
                ctx.quadraticCurveTo(x(0.50), y(0.18), x(0.88), y(0.50))
                ctx.quadraticCurveTo(x(0.50), y(0.82), x(0.12), y(0.50))
                ctx.stroke()
                circle(x(0.50), y(0.50), s * 0.095, false)
                break
            case "path":
                circle(x(0.24), y(0.25), s * 0.055, false)
                circle(x(0.76), y(0.75), s * 0.055, false)
                ctx.beginPath()
                ctx.moveTo(x(0.30), y(0.28))
                ctx.bezierCurveTo(x(0.70), y(0.25), x(0.30), y(0.75), x(0.70), y(0.72))
                ctx.stroke()
                break
            case "history":
                circle(x(0.50), y(0.50), s * 0.34, false)
                line(x(0.50), y(0.50), x(0.50), y(0.30))
                line(x(0.50), y(0.50), x(0.64), y(0.60))
                ctx.beginPath()
                ctx.moveTo(x(0.25), y(0.28))
                ctx.lineTo(x(0.25), y(0.12))
                ctx.lineTo(x(0.40), y(0.20))
                ctx.stroke()
                break
            case "import":
                line(x(0.50), y(0.16), x(0.50), y(0.58))
                line(x(0.34), y(0.42), x(0.50), y(0.58))
                line(x(0.66), y(0.42), x(0.50), y(0.58))
                strokeRoundedRect(x(0.22), y(0.64), s * 0.56, s * 0.20, s * 0.05)
                break
            case "export":
                line(x(0.50), y(0.58), x(0.50), y(0.16))
                line(x(0.34), y(0.32), x(0.50), y(0.16))
                line(x(0.66), y(0.32), x(0.50), y(0.16))
                strokeRoundedRect(x(0.22), y(0.64), s * 0.56, s * 0.20, s * 0.05)
                break
            case "copy":
                strokeRoundedRect(x(0.22), y(0.28), s * 0.42, s * 0.48, s * 0.05)
                strokeRoundedRect(x(0.36), y(0.18), s * 0.42, s * 0.48, s * 0.05)
                break
            case "branch":
                circle(x(0.25), y(0.50), s * 0.06, false)
                circle(x(0.72), y(0.28), s * 0.06, false)
                circle(x(0.72), y(0.72), s * 0.06, false)
                line(x(0.31), y(0.50), x(0.57), y(0.50))
                line(x(0.57), y(0.50), x(0.68), y(0.32))
                line(x(0.57), y(0.50), x(0.68), y(0.68))
                break
            case "align":
                line(x(0.22), y(0.26), x(0.78), y(0.26))
                line(x(0.22), y(0.50), x(0.64), y(0.50))
                line(x(0.22), y(0.74), x(0.78), y(0.74))
                circle(x(0.22), y(0.26), s * 0.035, true)
                circle(x(0.22), y(0.50), s * 0.035, true)
                circle(x(0.22), y(0.74), s * 0.035, true)
                break
            case "plus":
                line(x(0.50), y(0.22), x(0.50), y(0.78))
                line(x(0.22), y(0.50), x(0.78), y(0.50))
                break
            case "search":
                circle(x(0.44), y(0.44), s * 0.22, false)
                line(x(0.60), y(0.60), x(0.82), y(0.82))
                break
            case "command":
                strokeRoundedRect(x(0.16), y(0.22), s * 0.68, s * 0.56, s * 0.08)
                line(x(0.30), y(0.40), x(0.46), y(0.50))
                line(x(0.30), y(0.60), x(0.46), y(0.50))
                line(x(0.56), y(0.62), x(0.72), y(0.62))
                break
            case "theme-system":
                circle(x(0.50), y(0.50), s * 0.32, false)
                line(x(0.50), y(0.10), x(0.50), y(0.22))
                line(x(0.50), y(0.78), x(0.50), y(0.90))
                line(x(0.10), y(0.50), x(0.22), y(0.50))
                line(x(0.78), y(0.50), x(0.90), y(0.50))
                line(x(0.22), y(0.22), x(0.30), y(0.30))
                line(x(0.70), y(0.70), x(0.78), y(0.78))
                line(x(0.22), y(0.78), x(0.30), y(0.70))
                line(x(0.70), y(0.30), x(0.78), y(0.22))
                break
            case "theme-light":
                circle(x(0.50), y(0.50), s * 0.24, false)
                line(x(0.50), y(0.10), x(0.50), y(0.22))
                line(x(0.50), y(0.78), x(0.50), y(0.90))
                line(x(0.10), y(0.50), x(0.22), y(0.50))
                line(x(0.78), y(0.50), x(0.90), y(0.50))
                line(x(0.22), y(0.22), x(0.30), y(0.30))
                line(x(0.70), y(0.70), x(0.78), y(0.78))
                line(x(0.22), y(0.78), x(0.30), y(0.70))
                line(x(0.70), y(0.30), x(0.78), y(0.22))
                break
            case "theme-dark":
                ctx.beginPath()
                ctx.arc(x(0.48), y(0.50), s * 0.28, -Math.PI * 0.62, Math.PI * 0.62, false)
                ctx.stroke()
                ctx.beginPath()
                ctx.arc(x(0.58), y(0.44), s * 0.22, -Math.PI * 0.62, Math.PI * 0.62, true)
                ctx.stroke()
                break
            case "move":
                line(x(0.50), y(0.16), x(0.50), y(0.84))
                line(x(0.16), y(0.50), x(0.84), y(0.50))
                line(x(0.50), y(0.16), x(0.40), y(0.28))
                line(x(0.50), y(0.16), x(0.60), y(0.28))
                line(x(0.50), y(0.84), x(0.40), y(0.72))
                line(x(0.50), y(0.84), x(0.60), y(0.72))
                line(x(0.16), y(0.50), x(0.28), y(0.40))
                line(x(0.16), y(0.50), x(0.28), y(0.60))
                line(x(0.84), y(0.50), x(0.72), y(0.40))
                line(x(0.84), y(0.50), x(0.72), y(0.60))
                break
            default:
                circle(x(0.50), y(0.50), s * 0.30, false)
                break
            }
        }
    }

    onNameChanged: canvas.requestPaint()
    onColorChanged: canvas.requestPaint()
    onWidthChanged: canvas.requestPaint()
    onHeightChanged: canvas.requestPaint()
    onStrokeWidthChanged: canvas.requestPaint()
    Component.onCompleted: canvas.requestPaint()
}
