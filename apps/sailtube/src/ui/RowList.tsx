import {useEffect, useLayoutEffect, useRef} from 'react';
import {Image} from 'react-native';
import {VirtualList} from '@nyc-tron/ui/components/data/VirtualList';
import type {VirtualListHandle} from '@nyc-tron/ui/components/data/VirtualList';
import {ListItem} from '@nyc-tron/ui/components/List';
import {registerList} from '../input/controller';
import {useInputStore} from '../stores/input';
import {Text, View} from '../tron/native-peer';

/** One line of a single-column list. Without `onActivate` it is information, not a control. */
export interface Row {
  readonly key: string;
  readonly title: string;
  readonly detail?: string;
  readonly trailing?: string;
  /** A 16:9 picture before the title. It repeats nothing a screen reader needs. */
  readonly imageUrl?: string;
  readonly onActivate?: () => void;
}

/** Above the 44-unit minimum, and fixed so the list can be virtualized and scrolled by row. */
export const ROW_HEIGHT = 64;

/** 16:9 inside the row, with its 10-unit padding above and below. */
const THUMBNAIL = {width: 78, height: 44};

const offsetOf = (index: number) => Math.max(0, index - 1) * ROW_HEIGHT;

/**
 * A virtualized single-column list that touch and the wheel both drive. The
 * focused row is kept in the input store under `listKey`, so it survives the
 * list unmounting and is where Back returns to.
 */
export function RowList(props: {
  listKey: string;
  label: string;
  rows: readonly Row[];
  /** As tall as its rows when there is room, for a sheet that takes its height from them. */
  fitRows?: boolean;
}) {
  const {listKey, label, rows, fitRows} = props;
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
  // Rows can arrive or leave above the focused one, such as Now playing on home.
  useLayoutEffect(() => {
    const {focusedKey, focusedRow, focusRow} = useInputStore.getState();
    const row = focusedKey[listKey];
    const index = row === undefined ? -1 : rows.findIndex(({key}) => key === row);
    if (index < 0 || index === focusedRow[listKey]) return;
    focusRow(listKey, index, row);
    list.current?.scrollToOffset(offsetOf(index));
  }, [listKey, rows]);
  useEffect(
    () =>
      registerList({
        key: listKey,
        get count() {
          return latest.current.length;
        },
        rowKey: index => latest.current[index]?.key,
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
      // VirtualList sets flexGrow to 0, and Yoga puts that before `flex`.
      style={fitRows ? {height: rows.length * ROW_HEIGHT, flexShrink: 1} : {flexGrow: 1, flexShrink: 1, flexBasis: 0}}
      renderItem={(row, index) => (
        <ListItem
          style={{height: ROW_HEIGHT}}
          selected={index === focused}
          className={index === focused ? 'border-l-2 border-primary' : 'border-l-2 border-transparent'}
          supportingText={row.detail}
          leading={
            row.imageUrl === undefined ? undefined : (
              <View className="overflow-hidden rounded-control bg-surface-raised">
                <Image accessible={false} source={{uri: row.imageUrl}} resizeMode="cover" style={THUMBNAIL} />
              </View>
            )
          }
          trailing={
            row.trailing === undefined ? undefined : (
              <Text className="text-sm text-text-muted">{row.trailing}</Text>
            )
          }
          onPress={
            row.onActivate &&
            (() => {
              useInputStore.getState().focusRow(listKey, index, row.key);
              row.onActivate?.();
            })
          }>
          {row.title}
        </ListItem>
      )}
    />
  );
}
