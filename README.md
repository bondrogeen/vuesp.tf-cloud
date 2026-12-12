# vuesp.tf-cloud

BTT TF Cloud V1.0: Wi-Fi SD card adapter with the local Vuesp web UI and WebDAV.

Проект собран на базе шаблона [Vuesp](https://github.com/bondrogeen/vuesp) 6.8.2: прошивка PlatformIO для ESP8266 + web UI на Vue 3 и `vuesp-components`.

## Документация

Подробное описание платы, распиновка, WebDAV, API и ограничения — в [DOCS.md](./DOCS.md).

## Интерфейс

![Главная](github/images/screen/home.webp)

![Файловый менеджер](github/images/screen/storage.webp)

## Особенности

- microSD на ESP8266, две карточки файлового менеджера — внутренняя LittleFS и карта,
  drag & drop файлов и каталогов между ними.
- WebDAV на порту 8080: карта подключается как сетевой диск в Windows, macOS и Linux.
- Загрузка и скачивание, создание каталогов, перемещение drag & drop, рекурсивное
  удаление и форматирование FAT16/FAT32.
- Дашборд: LED, дата/время, uptime, свободная память, клиенты.
- Режим принтера: шина карты освобождается, когда принтер выставляет CS.
- Pass-through **Master: host**: ESP отпускает SD-шину, и картой владеет внешний
  SPI-хост (LCD-устройство или принтер); кнопка **Master: ESP** возвращает карту ESP.
- OTA, recovery, настройки Wi-Fi, GPIO-страница с BOOT и LED.

- 🚀 Full-stack Arduino projects with web UI
- 🎨 Glass UI with light/dark themes and shared `vuesp-components@6`
- 🧠 Bytecode script studio with syntax highlighting, autocomplete and device hints
- ⚙️ YAML project configuration for board, modules, limits, pins and web UI
- 📜 Starter bytecode examples for variables, loops, arrays and button events
- 🖥️ Browser demo with a mock device — no hardware required
- 🔒 Optional HTTP Basic Authentication
- ⚡ Binary WebSocket for efficient communication
- 💾 File manager for LittleFS and optional SD card, with drag & drop and recursive delete
- 📱 Responsive design with Tailwind CSS
- 🔌 Support for ESP32, ESP32-C3 and ESP8266
- 🛠️ Development server with hot reload and mock device
- 🏗️ Automated GitHub Actions CI/CD and firmware releases

- PlatformIO env: `esp8266` (единственный)
- Плата: BTT TF Cloud V1.0 / SD Cloud V1.0, модуль ESP-12S, 4 МБ flash
- microSD: SPI, CS GPIO4, sense GPIO5, SCK GPIO14, MISO GPIO12, MOSI GPIO13
- Прошивка: `6.8.2`, web: `6.8.2`
- Конфигурация: `vuesp.config.yaml`
- Web UI: `vue/`, LittleFS, веб-сборка попадает в `data/www`

- ESP32
- ESP32-C3
- ESP32-PICO (`pico32`)
- ESP8266

## Quick Start

### For Users

1. **Clone the repository**

   ```bash
   git clone https://github.com/bondrogeen/vuesp.git
   cd vuesp
   ```

2. **Setup frontend dependencies**

   ```bash
   cd vue
   npm install
   cp .env.example .env
   # Edit .env to set VITE_IP to your device IP
   ```

3. **Start development**

   ```bash
   npm run dev
   ```

4. **Build firmware**
   ```bash
   npm run build
   ```
   Заливка: `pio run -t upload` (и `-t uploadfs` для LittleFS).

### For Developers

See [DEVELOPMENT.md](./DEVELOPMENT.md) for complete setup and development workflow.

## Project Configuration

All project settings live in [`vuesp.config.yaml`](./vuesp.config.yaml) in the repository root:

- board, firmware version and device name;
- enabled modules (`script`, `modbus`, `serial`, `discovery`, `dashboard`, `ethernet`, `storage`);
- Wi-Fi, auth and discovery defaults;
- script limits, events and external functions;
- pin overrides;
- menu, pages, dashboard card types and locales.

Edit the YAML, then regenerate:

```bash
cd vue
npm ci
npm run build-web
```

Полная сборка (генераторы + web + прошивка):

```bash
cd vue
npm run build
```

## Прошивка

```bash
cd ..
pio run -e esp8266
pio run -e esp8266 -t buildfs
```

Прошивка пишется по адресу `0x0`, LittleFS — по `0x300000`. На плате нет автосброса:
для USB-прошивки зажми **BOOT**, коротко нажми **RST**, отпусти RST и BOOT.
После сборки можно обновляться по OTA через `/update` (firmware) и `/update` с именем
`littlefs.bin` (файловая система). На этой плате OTA LittleFS нестабилен: web-сборку
надёжнее заливать через `/fs`, а прошивку — через `/update`.

## Ссылки

- [Vuesp](https://github.com/bondrogeen/vuesp)
- [Документация Vuesp](https://docs.vuesp.ru)
- [BTT TF Cloud V1.0](https://github.com/bigtreetech/BTT-SD-TF-Cloud-V1.0)
- [Альтернативная прошивка AFW](https://github.com/AlbrechtL/BTT_TF_Cloud_AFW)
