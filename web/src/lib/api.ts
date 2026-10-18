// REST-Client und Typen der Destillator-API (/api/v1). Siehe docs/api.md.

export type ChannelStatus = 'unknown' | 'ok' | 'fault';
export type RelayMode = 'auto' | 'manual';
export type Severity = 'info' | 'warning' | 'critical';
export type RuleStateName = 'disabled' | 'inactive' | 'pending' | 'active' | 'fault';

export interface Channel {
  id: string;
  sensor_id: string;
  name: string;
  quantity: 'temperature' | 'pressure';
  unit: string;
  status: ChannelStatus;
  value: number | null;
  updated_at: number | null;
  error: string | null;
}

export interface Relay {
  id: string;
  name: string;
  on: boolean;
  mode: RelayMode;
  last_source: 'startup' | 'user' | 'rule' | 'control' | 'safety';
  changed_at: number | null;
}

export interface RelayAction {
  relay_id: string;
  on: boolean;
  revert_on_clear: boolean;
}

export interface Rule {
  id: string;
  name: string;
  enabled: boolean;
  channel_id: string;
  comparison: 'above' | 'below';
  threshold: number;
  hysteresis: number;
  delay_s: number;
  relay_actions: RelayAction[];
  notify: { severity: Severity; notify_on_clear: boolean } | null;
  state?: RuleStateName;
}

export interface Alarm {
  id: number;
  key: string;
  message: string;
  severity: Severity;
  active: boolean;
  raised_at: number;
  cleared_at: number | null;
  acked_at: number | null;
}

export interface Snapshot {
  channels: Channel[];
  relays: Relay[];
  rules: Rule[];
  alarms: Alarm[];
}

export interface SystemInfo {
  version: string;
  hostname: string;
  uptime_s: number;
  hal_backend: 'hardware' | 'mock';
  cpu_temperature: number | null;
  notifications: 'ntfy' | 'none';
}

export interface TokenInfo {
  id: number;
  name: string;
  created_at: number;
  last_used_at: number | null;
  token?: string;
}

export interface NetworkStatus {
  wifi: {
    available: boolean;
    connected: boolean;
    ssid: string | null;
    signal: number | null;
    ip: string | null;
  };
  ethernet: { connected: boolean; ip: string | null };
  ap_active: boolean;
}

export interface Status {
  time: { synchronized: boolean; source: 'ntp' | 'rtc' | 'local'; rtc_present: boolean };
  network: NetworkStatus;
  ap: { enabled: boolean; active: boolean; ssid: string };
  last_connect: { ssid: string; ok: boolean; message: string; at: number } | null;
}

export interface AccessPoint {
  enabled: boolean;
  active: boolean;
  ssid: string;
  password: string;
  address: string;
}

/** Antwort auf „Verbinden“: sofort verbunden oder (aus dem Hotspot heraus) im Hintergrund. */
export type ConnectResponse = NetworkStatus | { pending: true; ssid: string };

export interface WifiNetwork {
  ssid: string;
  signal: number;
  secured: boolean;
  supported: boolean;
  active: boolean;
  known: boolean;
}

/** Zeitreihe: [ts, avg, min, max] */
export type HistoryPoint = [number, number, number, number];

export type WsMessage =
  | { type: 'snapshot'; data: Snapshot }
  | { type: 'channel'; data: Channel }
  | { type: 'relay'; data: Relay }
  | { type: 'alarm'; data: Alarm }
  | { type: 'rule_state'; data: { id: string; state: RuleStateName | 'deleted' } };

export class ApiError extends Error {
  constructor(
    readonly status: number,
    message: string,
  ) {
    super(message);
  }
}

const TOKEN_KEY = 'destillator.token';

const THEME_KEY = 'destillator.theme';
const KIOSK_KEY = 'destillator.kiosk';

/** Läuft die Oberfläche auf dem Touch-Display (Bildschirmtastatur nötig)? */
export function isKiosk(): boolean {
  try {
    return localStorage.getItem(KIOSK_KEY) === '1';
  } catch {
    return false;
  }
}

/**
 * Parameter aus dem URL-Fragment übernehmen (z.B. vom Kiosk-Start):
 * ``#token=…`` (Zugangs-Token) und ``theme=dark|light`` (feste Farbgebung).
 */
export function initFromHash(): void {
  const params = new URLSearchParams(location.hash.replace(/^#/, ''));
  const token = params.get('token');
  const theme = params.get('theme');
  const kiosk = params.get('kiosk');
  try {
    if (kiosk !== null) localStorage.setItem(KIOSK_KEY, kiosk === '1' ? '1' : '0');
    if (theme === 'dark' || theme === 'light') localStorage.setItem(THEME_KEY, theme);
    const stored = localStorage.getItem(THEME_KEY);
    if (stored) document.documentElement.dataset.theme = stored;
  } catch {
    if (theme) document.documentElement.dataset.theme = theme;
  }
  if (token) {
    setToken(token);
  }
  if (token || theme || kiosk !== null) {
    history.replaceState(null, '', location.pathname + location.search);
  }
}

export function getToken(): string | null {
  try {
    return localStorage.getItem(TOKEN_KEY);
  } catch {
    return null;
  }
}

export function setToken(token: string | null): void {
  try {
    if (token) localStorage.setItem(TOKEN_KEY, token);
    else localStorage.removeItem(TOKEN_KEY);
  } catch {
    // Speicher nicht verfügbar (privater Modus) – Token gilt dann nur für diese Sitzung.
  }
}

async function request<T>(method: string, path: string, body?: unknown): Promise<T> {
  const headers: Record<string, string> = {};
  const token = getToken();
  if (token) headers.Authorization = `Bearer ${token}`;
  if (body !== undefined) headers['Content-Type'] = 'application/json';
  const res = await fetch(`/api/v1${path}`, {
    method,
    headers,
    body: body === undefined ? undefined : JSON.stringify(body),
  });
  const data: unknown = res.headers.get('content-type')?.includes('json') ? await res.json() : null;
  if (!res.ok) {
    const msg = (data as { error?: string } | null)?.error ?? res.statusText;
    throw new ApiError(res.status, msg);
  }
  return data as T;
}

export const api = {
  state: () => request<Snapshot>('GET', '/state'),
  system: () => request<SystemInfo>('GET', '/system'),
  renameChannel: (id: string, name: string) =>
    request<Channel>('PATCH', `/channels/${encodeURIComponent(id)}`, { name }),
  history: (id: string, from: number, to: number, points = 400) =>
    request<{ points: HistoryPoint[] }>(
      'GET',
      `/channels/${encodeURIComponent(id)}/history?from=${from}&to=${to}&points=${points}`,
    ),
  setRelay: (id: string, on: boolean) => request<Relay>('PUT', `/relays/${id}/state`, { on }),
  setRelayMode: (id: string, mode: RelayMode) =>
    request<Relay>('PUT', `/relays/${id}/mode`, { mode }),
  renameRelay: (id: string, name: string) => request<Relay>('PATCH', `/relays/${id}`, { name }),
  createRule: (rule: Omit<Rule, 'id' | 'state'>) => request<Rule>('POST', '/rules', rule),
  updateRule: (rule: Rule) => request<Rule>('PUT', `/rules/${rule.id}`, rule),
  deleteRule: (id: string) => request<unknown>('DELETE', `/rules/${id}`),
  alarms: () => request<Alarm[]>('GET', '/alarms'),
  ackAlarm: (id: number) => request<unknown>('POST', `/alarms/${id}/ack`),
  testNotification: () => request<unknown>('POST', '/notifications/test'),
  tokens: () => request<TokenInfo[]>('GET', '/tokens'),
  createToken: (name: string) => request<TokenInfo>('POST', '/tokens', { name }),
  revokeToken: (id: number) => request<unknown>('DELETE', `/tokens/${id}`),
  status: () => request<Status>('GET', '/status'),
  wifiNetworks: (rescan: boolean) =>
    request<WifiNetwork[]>('GET', `/network/wifi${rescan ? '?rescan=1' : ''}`),
  wifiConnect: (ssid: string, password: string) =>
    request<ConnectResponse>('POST', '/network/wifi/connect', { ssid, password }),
  accessPoint: () => request<AccessPoint>('GET', '/network/ap'),
  setAccessPoint: (active: boolean) =>
    request<NetworkStatus>('POST', '/network/ap', { active }),
  wifiForget: (ssid: string) => request<NetworkStatus>('POST', '/network/wifi/forget', { ssid }),
};

/** Läuft die Seite im Einrichtungs-Hotspot (Handy ohne Zugangs-Token)? */
export function isSetupMode(): boolean {
  return location.hostname === '10.42.0.1' || location.hash.startsWith('#/setup');
}

/** Zeitstempel des letzten Verbindungsergebnisses (vor einem neuen Versuch merken). */
export async function lastConnectAt(): Promise<number | null> {
  try {
    return (await api.status()).last_connect?.at ?? null;
  } catch {
    return null;
  }
}

/**
 * Wartet nach einem „Verbinden“ im Hintergrund auf ein neues Ergebnis (Status.last_connect).
 * ``previousAt`` ist der Stand vor dem Versuch – so ist der Vergleich unabhängig von der
 * (ohne NTP evtl. falschen) Uhr. Liefert null bei Zeitüberschreitung.
 */
export async function waitForConnectResult(
  ssid: string,
  previousAt: number | null,
  timeoutMs = 90_000,
): Promise<NonNullable<Status['last_connect']> | null> {
  const end = Date.now() + timeoutMs;
  while (Date.now() < end) {
    await new Promise((r) => setTimeout(r, 2000));
    try {
      const last = (await api.status()).last_connect;
      if (last && last.ssid === ssid && last.at !== previousAt) {
        return last;
      }
    } catch {
      // während des Umschaltens ist der Server kurz nicht erreichbar
    }
  }
  return null;
}

export function websocketUrl(): string {
  const proto = location.protocol === 'https:' ? 'wss' : 'ws';
  const token = getToken();
  const query = token ? `?token=${encodeURIComponent(token)}` : '';
  return `${proto}://${location.host}/api/v1/ws${query}`;
}
