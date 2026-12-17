import QtQuick
import QtWebEngine
WebEngineView {
    id: web
    signal loaded(string address, string title)
    signal failed(string message)
    signal follow(string address)
    function navigate(address) { if (url.toString() === address) reload(); else url = address }
    function step(amount) { runJavaScript("window.scrollBy(0," + (Number(amount)*68) + ")") }
    profile: WebEngineProfile { offTheRecord: true }
    settings.localContentCanAccessFileUrls: false
    settings.localContentCanAccessRemoteUrls: false
    settings.javascriptCanOpenWindows: false
    settings.fullScreenSupportEnabled: false
    onNavigationRequested: request => {
        if (request.isMainFrame && !/^https?:\/\//i.test(request.url.toString())) request.reject()
    }
    onLoadingChanged: info => {
        if (info.status === WebEngineView.LoadSucceededStatus) web.loaded(url.toString(),title)
        else if (info.status === WebEngineView.LoadFailedStatus) web.failed("Page unavailable. Check your connection and address.")
    }
}
