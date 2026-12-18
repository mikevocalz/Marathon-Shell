interface SearchSnapshot {
  width: number;
  height: number;
  dark: boolean;
  recoveryKind: number;
  submitKind: number;
  matchCount: number;
  matchPosition: number;
  switchTab: boolean;
  revision: number;
}
declare var marathonBrowserAction: (action:'recoverPage'|'submitAddress' | 'previewMatch'|'acceptMatch'|'cancelMatch', revision:number) => void;
declare var marathonUpdateBrowser: (snapshot:SearchSnapshot) => void;
