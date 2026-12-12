<script setup lang="ts">
import { computed, ref } from 'vue';
import { useRouter } from 'vue-router';
import { useFetch } from '@vueuse/core';
import { VButton, VCard, VIcon } from 'vuesp-components/components';
import { formatSize } from 'vuesp-components/helpers';

import { useConnection } from '@/composables/useConnection';
import { useLocale } from '@/composables/useLocale';
import { buildUpload } from '@/composables/storage/upload';
import { useSdMaster } from '@/composables/storage/useSdMaster';
import { KEY } from '@/utils/const';

const { $t } = useLocale();
const router = useRouter();
const { main, onSend, onDialog } = useConnection((send) => {
  send(KEY.DEVICE);
});
const { passive, masterLabel, masterTitle, toggleMaster } = useSdMaster();

const device = computed(() => main.value.device);
const uploading = ref(false);
const fileInput = ref<HTMLInputElement | null>(null);

const total = computed(() => device.value.sdTotal ?? 0);
const used = computed(() => device.value.sdUsed ?? 0);
const free = computed(() => Math.max(0, total.value - used.value));
const percent = computed(() => (total.value ? Math.min(100, Math.round((used.value / total.value) * 100)) : 0));
const ready = computed(() => Boolean(device.value.sdReady));
const busy = computed(() => Boolean(device.value.sdBusy));
const canUseCard = computed(() => ready.value && !busy.value && !passive.value);
const cardError = computed(() =>
  passive.value ? $t('sd.externalHint') : busy.value ? $t('sd.busy') : $t('sd.removed'),
);

const status = computed(() => {
  if (busy.value) return { text: $t('sd.busy'), dot: 'bg-amber-400' };
  if (passive.value) return null;
  if (ready.value) return { text: $t('sd.ready'), dot: 'bg-emerald-400' };
  return { text: $t('sd.removed'), dot: 'bg-red-400' };
});

const onUpload = async (event: Event) => {
  const input = event.target as HTMLInputElement;
  const list = input.files;
  if (!list || !list.length) return;

  if (!canUseCard.value) {
    onDialog({ value: true, message: cardError.value });
    input.value = '';
    return;
  }

  uploading.value = true;
  const { body } = buildUpload(['SD'], list);

  const { data } = await useFetch('/sd', { body }).post().json();
  if (data.value?.state) onSend(KEY.DEVICE);
  else onDialog({ value: true, message: cardError.value });

  uploading.value = false;
  input.value = '';
};

const openStorage = () => router.push('/device/storage/');

</script>

<template>
  <VCard :title="$t('sd.title')" hover>
    <template #header>
      <VButton
        color="blue"
        variant="soft"
        :title="masterTitle"
        @click="toggleMaster"
      >
        <VIcon name="chip" class="size-4" />
        {{ masterLabel }}
      </VButton>
    </template>

    <div class="flex flex-wrap items-center gap-x-4 gap-y-1">
      <div v-if="status" class="flex items-center gap-2 text-sm font-medium">
        <span class="inline-block size-2 rounded-full" :class="status.dot"></span>
        {{ status.text }}
      </div>
      <div class="text-xs text-gray-main">
        {{ $t('sd.pins') }}: CS {{ device.sdCs || '—' }}, sense {{ device.sdSense || '—' }}
      </div>
    </div>

    <div v-if="passive" class="mt-2 text-xs text-sky-400">
      {{ $t('sd.externalHint') }}
    </div>
    <div v-else-if="!ready && !busy" class="mt-2 text-xs text-gray-main">
      {{ $t('sd.insertHint') }}
    </div>

    <div class="mt-4">
      <div class="flex items-center justify-between text-xs text-gray-main">
        <span>{{ formatSize(used) }} / {{ formatSize(total) }}</span>
        <span>{{ percent }}%</span>
      </div>
      <div class="mt-1 h-2 overflow-hidden rounded-full bg-white/10">
        <div class="h-full rounded-full bg-cyan-main transition-all" :style="{ width: `${percent}%` }"></div>
      </div>
      <div class="mt-1 flex items-center justify-between text-xs text-gray-main">
        <span>{{ $t('sd.free') }}: {{ formatSize(free) }}</span>
        <span>{{ $t('sd.files') }}: {{ device.sdFiles }}</span>
      </div>
    </div>

    <div class="mt-4 flex flex-wrap gap-2">
      <input ref="fileInput" type="file" multiple class="hidden" @change="onUpload" />
      <VButton color="cyan" variant="soft" :disabled="!canUseCard || uploading" @click="fileInput?.click()">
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
