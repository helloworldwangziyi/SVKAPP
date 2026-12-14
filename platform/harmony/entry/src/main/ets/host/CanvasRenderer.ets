import { LengthMetricsUnit } from '@kit.ArkUI';

export class CanvasRenderer {
  private settings: RenderingContextSettings = new RenderingContextSettings(true);
  readonly context: CanvasRenderingContext2D =
    new CanvasRenderingContext2D(this.settings, LengthMetricsUnit.PX);

  clear(width: number, height: number): void {
    this.context.clearRect(0, 0, width, height);
  }

  private color(value: number): string {
    const alpha = ((value >>> 24) & 0xff) / 255;
    const red = (value >>> 16) & 0xff;
    const green = (value >>> 8) & 0xff;
    const blue = value & 0xff;
    return `rgba(${red},${green},${blue},${alpha})`;
  }

  drawRect(left: number, top: number, right: number, bottom: number, color: number, radius: number): void {
    const x = (left);
    const y = (top);
    const width = (right - left);
    const height = (bottom - top);
    const r = (radius);
    this.context.fillStyle = this.color(color);
    if (r <= 0) {
      this.context.fillRect(x, y, width, height);
      return;
    }
    const corner = Math.min(r, Math.min(width, height) / 2);
    this.context.beginPath();
    this.context.moveTo(x + corner, y);
    this.context.lineTo(x + width - corner, y);
    this.context.arcTo(x + width, y, x + width, y + corner, corner);
    this.context.lineTo(x + width, y + height - corner);
    this.context.arcTo(x + width, y + height, x + width - corner, y + height, corner);
    this.context.lineTo(x + corner, y + height);
    this.context.arcTo(x, y + height, x, y + height - corner, corner);
    this.context.lineTo(x, y + corner);
    this.context.arcTo(x, y, x + corner, y, corner);
    this.context.closePath();
    this.context.fill();
  }

  drawText(left: number, top: number, right: number, bottom: number, text: string,
    color: number, textSize: number, align: number, bold: boolean): void {
    this.context.save();
    this.context.beginPath();
    this.context.rect((left), (top), (right - left), (bottom - top));
    this.context.clip();
    this.context.fillStyle = this.color(color);
    this.context.font = `${bold ? 'bold ' : ''}${textSize}px sans-serif`;
    this.context.textAlign = align === 1 ? 'center' : align === 2 ? 'right' : 'left';
    this.context.textBaseline = 'middle';
    const x = align === 1 ? (left + right) / 2 : align === 2 ? right : left;
    this.context.fillText(text, (x), ((top + bottom) / 2));
    this.context.restore();
  }

  drawLine(startX: number, startY: number, endX: number, endY: number, color: number, width: number): void {
    this.context.beginPath();
    this.context.moveTo((startX), (startY));
    this.context.lineTo((endX), (endY));
    this.context.strokeStyle = this.color(color);
    this.context.lineWidth = (width);
    this.context.stroke();
  }

  pushClip(left: number, top: number, right: number, bottom: number): void {
    this.context.save();
    this.context.beginPath();
    this.context.rect((left), (top), (right - left), (bottom - top));
    this.context.clip();
  }

  popClip(): void {
    this.context.restore();
  }

  pushTranslation(x: number, y: number): void {
    this.context.save();
    this.context.translate(x, y);
  }

  popTranslation(): void {
    this.context.restore();
  }
}
