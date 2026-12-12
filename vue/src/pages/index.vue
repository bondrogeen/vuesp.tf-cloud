<script setup lang="ts">
import { useLocale } from '@/composables/useLocale';
import StorageView from '@/components/storage/StorageView.vue';
import PageHeader from '@/components/ui/PageHeader.vue';

const { $t } = useLocale();
</script>

<template>
  <div class="space-y-6 pb-10">
    <PageHeader :title="$t('home')" />
    <StorageView />
  </div>
</template>
