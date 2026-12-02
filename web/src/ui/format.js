/** mm:ss for a duration in seconds (minutes may exceed 99 for very long files). */
export function formatTime(seconds) {
  if (!(seconds >= 0) || !Number.isFinite(seconds)) return '--:--';
  const total = Math.floor(seconds);
  const m = Math.floor(total / 60);
  const s = total % 60;
  return `${m < 10 ? '0' : ''}${m}:${s < 10 ? '0' : ''}${s}`;
}
