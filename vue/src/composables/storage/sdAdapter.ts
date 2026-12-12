import type { IStorageFile, IStorageFormatOption } from 'vuesp-components/storage';
import type { IStorageAdapter, IStorageBrowserApi, IStorageLoadHandlers } from '@/types/storage';

import { computed, watch } from 'vue';
import { useFetch } from '@vueuse/core';
import { createDownloadLink } from 'vuesp-components/helpers';

import { useConnection } from '@/composables/useConnection';
import { useLocale } from '@/composables/useLocale';
import { KEY } from '@/generated/protocol';

import { dirPath, filePath } from './paths';
import { buildUpload } from './upload';

// BTT overlay: the SD state lives in Device because the board shares the card
// bus with the printer and reports passive mode as part of the same structure.
export const createSdAdapter = (): IStorageAdapter => {
  const { $t } = useLocale();
  const { main, onDialog, onSend } = useConnection((send) => send(KEY.DEVICE));

  const device = computed(() => main.value.device);
  const ready = computed(() => Boolean(device.value.sdReady));
  const busy = computed(() => Boolean(device.value.sdBusy));
  const passive = computed(() => Boolean(device.value.sdPassive));
  const canUse = computed(() => ready.value && !busy.value && !passive.value);
  const used = computed(() => device.value.sdUsed ?? 0);
  const total = computed(() => device.value.sdTotal ?? 0);

  const disabledMessage = computed(() =>
    passive.value ? $t('sd.externalHint') : busy.value ? $t('sd.busy') : $t('sd.removed'),
  );

  const load = async (path: string[], handlers: IStorageLoadHandlers): Promise<void> => {
    const { data } = await useFetch(`/sd/list?path=${encodeURIComponent(dirPath(path))}`, {
      cache: 'no-store',
    })
      .get()
      .json();
    if (!Array.isArray(data.value)) return;

    for (const item of data.value as IStorageFile[]) {
      handlers.onFile({
        name: item.name,
        size: item.size,
        isDir: Boolean(item.isDir),
        isFile: Boolean(item.isFile),
      });
    }
  };

  const upload = async (path: string[], list: FileList): Promise<IStorageFile[] | null> => {
    if (!canUse.value) {
      onDialog({ value: true, message: disabledMessage.value });
      return null;
    }

    const { body, files } = buildUpload(path, list);

    const { data } = await useFetch('/sd', { body }).post().json();
    if (!data.value?.state) {
      onDialog({ value: true, message: $t('storage.uploadError') });
      return null;
    }

    onSend(KEY.DEVICE);
    return files;
  };

  const createFolder = async (path: string[], name: string): Promise<boolean> => {
    if (!canUse.value) {
      onDialog({ value: true, message: disabledMessage.value });
      return false;
    }

    const full = `${dirPath(path)}${name}`;
    const { data } = await useFetch(`/sd/mkdir?path=${encodeURIComponent(full)}`).post().json();
    if (!data.value?.state) {
      onDialog({ value: true, message: $t('storage.createError') });
      return false;
    }

    onSend(KEY.DEVICE);
    return true;
  };

  const move = async (from: string, to: string): Promise<boolean> => {
    if (!canUse.value) return false;

    const { data } = await useFetch(
      `/sd/rename?from=${encodeURIComponent(from)}&to=${encodeURIComponent(to)}`,
    )
      .post()
      .json();
    if (!data.value?.state) return false;

    onSend(KEY.DEVICE);
    return true;
  };

  const remove = async (path: string[], file: IStorageFile): Promise<boolean> => {
    if (!canUse.value) return false;

    const suffix = file.isDir ? '&recursive=1' : '';
    const { data } = await useFetch(`/sd?file=${encodeURIComponent(filePath(path, file))}${suffix}`)
      .delete()
      .json();
    if (!data.value?.state) {
      onDialog({ value: true, message: $t('storage.deleteError') });
      return false;
    }

    onSend(KEY.DEVICE);
    return true;
  };

  const format = async (fatType: 16 | 32 = 16): Promise<boolean> => {
    if (!canUse.value) return false;

    const { data } = await useFetch(`/sd/format?fat=${fatType}`).post().json();
    onSend(KEY.DEVICE);
    return Boolean(data.value?.state);
  };

  const formatOptions = computed<IStorageFormatOption[]>(() => {
    const fat32 = total.value >= 0x400000 * 512;
    return [
      {
        fat: 16,
        label: $t('storage.formatFat16'),
        available: !fat32,
        reason: fat32 ? $t('storage.formatFat16Unavailable') : undefined,
      },
      {
        fat: 32,
        label: $t('storage.formatFat32'),
        available: fat32,
        reason: fat32 ? undefined : $t('storage.formatFat32Unavailable'),
      },
    ];
  });

  const download = (path: string[], file: IStorageFile) => {
    createDownloadLink(`/sd?file=${encodeURIComponent(filePath(path, file))}`, file.name);
  };

  return {
    source: 'sd',
    root: 'SD',
    title: computed(() => $t('sd.title')),
    emptyText: computed(() => $t('storage.empty')),
    formatConfirm: 'sd.format',
    formatOptions,
    canUse,
    canFormat: computed(() => canUse.value),
    used,
    total,
    disabledMessage,
    dirPath,
    filePath,
    load,
    upload,
    createFolder,
    move,
    remove,
    format,
    download,
    confirmRemove: (_path, file) => (file.isDir ? 'storage.deleteDir' : 'sd.delete'),
    init(api: IStorageBrowserApi) {
      watch(
        ready,
        (value) => {
          if (value) void api.refresh();
          else api.reset();
        },
        { immediate: true },
      );
    },
  };
};
