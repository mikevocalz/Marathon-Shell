import {useEffect, useRef} from 'react';
import type {ComponentRef} from 'react';
import {TextField} from '@nyc-tron/ui/components/TextField';
import {getCatalogProvider} from '../src/catalog/catalog';
import {registerText} from '../src/input/controller';
import {Commands as textField} from '../src/native/textField';
import {useCatalogStore} from '../src/stores/catalog';
import {useInputStore} from '../src/stores/input';
import {View} from '../src/tron/native-peer';
import {copy} from '../src/ui/copy';
import {RowList} from '../src/ui/RowList';
import type {Row} from '../src/ui/RowList';
import {catalogRows} from '../src/ui/rows';
import {Screen} from '../src/ui/Screen';

const {search} = copy;

export default function Search() {
  const results = useCatalogStore(state => state.search);
  const recent = useCatalogStore(state => state.recent);
  const submitSearch = useCatalogStore(state => state.submitSearch);
  const setTextFocused = useInputStore(state => state.setTextFocused);
  const field = useRef<ComponentRef<typeof TextField>>(null);
  const configured = getCatalogProvider() !== undefined;
  const submit = () => submitSearch(useCatalogStore.getState().draft);
  useEffect(
    () => registerText({submit, blur: () => field.current && textField.blur(field.current)}),
    // `submit` reads the store when it runs, so one registration stays correct.
    []
  );
  // React Native QNX does not read `autoFocus`.
  useEffect(() => {
    if (configured && field.current) textField.focus(field.current);
    return () => setTextFocused(false);
  }, [configured, setTextFocused]);

  let rows: Row[];
  if (!configured) rows = catalogRows({status: 'not-configured'}, submit);
  else if (results.status !== 'idle') rows = catalogRows(results, submit, search.emptyDetail);
  else {
    rows = recent.map(query => ({key: 'q:' + query, title: query, onActivate: () => submitSearch(query)}));
    if (recent.length > 0) {
      rows.push({key: 'clear', title: search.clearRecent, onActivate: useCatalogStore.getState().clearRecent});
    }
  }
  return (
    <Screen title={search.title}>
      <View className="px-3 py-2">
        <TextField
          ref={field}
          id="sailtube-search"
          label={search.fieldLabel}
          editable={configured}
          returnKeyType="search"
          autoCorrect={false}
          defaultValue={useCatalogStore.getState().draft}
          onChangeText={useCatalogStore.getState().setDraft}
          onSubmitEditing={submit}
          onFocus={() => setTextFocused(true)}
          onBlur={() => setTextFocused(false)}
        />
      </View>
      <RowList
        listKey="search"
        label={results.status === 'idle' ? search.recentLabel : search.listLabel}
        rows={rows}
      />
    </Screen>
  );
}
