import { mount } from 'svelte';

import './app.css';
import App from './App.svelte';
import SetupPage from './components/SetupPage.svelte';
import { isSetupMode } from './lib/api';
import { app } from './lib/store.svelte';

const target = document.getElementById('app')!;
if (isSetupMode()) {
  // Im Einrichtungs-Hotspot (Handy, ohne Zugangs-Token): nur die WLAN-Einrichtung.
  mount(SetupPage, { target });
} else {
  app.start();
  mount(App, { target });
}
