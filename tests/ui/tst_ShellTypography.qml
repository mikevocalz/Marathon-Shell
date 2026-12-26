import QtQuick
import QtTest
import MarathonOS.Shell 1.0

TestCase {
    name: "ShellTypography"

    Text {
        id: clock
        text: "23:59"
        font.family: MTypography.displayFamily
        font.pixelSize: MTypography.sizeCompactClock
        font.weight: Font.Black
        font.variableAxes: ({
                "wdth": 85,
                "wght": 900
            })
    }

    Text {
        id: label
        text: "Marathon"
        font.family: MTypography.fontFamily
        font.weight: Font.Medium
    }

    Text {
        id: status
        text: "100%"
        font.family: MTypography.monoFamily
    }

    function test_bundledFaces() {
        tryCompare(MTypography, "fontsReady", true);
        compare(MTypography.archivo.name, "Archivo");
        compare(MTypography.grotesk.name, "Space Grotesk");
        compare(MTypography.monoRegular.name, "Space Mono");
        compare(MTypography.monoBold.name, "Space Mono");
        compare(MTypography.fontFamily, MTypography.grotesk.name);
        compare(MTypography.monoFamily, MTypography.monoRegular.name);
        compare(clock.fontInfo.family, "Archivo");
        compare(label.fontInfo.family, "Space Grotesk");
        compare(status.fontInfo.family, "Space Mono");
        status.font.weight = Font.Bold;
        compare(status.fontInfo.family, "Space Mono");
        compare(status.fontInfo.weight, Font.Bold);
        verify(clock.implicitWidth < 240 * MTypography.unit);
    }
}
