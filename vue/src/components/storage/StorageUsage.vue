<script setup lang="ts">
import { computed } from 'vue';
import { formatSize } from 'vuesp-components/helpers';

import { useLocale } from '@/composables/useLocale';

import type { IStorageUsageProps } from './types';

const { used, total } = defineProps<IStorageUsageProps>();

const { $t } = useLocale();

const free = computed(() => Math.max(0, total - used));
const percent = computed(() => (total ? Math.min(100, Math.round((used / total) * 100)) : 0));
</script>

<template>
  <div class="mt-4">
    <div class="flex items-center justify-between text-xs text-gray-main">
      <span>{{ formatSize(used) }} / {{ formatSize(total) }}</span>
      <span>{{ percent }}%</span>
    </div>
    <div class="mt-1 h-2 overflow-hidden rounded-full bg-white/10">
      <div class="h-full rounded-full bg-cyan-main transition-all" :style="{ width: `${percent}%` }"></div>
    </div>
    <div class="mt-1 flex items-center justify-between text-xs text-gray-main">
      <span>{{ $t('storage.free') }}: {{ formatSize(free) }}</span>
      <slot></slot>
    </div>
  </div>
</template>
