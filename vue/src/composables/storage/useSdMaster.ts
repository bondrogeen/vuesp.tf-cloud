import { computed } from 'vue';
import { useFetch } from '@vueuse/core';

import { useConnection } from '@/composables/useConnection';
import { useLocale } from '@/composables/useLocale';
import { KEY } from '@/generated/protocol';

// BTT TF Cloud only: the board shares the card bus with the printer, so the
// user can hand the card back to the external host. This composable is not
// part of the generic storage layer.
export const useSdMaster = () => {
  const { $t } = useLocale();
  const { main, onSend } = useConnection();

  const passive = computed(() => Boolean(main.value.device.sdPassive));
  const masterLabel = computed(() => (passive.value ? $t('sd.masterHost') : $t('sd.masterEsp')));
  const masterTitle = computed(() => (passive.value ? $t('sd.switchEsp') : $t('sd.switchHost')));

  const toggleMaster = async () => {
    await useFetch(`/sd/passive?on=${passive.value ? 0 : 1}`).get().json();
    onSend(KEY.DEVICE);
  };

  return { passive, masterLabel, masterTitle, toggleMaster };
};
