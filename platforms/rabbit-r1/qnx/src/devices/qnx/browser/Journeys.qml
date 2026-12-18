import QtQuick
import "Journeys.js" as Journeys

Item {
    function step(phase, shell, browser, platform, keyboard) {
        return Journeys.step(phase, shell, browser, platform, keyboard)
    }
}
