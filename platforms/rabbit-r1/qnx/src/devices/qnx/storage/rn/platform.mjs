// Qt hosts the R1 shell. Its lifecycle signals replace React Native AppState.
export const Platform = { OS: "qnx" }
export const global = {}
let host
export function bind(platform) { host = platform }
export function getMMKVFactory() { return host }
export function getPlatformContext() { return host }
export const AppState = {
    addEventListener(name, callback) {
        const signal = name === "change" ? host.appStateChanged : host.memoryWarning
        signal.connect(callback)
        return { remove() { signal.disconnect(callback) } }
    }
}
