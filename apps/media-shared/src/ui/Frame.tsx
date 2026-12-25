// The frame of every media route: a header band (Back, title, actions) on
// Tron's sunken surface, the content on the black canvas, then the notice
// line and an optional bottom bar in the thumb zone (out/04-design.md 4.7).
import type {ReactNode} from 'react';
import {Text, View} from 'react-native';
import {Button} from '@nyc-tron/ui/components/Button';
import {Toolbar} from '@nyc-tron/ui/components/Toolbar';
import {ConfirmLayer} from './ConfirmLayer';
import {copy} from './copy';
import {NoticeLine} from './NoticeLine';
import {CANVAS, useMediaLayout, useTheme} from './theme';

export function Frame(props: {
  title: string;
  /** Second header line, for example "Photos stay here for 30 days." */
  subtitle?: string;
  onBack?: () => void;
  backLabel?: string;
  actions?: ReactNode;
  bottomBar?: ReactNode;
  children: ReactNode;
}) {
  const {colors} = useTheme();
  const {target} = useMediaLayout();
  return (
    <View style={{flex: 1, backgroundColor: CANVAS}}>
      <View style={{backgroundColor: colors.surfaceSunken}}>
        <Toolbar
          title={props.title}
          leading={
            props.onBack ? (
              <Button title={props.backLabel ?? copy.back} variant="ghost" targetSize={target} onPress={props.onBack} />
            ) : undefined
          }
          actions={props.actions}
        />
        {props.subtitle ? (
          <Text style={{color: colors.textMuted, fontSize: 16, paddingHorizontal: 16, paddingBottom: 8}}>{props.subtitle}</Text>
        ) : null}
      </View>
      <View style={{flex: 1}}>{props.children}</View>
      <NoticeLine />
      {props.bottomBar ? <ActionBar>{props.bottomBar}</ActionBar> : null}
      <ConfirmLayer />
    </View>
  );
}

/** A row of equal-width labelled actions. Words, not bare icons, on every target. */
export function ActionBar(props: {children: ReactNode}) {
  const {colors} = useTheme();
  return (
    <View
      accessibilityRole="toolbar"
      style={{flexDirection: 'row', justifyContent: 'space-around', alignItems: 'center', paddingVertical: 8, backgroundColor: colors.surfaceSunken}}
    >
      {props.children}
    </View>
  );
}

/** One labelled action in an ActionBar, at the layout's target size. */
export function BarButton(props: {title: string; onPress: () => void; disabled?: boolean; danger?: boolean; selected?: boolean}) {
  const {target} = useMediaLayout();
  return (
    <Button
      title={props.title}
      variant={props.danger ? 'danger' : props.selected ? 'secondary' : 'ghost'}
      accessibilityState={props.selected === undefined ? undefined : {selected: props.selected}}
      disabled={props.disabled}
      targetSize={target}
      onPress={props.onPress}
    />
  );
}
