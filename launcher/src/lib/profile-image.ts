// Keep image conversion independent of component state and rendering.
export async function roundedAvatarPng(file: File) {
  const source = await fileToDataUrl(file);
  const image = await loadImage(source);
  const size = 256;
  const canvas = document.createElement('canvas');
  canvas.width = size;
  canvas.height = size;
  const context = canvas.getContext('2d');
  if (!context) {
    throw new Error('Could not prepare profile image.');
  }

  const edge = Math.min(image.naturalWidth, image.naturalHeight);
  const sx = (image.naturalWidth - edge) / 2;
  const sy = (image.naturalHeight - edge) / 2;
  context.clearRect(0, 0, size, size);
  context.save();
  context.beginPath();
  context.arc(size / 2, size / 2, size / 2, 0, Math.PI * 2);
  context.clip();
  context.drawImage(image, sx, sy, edge, edge, 0, 0, size, size);
  context.restore();

  const dataUrl = canvas.toDataURL('image/png');
  const response = await fetch(dataUrl);
  const bytes = new Uint8Array(await response.arrayBuffer());
  return { bytes, dataUrl };
}

function loadImage(src: string) {
  return new Promise<HTMLImageElement>((resolve, reject) => {
    const image = new Image();
    image.onload = () => resolve(image);
    image.onerror = () => reject(new Error('Could not load profile image.'));
    image.src = src;
  });
}

function fileToDataUrl(file: File) {
  return new Promise<string>((resolve, reject) => {
    const reader = new FileReader();
    reader.onload = () => resolve(String(reader.result ?? ''));
    reader.onerror = () => reject(reader.error);
    reader.readAsDataURL(file);
  });
}
