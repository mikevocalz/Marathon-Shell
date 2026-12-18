type DockSymbol = 'back' | 'next' | 'stop' | 'reload' | 'history' | 'bookmarks' | 'new' | 'more';
interface DockSnapshot {
  page: boolean;
  busy: boolean;
  back: boolean;
  next: boolean;
  dark: boolean;
  tabCount: number;
  focusIndex: number;
  width: number;
  height: number;
}
type DockItem = {label:string; disabled?:boolean} & (
  {name:'tabs'; count:number} | {name:DockSymbol; count?:never}
);
declare var marathonBrowserAction: (action: DockItem['name']) => void;
declare var marathonUpdateBrowser: (snapshot: DockSnapshot) => void;
