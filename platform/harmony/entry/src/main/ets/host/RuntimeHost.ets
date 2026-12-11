import svkNative from 'libsvkapp.so';

export interface WebComponentState {
  routeId: number;
  viewId: number;
  left: number;
  top: number;
  right: number;
  bottom: number;
  clipLeft: number;
  clipTop: number;
  clipRight: number;
  clipBottom: number;
  scrollY: number;
  html: string;
}

export class FrameHost {
  private frameCallback: () => void;
  private syncWebCallback: (state: WebComponentState) => void;
  private hideWebCallback: (routeId: number) => void;

  constructor(
    frameCallback: () => void,
    syncWebCallback: (state: WebComponentState) => void,
    hideWebCallback: (routeId: number) => void,
  ) {
    this.frameCallback = frameCallback;
    this.syncWebCallback = syncWebCallback;
    this.hideWebCallback = hideWebCallback;
  }

  requestFrame(): void {
    this.frameCallback();
  }

  syncWebView(state: WebComponentState): void {
    this.syncWebCallback(state);
  }

  hideWebView(routeId: number): void {
    this.hideWebCallback(routeId);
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

  touch(action: number, pointerId: number, x: number, y: number, timeSeconds: number): void {
    if (this.app !== null) svkNative.touch(this.app, action, pointerId, x, y, timeSeconds);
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
