// Recently deleted: photos stay 30 days (PHASE0 6a), with days left on each
// cell, Restore all, and Delete all behind a confirmation.
// Mobbin references and states: see apps/media-shared/src/ui/GridScreen.tsx (Canva, CapCut,
// Journal https://mobbin.com/screens/0910fc66-7639-493b-a14e-eef94c633e3b,
// Apple Photos confirm https://mobbin.com/screens/c74527da-0e05-4ef2-af4b-c11a631b9217).
import {router} from 'expo-router';
import {copy} from '../../media-shared/src/ui/copy';
import {GridScreen} from '../../media-shared/src/ui/GridScreen';
import {useClock} from '../src/clock';
import {photoHref} from '../src/scope';

export default function Trash() {
  const nowMs = useClock(s => s.nowMs);
  return <GridScreen
      nowMs={nowMs}
      onOpen={asset => router.push(photoHref({kind: 'trash'}, asset.id))} scope={{kind: 'trash'}} title={copy.trash.title} emptyTitle={copy.trash.emptyTitle} emptyLine={copy.trash.emptyLine} />;
}
