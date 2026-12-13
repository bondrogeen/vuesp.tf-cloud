<script setup lang="ts">
import { useLocale } from '@/composables/useLocale';
import StorageView from '@/components/storage/StorageView.vue';

const { $t } = useLocale();
</script>

<template>
  <div class="space-y-6 pb-10">
    <div class="flex items-center justify-between">
      <h1>{{ $t('home') }}</h1>
    </div>

    <StorageView />
  </div>
</template>
