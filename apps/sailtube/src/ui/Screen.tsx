import type {ReactNode} from 'react';
import {Button} from '@nyc-tron/ui/components/Button';
import {Toolbar} from '@nyc-tron/ui/components/Toolbar';
import {handleInput} from '../input/controller';
import {View} from '../tron/native-peer';
import {copy} from './copy';

/** The frame every route uses: a compact top rail, then one content region. */
export function Screen(props: {
  title: string;
  /** The home route has nothing to go back to. */
  root?: boolean;
  actions?: ReactNode;
  /** Leaves the content region unpainted, so the native video behind the app shows through it. */
  overVideo?: boolean;
  /** Hides the top rail. */
  bare?: boolean;
  children: ReactNode;
}) {
  return (
    <View className={props.overVideo ? 'flex-1' : 'flex-1 bg-surface-sunken'}>
      {props.bare ? null : <Toolbar
        density="compact"
        title={props.title}
        leading={
          props.root ? undefined : (
            <Button
              title={copy.back}
              variant="ghost"
              size="sm"
              targetSize={44}
              onPress={() => handleInput({kind: 'back'})}
            />
          )
        }
        actions={props.actions}
      />}
      {props.children}
    </View>
  );
}
