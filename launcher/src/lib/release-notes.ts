export function formatGitDate(value: string | undefined) {
  if (!value) {
    return 'Unknown';
  }

  const date = new Date(value);
  if (Number.isNaN(date.getTime())) {
    return value;
  }

  const day = date.getDate().toString().padStart(2, '0');
  const month = (date.getMonth() + 1).toString().padStart(2, '0');
  const year = date.getFullYear();
  const hour = date.getHours().toString().padStart(2, '0');
  const minute = date.getMinutes().toString().padStart(2, '0');

  return `${day}.${month}.${year} ${hour}:${minute}`;
}

export function parseChangelog(value: string | undefined) {
  const trimmed = value?.trim();

  if (!trimmed) {
    return ['No changelog provided.'];
  }

  return trimmed
    .split(/\r?\n/)
    .map((line) => line.trim())
    .filter(Boolean)
    .map((line) => line.replace(/^[-*]\s*/, '- '))
    // The launcher displays link labels as ordinary text.
    .map((line) => line.replace(/\[([^\]]+)\]\((https?:\/\/[^)\s]+)\)/g, '$1'));
}
