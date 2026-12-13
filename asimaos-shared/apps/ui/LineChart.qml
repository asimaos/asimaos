pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes

// A small line chart over time (Stable 1.12: the battery's charge and health). points: [{ t (seconds
// since 1970), v }] in time order, drawn between `from` and `to`; the value axis on the left, the
// first and last time below.
Item {
    id: chart
    property var points: []
    property real from: 0
    property real to: 100
    property color color: Theme.accent
    property string suffix: " %"
    property bool dates: true        // the times below as dates; else as times of day

    implicitHeight: 150
    Accessible.role: Accessible.Chart

    readonly property real tFirst: points.length > 0 ? points[0].t : 0
    readonly property real tLast: points.length > 0 ? points[points.length - 1].t : 0

    function px(p: var): real {
        return (p.t - tFirst) / Math.max(1, tLast - tFirst) * plot.width
    }
    function py(p: var): real {
        return plot.height - (Math.min(to, Math.max(from, p.v)) - from) / Math.max(0.001, to - from) * plot.height
    }
    function line(): var {
        return points.map(p => Qt.point(px(p), py(p)))
    }
    function label(t: real): string {
        const d = new Date(t * 1000)
        return dates ? d.toLocaleDateString(Qt.locale(), Locale.ShortFormat) : d.toLocaleTimeString(Qt.locale(), Locale.ShortFormat)
    }

    Item {
        id: plot
        x: 46
        y: 8
        width: chart.width - x
        height: Math.max(1, chart.height - y - 24)

        // The value axis: top, middle and bottom.
        Repeater {
            model: 3
            delegate: Item {
                id: grid
                required property int index
                y: index * plot.height / 2
                width: plot.width
                Rectangle { width: parent.width; height: 1; color: Theme.border }
                UiText {
                    x: -width - 8
                    y: -height / 2
                    text: Math.round(chart.to - grid.index * (chart.to - chart.from) / 2) + chart.suffix
                    variant: "caption"
                    tone: "subtle"
                }
            }
        }

        Shape {
            anchors.fill: parent
            visible: chart.points.length > 1
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: "transparent"
                fillColor: Qt.rgba(chart.color.r, chart.color.g, chart.color.b, Theme.dark ? 0.18 : 0.12)
                PathPolyline {
                    path: chart.points.length > 1 ? chart.line().concat([Qt.point(plot.width, plot.height), Qt.point(0, plot.height)]) : []
                }
            }
            ShapePath {
                strokeColor: chart.color
                strokeWidth: 2
                fillColor: "transparent"
                joinStyle: ShapePath.RoundJoin
                capStyle: ShapePath.RoundCap
                PathPolyline { path: chart.points.length > 1 ? chart.line() : [] }
            }
        }
    }

    UiText {
        x: plot.x
        anchors.bottom: parent.bottom
        text: chart.points.length > 0 ? chart.label(chart.tFirst) : ""
        variant: "caption"
        tone: "muted"
    }
    UiText {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        text: chart.points.length > 0 ? chart.label(chart.tLast) : ""
        variant: "caption"
        tone: "muted"
    }
}
