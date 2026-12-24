import { defineConfig } from 'vite';
import react from '@vitejs/plugin-react';
import usePHP, { EPHPError }  from 'vite-plugin-php';
// https://vite.dev/config/
export default defineConfig({
  plugins: [react(),usePHP({
    entry: ['index.php','t3kProcessor.php','nam2namb.php'],
    dev: {
        errorLevels: EPHPError.ALL,
    }
  })],
  base: ""
})
