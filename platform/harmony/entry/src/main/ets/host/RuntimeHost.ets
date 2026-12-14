import svkNative from 'libsvkapp.so';

import { WebComponentState } from './WebComponentHost';

export class FrameHost {
  private frameCallback: () => void;
  private syncWebCallback: (routeId: number, states: WebComponentState[]) => void;

  constructor(
    frameCallback: () => void,
    syncWebCallback: (routeId: number, states: WebComponentState[]) => void,
  ) {
    this.frameCallback = frameCallback;
    this.syncWebCallback = syncWebCallback;
  }

  requestFrame(): void {
    this.frameCallback();
  }

  syncWebViews(routeId: number, states: WebComponentState[]): void {
    this.syncWebCallback(routeId, states);
  }
}

export class RuntimeHost {
  private app: object | null = null;

  create(host: FrameHost, density: number): void {
    if (this.app === null) this.app = svkNative.create(host, density);
  }

  setViewport(width: number, height: number): void {
    if (this.app !== null) svkNative.setViewport(this.app, width, height, 0, 0, 0, 0);
  }

  touch(action: number, pointerId: number, x: number, y: number, timeSeconds: number): boolean {
    return this.app !== null && svkNative.touch(this.app, action, pointerId, x, y, timeSeconds);
  }

  webTouch(action: number, pointerId: number, x: number, y: number, time: number, hit: number): number {
    if (this.app === null) return 1;
    return svkNative.webTouch(this.app, action, pointerId, x, y, time, hit);
  }

  setWebDocumentHeight(viewId: number, height: number): void {
    if (this.app !== null) svkNative.setWebDocumentHeight(this.app, viewId, height);
  }

  render(renderer: object, overlayRenderer: object, timeSeconds: number): boolean {
    return this.app !== null && svkNative.render(this.app, renderer, overlayRenderer, timeSeconds);
  }

  handleBack(): boolean {
    return this.app !== null && svkNative.handleBack(this.app);
  }

  resume(): void {
    if (this.app !== null) svkNative.onResume(this.app);
  }

  pause(): void {
    if (this.app !== null) svkNative.onPause(this.app);
  }

  destroy(): void {
    if (this.app !== null) {
      svkNative.destroy(this.app);
      this.app = null;
    }
  }

  hasApp(): boolean {
    return this.app !== null;
  }
}

export const runtimeHost: RuntimeHost = new RuntimeHost();
