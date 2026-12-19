# NAVTEX frontend

This React app uses Vite to build static files into `web_server/build`, the
directory served by the NAVTEX web server. Build on a development machine, then
deploy those static files with the NAVTEX web server to the Raspberry Pi. Node
and npm are not needed on the Pi.

From this directory:

```sh
npm install
npm run dev
```

For optional local development with live messages and configuration, run a
NAVTEX web server on port `8080`; Vite forwards API requests to it. This proxy
is used only by the development server. The production build makes
same-origin API requests to the web server on the Pi.

To create the static frontend bundle:

```sh
npm run build
```

Building replaces the contents of `web_server/build`. Run `npm run lint` to
check the frontend source.
