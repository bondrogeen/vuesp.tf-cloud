<script setup lang="ts">
import { computed, ref } from 'vue';
import { useRouter } from 'vue-router';
import { useFetch } from '@vueuse/core';
import { VButton, VCard, VIcon } from 'vuesp-components/components';

import { useConnection } from '@/composables/useConnection';
import { useLocale } from '@/composables/useLocale';
import { buildUpload } from '@/composables/storage/upload';
import { KEY, PATH_FS } from '@/utils/const';

import StorageUsage from './StorageUsage.vue';

const { $t } = useLocale();
const router = useRouter();
const { main, onSend, onDialog } = useConnection();

const info = computed(() => main.value.info);
const used = computed(() => info.value.usedBytes ?? 0);
const total = computed(() => info.value.totalBytes ?? 0);

const uploading = ref(false);
const fileInput = ref<HTMLInputElement | null>(null);

const onUpload = async (event: Event) => {
  const input = event.target as HTMLInputElement;
  const list = input.files;
  if (!list || !list.length) return;

  const { body, total: size } = buildUpload(['fs'], list);

  if (info.value.totalBytes > 0 && size >= info.value.totalBytes - info.value.usedBytes) {
    onDialog({ value: true, message: $t('storage.noSpace') });
    input.value = '';
    return;
  }

  uploading.value = true;
  try {
    const { data } = await useFetch(PATH_FS, { body }).post().json();
    if (data.value?.state) onSend(KEY.INFO);
    else onDialog({ value: true, message: $t('storage.uploadError') });
  } finally {
    uploading.value = false;
    input.value = '';
  }
};

const openStorage = () => router.push('/device/storage/');
</script>

<template>
  <VCard :title="$t('storage.title')" hover>
    <StorageUsage :used="used" :total="total" />

    <div class="mt-4 flex flex-wrap gap-2">
      <input ref="fileInput" type="file" multiple class="hidden" @change="onUpload" />
      <VButton color="cyan" variant="soft" :disabled="uploading" @click="fileInput?.click()">
        <VIcon name="upload" class="size-4" />
        {{ $t('upload') }}
      </VButton>
      <VButton color="blue" variant="soft" @click="openStorage">
        <VIcon name="folder" class="size-4" />
        {{ $t('sd.open') }}
      </VButton>
    </div>
  </VCard>
</template>
