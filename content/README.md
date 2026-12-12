# Контент статьи

Каталог для статьи проекта в каталоге Vuesp.

- `vuesp.content.json` — статья проекта. Создаётся через `vuesp-create content` или `vuesp-create` при генерации нового проекта.
- `images/` — изображения статьи в WebP.
- `vuesp.json` в корне проекта должен содержать `"content": "vuesp.content.json"`.

Правила:

- изображения только WebP; PNG/JPEG конвертируются при загрузке в ЛК;
- в `vuesp.content.json` используйте `gallery` / `media-text`, а не markdown-картинки;
- относительные пути вида `content/images/board-top.webp`;
- для текущего проекта:

```bash
npx vuesp-create@latest content
```

Подробнее: `CREATING_PROJECTS.md`, раздел «Контент статьи».
