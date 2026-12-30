import QtQuick

Canvas {
    id: icon
    property string name: "photo"
    property color color: "#6e6e73"
    property real strokeWidth: 1.8
    width: 20
    height: 20

    onColorChanged: requestPaint()
    onNameChanged: requestPaint()
    onWidthChanged: requestPaint()

    onPaint: {
        var ctx = getContext("2d");
        ctx.reset();
        function rr(x, y, w, h, r) {
            if (ctx.roundRect) ctx.roundRect(x, y, w, h, r); else ctx.rect(x, y, w, h);
        }
        var s = width / 24.0;
        ctx.save();
        ctx.scale(s, s);
        ctx.strokeStyle = color;
        ctx.fillStyle = color;
        ctx.lineWidth = strokeWidth;
        ctx.lineCap = "round";
        ctx.lineJoin = "round";
        ctx.beginPath();

        if (name === "photo") {
            rr(3, 4, 18, 16, 3); ctx.stroke();
            ctx.beginPath();
            ctx.arc(8.2, 9.2, 1.6, 0, Math.PI * 2); ctx.fill();
            ctx.beginPath();
            ctx.moveTo(4, 18); ctx.lineTo(9.2, 12.5); ctx.lineTo(12.5, 15.5); ctx.lineTo(15.8, 12); ctx.lineTo(20.5, 16.8);
            ctx.stroke();
        } else if (name === "heart") {
            ctx.moveTo(12, 19.5);
            ctx.bezierCurveTo(5, 14.5, 3, 11, 3, 7.8);
            ctx.bezierCurveTo(3, 5.2, 5, 3.8, 7, 3.8);
            ctx.bezierCurveTo(9, 3.8, 10.6, 5.2, 12, 7);
            ctx.bezierCurveTo(13.4, 5.2, 15, 3.8, 17, 3.8);
            ctx.bezierCurveTo(19, 3.8, 21, 5.2, 21, 7.8);
            ctx.bezierCurveTo(21, 11, 19, 14.5, 12, 19.5);
            ctx.stroke();
        } else if (name === "heartFill") {
            ctx.moveTo(12, 19.5);
            ctx.bezierCurveTo(5, 14.5, 3, 11, 3, 7.8);
            ctx.bezierCurveTo(3, 5.2, 5, 3.8, 7, 3.8);
            ctx.bezierCurveTo(9, 3.8, 10.6, 5.2, 12, 7);
            ctx.bezierCurveTo(13.4, 5.2, 15, 3.8, 17, 3.8);
            ctx.bezierCurveTo(19, 3.8, 21, 5.2, 21, 7.8);
            ctx.bezierCurveTo(21, 11, 19, 14.5, 12, 19.5);
            ctx.fill();
        } else if (name === "clock") {
            ctx.arc(12, 12, 8.5, 0, Math.PI * 2); ctx.stroke();
            ctx.beginPath(); ctx.moveTo(12, 7); ctx.lineTo(12, 12); ctx.lineTo(15.5, 14); ctx.stroke();
        } else if (name === "folder") {
            ctx.moveTo(3, 7);
            ctx.lineTo(3, 18.5); ctx.lineTo(21, 18.5); ctx.lineTo(21, 8);
            ctx.lineTo(12, 8); ctx.lineTo(10, 5.5); ctx.lineTo(4, 5.5);
            ctx.closePath(); ctx.stroke();
        } else if (name === "stack") {
            rr(6, 6, 14, 13, 2.5); ctx.stroke();
            ctx.beginPath(); ctx.moveTo(4, 15); ctx.lineTo(4, 5); ctx.lineTo(14, 5); ctx.stroke();
        } else if (name === "album") {
            rr(4, 4, 16, 16, 3); ctx.stroke();
            ctx.beginPath(); ctx.moveTo(9, 4); ctx.lineTo(9, 20); ctx.stroke();
            ctx.beginPath(); ctx.arc(14.2, 11, 2, 0, Math.PI * 2); ctx.stroke();
        } else if (name === "tag") {
            ctx.moveTo(3.5, 12.5); ctx.lineTo(3.5, 5); ctx.lineTo(11, 5); ctx.lineTo(20.5, 14.5); ctx.lineTo(13, 21); ctx.closePath();
            ctx.stroke();
            ctx.beginPath(); ctx.arc(7.5, 9, 1.2, 0, Math.PI * 2); ctx.fill();
        } else if (name === "user") {
            ctx.arc(12, 8, 3.6, 0, Math.PI * 2); ctx.stroke();
            ctx.beginPath(); ctx.moveTo(4.5, 20); ctx.bezierCurveTo(5, 14.5, 19, 14.5, 19.5, 20); ctx.stroke();
        } else if (name === "plus") {
            ctx.moveTo(12, 5); ctx.lineTo(12, 19); ctx.moveTo(5, 12); ctx.lineTo(19, 12); ctx.stroke();
        } else if (name === "search") {
            ctx.arc(10.5, 10.5, 6.2, 0, Math.PI * 2); ctx.stroke();
            ctx.beginPath(); ctx.moveTo(15.2, 15.2); ctx.lineTo(20.2, 20.2); ctx.stroke();
        } else if (name === "info") {
            ctx.arc(12, 12, 8.5, 0, Math.PI * 2); ctx.stroke();
            ctx.beginPath(); ctx.moveTo(12, 11); ctx.lineTo(12, 16.5); ctx.stroke();
            ctx.beginPath(); ctx.arc(12, 7.5, 1, 0, Math.PI * 2); ctx.fill();
        } else if (name === "sun") {
            ctx.arc(12, 12, 4.2, 0, Math.PI * 2); ctx.stroke();
            for (var i = 0; i < 8; i++) {
                var a = i * Math.PI / 4;
                ctx.beginPath();
                ctx.moveTo(12 + Math.cos(a) * 6.6, 12 + Math.sin(a) * 6.6);
                ctx.lineTo(12 + Math.cos(a) * 9, 12 + Math.sin(a) * 9);
                ctx.stroke();
            }
        } else if (name === "moon") {
            ctx.arc(13, 11, 8, 0.65 * Math.PI, 1.85 * Math.PI, false); ctx.stroke();
            ctx.beginPath(); ctx.arc(14.5, 8.5, 6.5, 1.15 * Math.PI, 1.8 * Math.PI, false); ctx.stroke();
        } else if (name === "chevronL") {
            ctx.moveTo(14.5, 5.5); ctx.lineTo(8, 12); ctx.lineTo(14.5, 18.5); ctx.stroke();
        } else if (name === "chevronR") {
            ctx.moveTo(9.5, 5.5); ctx.lineTo(16, 12); ctx.lineTo(9.5, 18.5); ctx.stroke();
        } else if (name === "chevronD") {
            ctx.moveTo(6, 9.5); ctx.lineTo(12, 15.5); ctx.lineTo(18, 9.5); ctx.stroke();
        } else if (name === "close") {
            ctx.moveTo(6, 6); ctx.lineTo(18, 18); ctx.moveTo(18, 6); ctx.lineTo(6, 18); ctx.stroke();
        } else if (name === "check") {
            ctx.moveTo(5, 12.5); ctx.lineTo(10, 17.5); ctx.lineTo(19, 7); ctx.stroke();
        } else if (name === "trash") {
            ctx.moveTo(4, 6.5); ctx.lineTo(20, 6.5);
            ctx.moveTo(9, 6.5); ctx.lineTo(9.5, 4); ctx.lineTo(14.5, 4); ctx.lineTo(15, 6.5);
            ctx.moveTo(6, 6.5); ctx.lineTo(7, 20); ctx.lineTo(17, 20); ctx.lineTo(18, 6.5);
            ctx.moveTo(10, 10); ctx.lineTo(10.2, 16.5); ctx.moveTo(14, 10); ctx.lineTo(13.8, 16.5);
            ctx.stroke();
        } else if (name === "export") {
            ctx.moveTo(12, 15); ctx.lineTo(12, 3); ctx.moveTo(7.5, 7.5); ctx.lineTo(12, 3); ctx.lineTo(16.5, 7.5);
            ctx.moveTo(5, 13); ctx.lineTo(5, 20); ctx.lineTo(19, 20); ctx.lineTo(19, 13);
            ctx.stroke();
        } else if (name === "refresh") {
            ctx.arc(12, 12, 7.5, 0.35 * Math.PI, 1.85 * Math.PI); ctx.stroke();
            ctx.beginPath(); ctx.moveTo(16.5, 3.5); ctx.lineTo(17, 8); ctx.lineTo(12.5, 7.5); ctx.stroke();
        } else if (name === "zoom") {
            ctx.arc(10.5, 10.5, 6.2, 0, Math.PI * 2); ctx.stroke();
            ctx.moveTo(15.2, 15.2); ctx.lineTo(20.2, 20.2);
            ctx.moveTo(8, 10.5); ctx.lineTo(13, 10.5); ctx.moveTo(10.5, 8); ctx.lineTo(10.5, 13);
            ctx.stroke();
        } else if (name === "copy") {
            rr(8, 8, 11, 12, 2); ctx.stroke();
            ctx.beginPath(); ctx.moveTo(16, 8); ctx.lineTo(16, 4); ctx.lineTo(5, 4); ctx.lineTo(5, 16); ctx.lineTo(8, 16); ctx.stroke();
        } else if (name === "edit") {
            ctx.moveTo(4, 20); ctx.lineTo(8, 19); ctx.lineTo(19, 8); ctx.lineTo(16, 5); ctx.lineTo(5, 16); ctx.closePath(); ctx.stroke();
        } else if (name === "merge") {
            ctx.moveTo(4, 6); ctx.lineTo(11, 12); ctx.lineTo(20, 12); ctx.moveTo(4, 18); ctx.lineTo(11, 12);
            ctx.moveTo(17, 8.5); ctx.lineTo(20, 12); ctx.lineTo(17, 15.5); ctx.stroke();
        } else {
            ctx.arc(12, 12, 7, 0, Math.PI * 2); ctx.stroke();
        }
        ctx.restore();
    }
}
