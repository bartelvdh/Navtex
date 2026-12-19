# NAVTEX frontend

This React app uses Vite for local development and builds its static files into
`web_server/build`, the directory served by the NAVTEX web server.

From this directory:

```sh
npm install
npm run dev
```

To create the static frontend bundle:

```sh
npm run build
```

Building replaces the contents of `web_server/build`. Run `npm run lint` to
check the frontend source.
