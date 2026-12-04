# OpenP1Bridge thumbnail

Satori renderer for the README hero image. It overlays a "Works with" row on
the empty lower part of `photos/openp1bridge.jpg`.

```bash
npm install
npm run generate   # writes ../photos/openp1bridge-thumbnail.png
npm run dev        # preview at http://localhost:3000/thumbnail.png
```

On Vercel, `GET /thumbnail.png` is served by `api/thumbnail.mjs`.
