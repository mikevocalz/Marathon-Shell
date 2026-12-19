interface SearchSnapshot {
  width: number;
  height: number;
  dark: boolean;
  start: boolean;
  startFocus: number;
  tabCount: number;
  recoveryKind: number;
  submitKind: number;
  matchCount: number;
  matchPosition: number;
  switchTab: boolean;
  revision: number;
  panelJson: string;
}
declare var marathonBrowserAction: (action:'google'|'youtube'|'figma'|'mobbin'|'address'|'history'|'bookmarks'|'newTab'|'tabs'|'more'|'recoverPage'|'submitAddress' | 'previewMatch'|'acceptMatch'|'cancelMatch'|'panelClose'|`panelPick:${number}`|`panelRemove:${number}`, revision:number) => void;
declare var marathonUpdateBrowser: (snapshot:SearchSnapshot) => void;
// React Native 0.88.1 ships this utility as Flow source without a generated
// declaration. The toolbar passes only the Uint8Array overload.
declare module 'react-native/Libraries/Utilities/binaryToBase64' {
  export default function binaryToBase64(data: Uint8Array): string;
}
