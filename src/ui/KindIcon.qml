import QtQuick
import QtQuick.Shapes
import Lvxtn

// 一覧に付ける種類の印
Shape {
    id: icon

    property string kind: ""
    property color ink: Theme.sub

    readonly property var paths: ({
        folder: "M3 7V5h6l2 2h10v12H3z",
        book: "M6 20a2 2 0 0 1 0-4h13V4H6a2 2 0 0 0-2 2v12M6 20h13v-4",
        image: "M4 5h16v14H4zM4 16l5-5 4 4 2-2 5 5",
        video: "M4 5h16v14H4zM10 9l5 3-5 3z",
        disc: "M3 12a9 9 0 1 0 18 0a9 9 0 1 0-18 0M10 12a2 2 0 1 0 4 0a2 2 0 1 0-4 0",
        audio: "M9 17V6l10-2v11M9 17a2.5 2.5 0 1 1-5 0a2.5 2.5 0 1 1 5 0M19 15a2.5 2.5 0 1 1-5 0a2.5 2.5 0 1 1 5 0",
        playlist: "M4 6h16M4 12h16M4 18h9"
    })

    width: 24
    height: 24
    preferredRendererType: Shape.CurveRenderer

    ShapePath {
        strokeColor: icon.ink
        strokeWidth: 1.6
        fillColor: "transparent"
        capStyle: ShapePath.RoundCap
        joinStyle: ShapePath.RoundJoin
        PathSvg { path: icon.paths[icon.kind] ?? "" }
    }
}
