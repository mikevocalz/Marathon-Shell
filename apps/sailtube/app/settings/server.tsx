import {useEffect, useRef} from 'react';
import type {ComponentRef} from 'react';
import {router} from 'expo-router';
import {TextField} from '@nyc-tron/ui/components/TextField';
import {parseServer} from '../../src/catalog/peertube';
import {registerText} from '../../src/input/controller';
import {Commands as textField} from '../../src/native/textField';
import {useCatalogStore} from '../../src/stores/catalog';
import {useInputStore} from '../../src/stores/input';
import {DEFAULT_SERVER, useServerDraft, useServerStore} from '../../src/stores/server';
import {View} from '../../src/tron/native-peer';
import {copy} from '../../src/ui/copy';
import {RowList} from '../../src/ui/RowList';
import {Screen} from '../../src/ui/Screen';

const {server} = copy;

function use(host: string): void {
  useServerStore.setState({host});
  useCatalogStore.getState().resetSearch();
  router.back();
}

function submit(): void {
  const host = parseServer(useServerDraft.getState().text);
  if (host === undefined) useServerDraft.setState({invalid: true});
  else use(host);
}

export default function Server() {
  const invalid = useServerDraft(state => state.invalid);
  const setTextFocused = useInputStore(state => state.setTextFocused);
  const field = useRef<ComponentRef<typeof TextField>>(null);
  useEffect(() => {
    useServerDraft.setState({text: useServerStore.getState().host, invalid: false});
    const unregister = registerText({submit, blur: () => field.current && textField.blur(field.current)});
    return () => {
      unregister();
      setTextFocused(false);
    };
  }, [setTextFocused]);
  return (
    <Screen title={server.title}>
      <View className="px-3 py-2">
        <TextField
          ref={field}
          id="sailtube-server"
          label={server.fieldLabel}
          errorText={invalid ? server.invalid : undefined}
          autoCorrect={false}
          autoCapitalize="none"
          keyboardType="url"
          returnKeyType="done"
          defaultValue={useServerStore.getState().host}
          onChangeText={text => useServerDraft.setState({text, invalid: false})}
          onSubmitEditing={submit}
          onFocus={() => setTextFocused(true)}
          onBlur={() => setTextFocused(false)}
        />
      </View>
      <RowList
        listKey="server"
        label={server.title}
        rows={[
          {key: 'save', title: server.save, detail: server.detail, onActivate: submit},
          {key: 'reset', title: server.reset, detail: DEFAULT_SERVER, onActivate: () => use(DEFAULT_SERVER)},
        ]}
      />
    </Screen>
  );
}
