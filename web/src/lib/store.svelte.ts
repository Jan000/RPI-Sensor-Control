// Zentraler Anwendungszustand: Snapshot + Live-Updates über WebSocket.

import {
  ApiError,
  api,
  initFromHash,
  setToken,
  websocketUrl,
  type Alarm,
  type Channel,
  type Relay,
  type Status,
  type Rule,
  type WsMessage,
} from './api';

export type View = 'overview' | 'history' | 'rules' | 'settings';
const VIEWS: readonly View[] = ['overview', 'history', 'rules', 'settings'];

function viewFromHash(): View {
  const v = location.hash.replace(/^#\/?/, '') as View;
  return VIEWS.includes(v) ? v : 'overview';
}

class AppState {
  view = $state<View>('overview');
  connected = $state(false);
  needsLogin = $state(false);
  channels = $state<Channel[]>([]);
  relays = $state<Relay[]>([]);
  rules = $state<Rule[]>([]);
  alarms = $state<Alarm[]>([]);
  toast = $state<{ text: string; error: boolean } | null>(null);
  /** Uhrzeit-Quelle und Netzwerk (Kopfzeile), alle 10 s aktualisiert. */
  status = $state<Status | null>(null);
  wifiDialogOpen = $state(false);

  /** Letzte Messwerte je Kanal (für Mini-Verläufe), max. 10 min. */
  trend = $state<Record<string, number[]>>({});

  #socket: WebSocket | null = null;
  #retry = 1000;
  #toastTimer: ReturnType<typeof setTimeout> | undefined;

  start(): void {
    initFromHash();
    this.view = viewFromHash();
    window.addEventListener('hashchange', () => (this.view = viewFromHash()));
    void this.#load();
  }

  navigate(view: View): void {
    location.hash = `/${view}`;
  }

  login(token: string): void {
    setToken(token.trim());
    this.needsLogin = false;
    void this.#load();
  }

  logout(): void {
    setToken(null);
    this.#socket?.close();
    this.needsLogin = true;
  }

  notify(text: string, error = false): void {
    this.toast = { text, error };
    clearTimeout(this.#toastTimer);
    this.#toastTimer = setTimeout(() => (this.toast = null), error ? 6000 : 2500);
  }

  /** Führt eine API-Aktion aus und zeigt Fehler als Hinweis an. */
  async run<T>(action: () => Promise<T>, success?: string): Promise<T | undefined> {
    try {
      const result = await action();
      if (success) this.notify(success);
      return result;
    } catch (e) {
      this.#handleError(e);
      return undefined;
    }
  }

  channel(id: string): Channel | undefined {
    return this.channels.find((c) => c.id === id);
  }

  relay(id: string): Relay | undefined {
    return this.relays.find((r) => r.id === id);
  }

  upsertRule(rule: Rule): void {
    const i = this.rules.findIndex((r) => r.id === rule.id);
    if (i >= 0) this.rules[i] = rule;
    else this.rules.push(rule);
  }

  async #load(): Promise<void> {
    try {
      this.#apply(await api.state());
      this.#connect();
      this.#pollStatus();
    } catch (e) {
      this.#handleError(e);
      if (!(e instanceof ApiError && e.status === 401)) {
        setTimeout(() => void this.#load(), 3000);
      }
    }
  }

  #connect(): void {
    this.#socket?.close();
    const ws = new WebSocket(websocketUrl());
    this.#socket = ws;
    ws.onopen = () => {
      this.connected = true;
      this.#retry = 1000;
    };
    ws.onmessage = (ev: MessageEvent<string>) => this.#onMessage(JSON.parse(ev.data) as WsMessage);
    ws.onclose = () => {
      if (this.#socket !== ws) return;
      this.connected = false;
      if (this.needsLogin) return;
      // Exponentielles Backoff bis 15 s; Snapshot kommt nach Reconnect automatisch.
      setTimeout(() => this.#connect(), this.#retry);
      this.#retry = Math.min(this.#retry * 2, 15000);
    };
  }

  #apply(s: { channels: Channel[]; relays: Relay[]; rules: Rule[]; alarms: Alarm[] }): void {
    this.channels = s.channels;
    this.relays = s.relays;
    this.rules = s.rules;
    this.alarms = s.alarms;
    for (const c of s.channels) this.#pushTrend(c);
  }

  #onMessage(msg: WsMessage): void {
    switch (msg.type) {
      case 'snapshot':
        this.#apply(msg.data);
        break;
      case 'channel': {
        const i = this.channels.findIndex((c) => c.id === msg.data.id);
        if (i >= 0) this.channels[i] = msg.data;
        this.#pushTrend(msg.data);
        break;
      }
      case 'relay': {
        const i = this.relays.findIndex((r) => r.id === msg.data.id);
        if (i >= 0) this.relays[i] = msg.data;
        break;
      }
      case 'alarm': {
        const others = this.alarms.filter((a) => a.id !== msg.data.id);
        this.alarms = msg.data.active ? [msg.data, ...others] : others;
        break;
      }
      case 'rule_state': {
        if (msg.data.state === 'deleted') {
          this.rules = this.rules.filter((r) => r.id !== msg.data.id);
        } else {
          const rule = this.rules.find((r) => r.id === msg.data.id);
          if (rule) rule.state = msg.data.state;
          else void this.#refreshRules(); // von anderem Gerät angelegt
        }
        break;
      }
    }
  }

  #statusTimer: ReturnType<typeof setInterval> | undefined;

  /** Status sofort neu laden (z.B. nach WLAN-Änderungen). */
  async refreshStatus(): Promise<void> {
    try {
      this.status = await api.status();
    } catch {
      // Verbindungsfehler zeigt bereits der WebSocket-Indikator
    }
  }

  #pollStatus(): void {
    clearInterval(this.#statusTimer);
    void this.refreshStatus();
    this.#statusTimer = setInterval(() => void this.refreshStatus(), 10_000);
  }

  async #refreshRules(): Promise<void> {
    const state = await this.run(() => api.state());
    if (state) this.rules = state.rules;
  }

  #pushTrend(c: Channel): void {
    if (c.value === null) return;
    const series = this.trend[c.id] ?? [];
    series.push(c.value);
    if (series.length > 600) series.splice(0, series.length - 600);
    this.trend[c.id] = series;
  }

  #handleError(e: unknown): void {
    if (e instanceof ApiError && e.status === 401) {
      this.needsLogin = true;
      return;
    }
    this.notify(e instanceof Error ? e.message : 'Unbekannter Fehler', true);
  }
}

export const app = new AppState();
