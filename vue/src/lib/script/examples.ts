export interface BytecodeExample {
  readonly name: string;
  readonly source: string;
}

// Ready-to-compile sources for the bytecode studio. Names use the same
// lowercase format as the device script pack.
export const BYTECODE_EXAMPLES: readonly BytecodeExample[] = [
  {
    name: 'boot',
    source: `log('boot');
call('sd_card');
`,
  },
  {
    name: 'sd_card',
    source: `// SD card state: connected/disconnected on insert/remove.
log('SD', $device.sdPresent ? 'connected' : 'disconnected');

on('sd', (present) => {
  log('SD', present ? 'connected' : 'disconnected');
});
`,
  },
  {
    name: 'info',
    source: `log('info', $info.firmware, $info.totalBytes, $device.sdPresent, $device.sdFree);
`,
  },
  {
    name: 'time',
    source: `on('time', (hours, minutes) => {
  log('time', hours, minutes);
});
`,
  },
  {
    name: 'udp',
    source: `on('udp', (peer, type, size) => {
  log('udp', peer, type, size);
});
`,
  },
];
