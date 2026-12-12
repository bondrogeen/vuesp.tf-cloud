// SD card state: log connected/disconnected on insert/remove.
log('SD', $device.sdPresent ? 'connected' : 'disconnected');

on('sd', (present) => {
  log('SD', present ? 'connected' : 'disconnected');
});
