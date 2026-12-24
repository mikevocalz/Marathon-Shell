import {router} from 'expo-router';
import {copy} from '../../src/ui/copy';
import {RowList} from '../../src/ui/RowList';
import {Screen} from '../../src/ui/Screen';

const {library} = copy;

export default function Library() {
  return (
    <Screen title={library.title}>
      <RowList
        listKey="library"
        label={library.listLabel}
        rows={[
          {
            key: 'history',
            title: library.history,
            detail: library.historyDetail,
            onActivate: () => router.push('/library/history'),
          },
        ]}
      />
    </Screen>
  );
}
