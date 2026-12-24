import {useEffect, useLayoutEffect, useRef} from 'react';
import {VirtualList} from '@nyc-tron/ui/components/data/VirtualList';
import type {VirtualListHandle} from '@nyc-tron/ui/components/data/VirtualList';
import {ListItem} from '@nyc-tron/ui/components/List';
import {registerList} from '../input/controller';
import {useInputStore} from '../stores/input';
import {Text} from '../tron/native-peer';

/** One line of a single-column list. Without `onActivate` it is information, not a control. */
export interface Row {
  readonly key: string;
  readonly title: string;
  readonly detail?: string;
  readonly trailing?: string;
  readonly onActivate?: () => void;
}

/** Above the 44-unit minimum, and fixed so the list can be virtualized and scrolled by row. */
export const ROW_HEIGHT = 64;

const offsetOf = (index: number) => Math.max(0, index - 1) * ROW_HEIGHT;

/**
 * A virtualized single-column list that touch and the wheel both drive. The
 * focused row is kept in the input store under `listKey`, so it survives the
 * list unmounting and is where Back returns to.
 */
export function RowList(props: {listKey: string; label: string; rows: readonly Row[]}) {
  const {listKey, label, rows} = props;
  const stored = useInputStore(state => state.focusedRow[listKey] ?? 0);
  const focused = Math.min(stored, Math.max(0, rows.length - 1));
  const list = useRef<VirtualListHandle>(null);
  const latest = useRef(rows);
  useLayoutEffect(() => {
    latest.current = rows;
  });
  useLayoutEffect(() => {
    list.current?.scrollToOffset(offsetOf(useInputStore.getState().focusedRow[listKey] ?? 0));
  }, [listKey]);
  useEffect(
    () =>
      registerList({
        key: listKey,
        get count() {
          return latest.current.length;
        },
        activate: index => latest.current[index]?.onActivate?.(),
        scrollToRow: index => list.current?.scrollToOffset(offsetOf(index)),
      }),
    [listKey]
  );
  return (
    <VirtualList
      ref={list}
      items={rows}
      label={label}
      getKey={row => row.key}
      fixedRowHeight={ROW_HEIGHT}
      extraData={focused}
      style={{flex: 1}}
      renderItem={(row, index) => (
        <ListItem
          style={{height: ROW_HEIGHT}}
          selected={index === focused}
          className={index === focused ? 'border-l-2 border-primary' : 'border-l-2 border-transparent'}
          supportingText={row.detail}
          trailing={
            row.trailing === undefined ? undefined : (
              <Text className="text-sm text-text-muted">{row.trailing}</Text>
            )
          }
          onPress={
            row.onActivate &&
            (() => {
              useInputStore.getState().focusRow(listKey, index);
              row.onActivate?.();
            })
          }>
          {row.title}
        </ListItem>
      )}
    />
  );
}
