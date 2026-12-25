// One pending confirmation (permanent delete, discard edits). The question
// names the action and the button repeats it: "Delete 3 photos".
import {create} from 'zustand';

export interface Confirmation {
  title: string;
  body: string;
  confirmLabel: string;
  cancelLabel: string;
  destructive: boolean;
  onConfirm: () => void;
}

interface ConfirmStore {
  pending?: Confirmation;
  ask: (confirmation: Confirmation) => void;
  dismiss: () => void;
}

export const useConfirm = create<ConfirmStore>()(set => ({
  pending: undefined,
  ask: pending => set({pending}),
  dismiss: () => set({pending: undefined}),
}));
