import type { Channel, Severity } from './api';

const numberFormat = new Intl.NumberFormat('de-DE', {
  minimumFractionDigits: 1,
  maximumFractionDigits: 1,
});

export function formatValue(value: number | null): string {
  return value === null ? '–' : numberFormat.format(value);
}

export function formatTime(ms: number | null): string {
  if (ms === null) return '–';
  return new Date(ms).toLocaleTimeString('de-DE', { hour: '2-digit', minute: '2-digit' });
}

export function formatDateTime(ms: number | null): string {
  if (ms === null) return '–';
  return new Date(ms).toLocaleString('de-DE', {
    day: '2-digit',
    month: '2-digit',
    hour: '2-digit',
    minute: '2-digit',
  });
}

export function formatDuration(seconds: number): string {
  const d = Math.floor(seconds / 86400);
  const h = Math.floor((seconds % 86400) / 3600);
  const m = Math.floor((seconds % 3600) / 60);
  return d > 0 ? `${d} d ${h} h` : h > 0 ? `${h} h ${m} min` : `${m} min`;
}

export const severityLabel: Record<Severity, string> = {
  info: 'Info',
  warning: 'Warnung',
  critical: 'Kritisch',
};

export function channelLabel(c: Channel | undefined, fallbackId: string): string {
  return c ? `${c.name} (${c.unit})` : fallbackId;
}
