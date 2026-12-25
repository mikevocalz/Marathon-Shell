// Which list a viewer route pages through, as a route param: `library`,
// `favorites`, `trash` or `album:<id>`. Params carry ids only.
import type {AssetScope} from '../../media-shared/src/stores/assets';

export function scopeParam(scope: AssetScope): string {
  return scope.kind === 'album' ? `album:${scope.albumId}` : scope.kind;
}

export function scopeFromParam(param: string | string[] | undefined): AssetScope {
  const value = Array.isArray(param) ? param[0] : param;
  if (value === 'favorites' || value === 'trash') return {kind: value};
  if (value?.startsWith('album:')) return {kind: 'album', albumId: value.slice('album:'.length)};
  return {kind: 'library'};
}

export function photoHref(scope: AssetScope, assetId: string): string {
  return `/photo/${encodeURIComponent(assetId)}?scope=${encodeURIComponent(scopeParam(scope))}`;
}

export function firstParam(value: string | string[] | undefined): string {
  return (Array.isArray(value) ? value[0] : value) ?? '';
}
