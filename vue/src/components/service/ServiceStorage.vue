<script setup lang="ts">
import { computed } from 'vue';
import { StorageCard } from 'vuesp-components/storage';
import { VButton } from 'vuesp-components/components';

import { useLocale } from '@/composables/useLocale';
import { createFsAdapter } from '@/composables/storage/fsAdapter';
import { createSdAdapter } from '@/composables/storage/sdAdapter';
import { useSdMaster } from '@/composables/storage/useSdMaster';
import { useStorageBrowser } from '@/composables/storage/useStorageBrowser';

const { getLocale } = useLocale();

const fs = useStorageBrowser(createFsAdapter());
const sd = useStorageBrowser(createSdAdapter());

const { masterLabel, masterTitle, toggleMaster } = useSdMaster();

const locale = computed(() => (getLocale() === 'en' ? 'en' : 'ru'));
</script>

<template>
  <div class="grid grid-cols-1 gap-4 xl:grid-cols-2">
    <StorageCard :browser="fs" :locale="locale" />

    <StorageCard :browser="sd" :locale="locale">
      <template #header-extra>
        <VButton color="blue" variant="soft" :title="masterTitle" @click="toggleMaster">
          {{ masterLabel }}
        </VButton>
      </template>
    </StorageCard>
  </div>
</template>
