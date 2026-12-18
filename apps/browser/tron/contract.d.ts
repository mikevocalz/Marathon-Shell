interface SearchSnapshot {
  width: number;
  height: number;
  dark: boolean;
  matchCount: number;
  matchPosition: number;
  switchTab: boolean;
  revision: number;
}
declare var marathonBrowserAction: (action:'previewMatch'|'acceptMatch'|'cancelMatch', revision:number) => void;
declare var marathonUpdateBrowser: (snapshot:SearchSnapshot) => void;
