type AddressKey = 'submitAddress'|'keyHttps'|'keyWww'|'keyCom'|'keyOrg'|'keyNet'|'keyHyphen'|'keyAt';
type DockSymbol = 'back' | 'next' | 'stop' | 'reload' | 'history' | 'bookmarks' | 'new' | 'more';
interface DockSnapshot {
  addressKeys: boolean;
  revision: number;
  submitKind: number;
  matchCount: number;
  matchPosition: number;
  switchTab: boolean;
  page: boolean;
  busy: boolean;
  retry: boolean;
  back: boolean;
  next: boolean;
  dark: boolean;
  tabCount: number;
  focusIndex: number;
  width: number;
  height: number;
  sheetJson: string;
}
type DockItem = {label:string; disabled?:boolean} & (
  {name:'tabs'; count:number} | {name:DockSymbol; count?:never}
);
declare var marathonBrowserAction: (action: AddressKey | DockItem['name'] | 'previewMatch' | 'acceptMatch' | 'cancelMatch' | 'sheetClose' | `sheetPick:${number}` | `sheetRemove:${number}`, revision:number) => void;
declare var marathonUpdateBrowser: (snapshot: DockSnapshot) => void;
