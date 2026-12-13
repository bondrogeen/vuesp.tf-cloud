import { defineStore } from 'pinia';
import { useWebSocket } from '@/stores/WebSocket';
import { KEY } from '@/generated/protocol';
import type { TKey } from '@/generated/protocol';
import { useAppStore } from './AppStore.ts';

import type { TMessage } from '@/types';
import type { IWebSocketStore, IPort, IDallas, IProgress, IMessage, IDiscovery, IInfo, IDevice, IEvent, ISettings } from '@/types';

type TMessageListener = (message: TMessage) => void;

/** Non-reactive listener registry: transport consumers subscribe here instead of the event bus. */
const messageListeners = new Set<TMessageListener>();

const initialState = (): IWebSocketStore => ({
  main: {
    ports: {},
    info: {
      id: 0,
      firmware: [],
      totalBytes: 0,
      usedBytes: 0,
      uptime: 0,
      date: 0,
      name: '',
      board: 0,
      freeHeap: 0,
      minFreeHeap: 0,
      maxBlock: 0,
      stackFree: 0,
      fragmentation: 0,
      loopLastUs: 0,
      loopMaxUs: 0,
      loopP95Us: 0,
      loopCount: 0,
      clients: 0,
      scripts: 0,
      peers: 0,
      wifi: 0,
      diagnostics: 0,
      ethernet: 0,
      ethSpeed: 0,
      ethIp: [0, 0, 0, 0],
    },
    device: {
      command: 0,
      analog: 0,
      now: 0,
      list: 0,
      message: '',
      sdReady: 0,
      sdBusy: 0,
      sdMounted: 0,
      sdCs: 0,
      sdSense: 0,
      pad: [0, 0, 0],
      sdTotal: 0,
      sdUsed: 0,
      sdFiles: 0,
      sdFree: 0,
      sdVersion: 0,
      sdPresent: 0,
      sdPassive: 0,
    },
    event: { command: 0, subCommand: 0, value1: 0, value2: 0, name: '' },
    dallas: {},
    discovery: {},
    slots: {},
  },
  settings: {
    wifiDhcp: 1,
    wifiMode: 1,
    authMode: 1,
    version: 1,
    device: 0,
    wifiIp: [],
    wifiSubnet: [],
    wifiGateway: [],
    wifiDns: [],
    wifiSsid: '',
    wifiPass: '',
    authLogin: '',
    authPass: '',
    ethEnabled: 0,
    ethDhcp: 1,
    ethIp: [],
    ethSubnet: [],
    ethGateway: [],
    ethDns: [],
    discovery: 0,
    discoveryInterval: 5,
    discoveryPort: 0,
  },
  progress: { status: 0, empty: 0, size: 0, length: 0 },
  message: { type: 0, active: 0, handler: 0, date: 0, index: 0, id: 0, len: 0, text: '' },
});

export const useWebSocketStore = defineStore('webSocketStore', {
  state: initialState,
  actions: {
    SET_SETTINGS(value: ISettings) {
      this.settings = value;
    },
    SET_PROGRESS(value: IProgress) {
      this.progress = value;
    },
    CLEAR_PROGRESS() {
      this.progress = { status: 0, empty: 0, size: 0, length: 0 };
    },
    SET_PORT(port: IPort) {
      const gpio = port.gpio.toString();
      this.main.ports[gpio] = port;
    },
    SET_DALLAS(data: IDallas) {
      const name = (data.address || []).map((i) => (i < 16 ? `0${i.toString(16)}` : i.toString(16))).join('');
      this.main.dallas[name] = data;
    },
    SET_DISCOVERY(data: IDiscovery) {
      const id = data.id.toString(16);
      this.main.discovery[id] = data;
    },
    SET_INFO(value: IInfo) {
      this.main.info = value;
    },
    SET_DEVICE(value: IDevice) {
      this.main.device = value;
    },
    SET_EVENT(value: IEvent) {
      this.main.event = value;
    },
    SET_MESSAGE(message: IMessage) {
      this.message = message;
      const { type } = message;
      if (type === 1) {
        const appStore = useAppStore();
        appStore.setNotification(message)
      }
      if (type === 2) {
        const index = message.index;
        this.main.slots[index || 0] = message;
      }
    },
    onMessage(data: TMessage) {
      const { key, object } = data;
      switch (key) {
        case KEY.SETTINGS:
          this.SET_SETTINGS(object);
          break;
        case KEY.PROGRESS:
          this.SET_PROGRESS(object);
          break;
        case KEY.PORT:
          this.SET_PORT(object);
          break;
        case KEY.DALLAS:
          this.SET_DALLAS(object);
          break;
        case KEY.DISCOVERY:
          this.SET_DISCOVERY(object);
          break;
        case KEY.MESSAGE:
          this.SET_MESSAGE(object);
          break;
        case KEY.INFO:
          this.SET_INFO(object);
          break;
        case KEY.DEVICE:
          this.SET_DEVICE(object);
          break;
        case KEY.EVENT:
          this.SET_EVENT(object);
          break;
        default:
          break;
      }
      this.notify(data);
    },
    subscribe(listener: TMessageListener): () => void {
      messageListeners.add(listener);
      return () => {
        messageListeners.delete(listener);
      };
    },
    notify(data: TMessage) {
      for (const listener of messageListeners) listener(data);
    },
    onSend(key: TKey | number, object?: object) {
      const store = useWebSocket();
      store.onSend(key, object);
    },
  },
});
