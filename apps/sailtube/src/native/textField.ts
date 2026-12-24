import {codegenNativeCommands} from 'react-native';
import type {ComponentRef} from 'react';
import type {TextField} from '@nyc-tron/ui/components/TextField';

type Field = ComponentRef<typeof TextField>;

/**
 * Focus and blur for a native text field. React Native's own `ref.focus()` and
 * `ref.blur()` reach only iOS and Android fields: on QNX they return without
 * sending the command, which the QNX host does implement. The name is
 * what React Native's Babel plugin requires.
 */
export const Commands = codegenNativeCommands<{
  focus(field: Field): void;
  blur(field: Field): void;
}>({supportedCommands: ['focus', 'blur']});
