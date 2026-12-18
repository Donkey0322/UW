# GrassVIO project website

English research site for UW–Madison CS 566. [grassvio.donkeylee.com](https://grassvio.donkeylee.com/) serves this Vite app at the domain root. Hash routes support direct links without server-side rewrites.

Verified Node: **22.22.3** (engines: `>=22.12.0`). This machine’s default `node` may still be 20; use nvm before install and build.

```bash
cd cs566/project/page
nvm use        # reads .nvmrc → 22.22.3
node --version # expect v22.22.3
npm ci
npm run dev
```

Open [http://localhost:5173/](http://localhost:5173/). Hash examples:

- Overview: `/#/`
- Pipeline: `/#/pipeline`
- Features, PnP: `/#/results/features?section=pnp`

```bash
npm run typecheck
npm run build
node scripts/check-dist.mjs
npm run preview
```

Preview at [localhost:4173](http://localhost:4173/).

## Production

The UW workflow `.github/workflows/grassvio.yml` runs on changes to `cs566/project/page/**` or the workflow itself. Pull requests run checks only. A push to `main` or a manual run on `main` publishes the checked build. A separate runner receives only `dist/`, writes the Vercel Build Output API v3 config, then verifies the live HTML and wind data. There is no direct Git integration with Vercel.

The standalone Vercel project is `grassvio`. The repository variables `GRASSVIO_VERCEL_ORG_ID` and `GRASSVIO_VERCEL_PROJECT_ID` identify it. To rotate credentials, replace the Actions secret `GRASSVIO_VERCEL_TOKEN` with a token scoped to this project, run the workflow on main and verify the live URL before retiring the previous token. Keep credentials out of Vite variables, artifacts and logs.

After a change, reload [the wind replay](https://grassvio.donkeylee.com/#/results/wind?section=explore), play a video, open a PDF in Resources and load the trajectory point cloud. Roll back by reverting the offending site change on main or promoting a previous working deployment in the grassvio project.

## Public research data

The OpenVINS adapter note at `public/docs/openvins.txt` is the plain-text copy of `integrations/openvins/README.md` at research baseline `af8aaea`.

Homepage stills are JPEG posters of native 640×480 RealSense RGB frames. Regenerated tables, figures, videos, and PDFs live in `public/data`, `public/media`, and `public/docs`. `public/data/sources.json` is the manifest: repo-relative sources, SHA-256, units, and the checks for BFM yaw/z, HOG 1/450, and SIFT pose success.

The site build does not read `out/` or `references/`. To refresh the public files from those local trees:

```bash
cd page
../.venv/bin/python scripts/export_site_data.py
```

That script refuses to finish if the locked descriptor, wind, and walk numbers do not match the source tables. The wind replay table is `public/data/wind-replay.json`, with the same frames in `public/data/wind-replay.csv`. Real-clip jump times are in `public/data/wind-handheld.json`. The `20261119_073137` samples are `public/data/trajectory-series-20261119.json` and `.csv`. The wind page’s match sketch is an illustrative canvas on `hero-still.jpg`; it does not read or change the replay tables. The trajectory page can open `structure_world.ply` in a lazy-loaded Three.js viewer. The registered map and the PLY download stay on the page when that viewer is closed or WebGL is unavailable.
