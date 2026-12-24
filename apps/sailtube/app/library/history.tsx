import {useHistoryStore} from '../../src/stores/history';
import {copy} from '../../src/ui/copy';
import {RowList} from '../../src/ui/RowList';
import type {Row} from '../../src/ui/RowList';
import {videoRow} from '../../src/ui/rows';
import {Screen} from '../../src/ui/Screen';

const {library} = copy;

export default function History() {
  const videos = useHistoryStore(state => state.videos);
  const clear = useHistoryStore(state => state.clear);
  const rows: Row[] =
    videos.length === 0
      ? [{key: 'empty', title: library.historyEmptyTitle, detail: library.historyEmptyDetail}]
      : [...videos.map(videoRow), {key: 'clear', title: library.clearHistory, onActivate: clear}];
  return (
    <Screen title={library.history}>
      <RowList listKey="history" label={library.history} rows={rows} />
    </Screen>
  );
}
