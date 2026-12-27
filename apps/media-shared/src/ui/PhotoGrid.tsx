// The photo grid: rounded photo tiles under date headers, virtualised with
// @legendapp/list 4.0.0-next.9 (owner decision; out/02-native.md section 12).
// Each list item is one header or one row of cells, so headers span the
// width without column tricks and the wheel can move by row. Cells show the
// daemon's pre-sized thumbnail with React Native Image. `synchronous` is
// never passed: its adapter is not available on QNX (check-app lint rule).
import {Image, Pressable, Text, View} from 'react-native';
import {IconButton} from '@nyc-tron/ui/components/IconButton';
import {LegendList} from '@legendapp/list/react-native';
import type {MediaAsset} from '../native/media-library';
import {copy, dateHeader} from './copy';
import {SCRIM, useMediaLayout, useTheme} from './theme';

export type GridRow =
  | {type: 'header'; key: string; title: string}
  | {type: 'cells'; key: string; cells: MediaAsset[]; firstIndex: number};

/** Groups newest-first assets into date headers and rows of `columns` cells. */
export function gridRows(assets: readonly MediaAsset[], columns: number, nowMs: number, headers = true): GridRow[] {
  const rows: GridRow[] = [];
  let title: string | undefined;
  let row: MediaAsset[] = [];
  let firstIndex = 0;
  const flush = () => {
    if (row.length) rows.push({type: 'cells', key: `r:${row[0]!.id}`, cells: row, firstIndex});
    row = [];
  };
  assets.forEach((asset, index) => {
    const next = headers ? dateHeader(asset.createdAtMs, nowMs) : '';
    if (headers && next !== title) {
      flush();
      title = next;
      rows.push({type: 'header', key: `h:${next}:${asset.id}`, title: next});
    }
    if (row.length === 0) firstIndex = index;
    row.push(asset);
    if (row.length === columns) flush();
  });
  flush();
  return rows;
}

export interface PhotoGridProps {
  assets: readonly MediaAsset[];
  totalCount: number;
  nowMs: number;
  onOpen: (asset: MediaAsset, index: number) => void;
  /** Present while selecting; cells then toggle instead of opening. */
  selected?: ReadonlySet<string>;
  onToggle?: (asset: MediaAsset) => void;
  /** A short line on each cell, for example "29 days" in Recently deleted. */
  cellLabel?: (asset: MediaAsset) => string | undefined;
  headers?: boolean;
  onEndReached?: () => void;
}

export function PhotoGrid(props: PhotoGridProps) {
  const {columns, width} = useMediaLayout();
  const rows = gridRows(props.assets, columns, props.nowMs, props.headers ?? true);
  const gutter = width < 400 ? 6 : 8;
  const cell = Math.floor((width - gutter * (columns + 1)) / columns);
  return (
    <LegendList<GridRow>
      data={rows}
      keyExtractor={row => row.key}
      getItemType={row => row.type}
      estimatedItemSize={cell + gutter}
      recycleItems
      onEndReached={props.onEndReached}
      onEndReachedThreshold={0.5}
      renderItem={({item}) =>
        item.type === 'header' ? (
          <DateHeader title={item.title} />
        ) : (
          <View style={{flexDirection: 'row', gap: gutter, paddingHorizontal: gutter, marginBottom: gutter}}>
            {item.cells.map((asset, i) => (
              <GridCell key={asset.id} asset={asset} size={cell} index={item.firstIndex + i} {...props} />
            ))}
          </View>
        )
      }
    />
  );
}

function DateHeader(props: {title: string}) {
  const {colors} = useTheme();
  return (
    <Text accessibilityRole="header" style={{color: colors.primary, fontSize: 18, fontWeight: '500', textAlign: 'right', paddingHorizontal: 16, paddingVertical: 12}}>
      {props.title}
    </Text>
  );
}

function GridCell(props: PhotoGridProps & {asset: MediaAsset; size: number; index: number}) {
  const {asset, size, index, selected} = props;
  const {colors, shape} = useTheme();
  const radius = Math.max(shape.cardRadius, Math.min(20, Math.round(size * 0.1)));
  const isSelected = selected?.has(asset.id) ?? false;
  const label = props.cellLabel?.(asset);
  const date = new Date(asset.createdAtMs).toLocaleDateString();
  const name = asset.kind === 'video' ? copy.library.video(date) : copy.library.cell(index + 1, props.totalCount, date);
  const accessibleName = label ? `${name}. ${label}` : name;
  const tile = {width: size, height: size, borderRadius: radius, overflow: 'hidden', backgroundColor: colors.surfaceRaised} as const;
  const thumbnail = (
    <View pointerEvents="none" style={tile}>
      {asset.thumbnailUri ? (
        <Image source={{uri: asset.thumbnailUri, width: size, height: size}} style={{width: size, height: size, borderRadius: radius}} resizeMode="cover" />
      ) : null}
      {isSelected ? (
        <View
          pointerEvents="none"
          style={{position: 'absolute', top: 0, left: 0, right: 0, bottom: 0, borderWidth: 4, borderRadius: radius, borderColor: colors.primary}}
        >
          <View style={{position: 'absolute', right: 6, bottom: 6, width: 40, height: 40, borderRadius: 20, backgroundColor: colors.primary, alignItems: 'center', justifyContent: 'center'}}>
            <Text style={{color: colors.onPrimary, fontSize: 22, fontWeight: '700'}}>✓</Text>
          </View>
        </View>
      ) : null}
      {label ? (
        <Text style={{position: 'absolute', left: 0, right: 0, bottom: 0, color: colors.text, backgroundColor: SCRIM, fontSize: 14, paddingHorizontal: 6, paddingVertical: 2}}>
          {label}
        </Text>
      ) : null}
    </View>
  );

  if (!selected) {
    return (
      <IconButton
        aria-label={accessibleName}
        icon={thumbnail}
        unstyled
        cornerRadius={radius}
        style={tile}
        onPress={() => props.onOpen(asset, index)}
      />
    );
  }
  return (
    <Pressable
      accessibilityRole="checkbox"
      accessibilityLabel={accessibleName}
      accessibilityState={{checked: isSelected}}
      onPress={() => (props.onToggle ? props.onToggle(asset) : props.onOpen(asset, index))}
      style={tile}
    >
      {thumbnail}
    </Pressable>
  );
}
