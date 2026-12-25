import react from '@vitejs/plugin-react'
import { defineConfig } from 'vite'

// https://vite.dev/config/
export default defineConfig({
  plugins: [react()],
  base: './',
  build: {
    outDir: '../build',
    emptyOutDir: true,
  },
  server: {
    proxy: {
      '/messagelist': 'http://localhost:8080',
      '/messagetext': 'http://localhost:8080',
      '/config': 'http://localhost:8080',
      '/devices': 'http://localhost:8080',
      '/saveconfig': 'http://localhost:8080',
    },
  },
})
