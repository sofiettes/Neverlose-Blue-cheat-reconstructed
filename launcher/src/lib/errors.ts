export function errorMessage(error: unknown, fallback: string) {
  // Tauri serializes LauncherError as { type, message }.
  const message = error && typeof error === 'object' && 'message' in error
    ? error.message
    : error;
  const text = typeof message === 'string' ? message.trim() : '';
  return text && text !== '[object Object]' ? text : fallback;
}
