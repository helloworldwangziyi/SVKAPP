import display from '@ohos.display';
import displaySync from '@ohos.graphics.displaySync';
import measure from '@ohos.measure';
import { CanvasRenderer } from '../host/CanvasRenderer';
import { FrameHost, runtimeHost } from '../host/RuntimeHost';
import { WebComponentEntry, WebComponentHost, WebComponentState, WebHit, WebInputMode } from '../host/WebComponentHost';

@Entry
@Component
struct Index {
  private renderer: CanvasRenderer = new CanvasRenderer();
  private overlayRenderer: CanvasRenderer = new CanvasRenderer();
  private frameSync: displaySync.DisplaySync = displaySync.create();
  private frameCallback: (info: displaySync.IntervalInfo) => void = () => {
    if (!this.renderFrame()) {
      this.frameSync.stop();
      this.frameScheduled = false;
    }
  };
  private frameHost: FrameHost = new FrameHost(
    () => this.requestFrame(),
    (states: WebComponentState[]) => this.syncWebComponents(states),
    (text: string, textSize: number, bold: boolean) => this.measureText(text, textSize, bold),
  );
  private webEntries: Map<string, WebComponentEntry> = new Map();
  private frameScheduled: boolean = false;
  private pageActive: boolean = false;
  private areaWidth: number = 0;
  private areaHeight: number = 0;
  private activePointer: number = -1;
  private webTouch: WebComponentEntry | null = null;
  private touchEpoch: number = 0;
  private pendingWebReady: Map<number, number> = new Map();

  @State private webComponents: WebComponentEntry[] = [];

  aboutToAppear(): void {
    this.pageActive = true;
    this.frameSync.setExpectedFrameRateRange({ min: 30, max: 120, expected: 120 });
    this.frameSync.on('frame', this.frameCallback);
    runtimeHost.create(this.frameHost, display.getDefaultDisplaySync().densityPixels);
    this.updateViewport();
    runtimeHost.resume();
  }

  onPageShow(): void {
    this.pageActive = true;
    runtimeHost.resume();
    this.requestFrame();
  }

  onPageHide(): void {
    this.pageActive = false;
    this.activePointer = -1;
    this.webTouch = null;
    this.frameSync.stop();
    this.frameScheduled = false;
    runtimeHost.pause();
  }

  aboutToDisappear(): void {
    this.pageActive = false;
    this.frameSync.off('frame', this.frameCallback);
    this.frameSync.stop();
    this.webEntries.clear();
    this.pendingWebReady.clear();
    this.webComponents = [];
    runtimeHost.destroy();
  }

  onBackPress(): boolean {
    return runtimeHost.handleBack();
  }

  private updateViewport(): void {
    if (this.areaWidth > 0 && this.areaHeight > 0) {
      runtimeHost.setViewport(this.areaWidth, this.areaHeight);
    }
  }

  private measureText(text: string, textSize: number, bold: boolean): number {
    try {
      return vp2px(measure.measureText({
        textContent: text,
        fontSize: px2vp(textSize),
        fontWeight: bold ? FontWeight.Bold : FontWeight.Regular,
        maxLines: 1,
      }));
    } catch (error) {
      console.error(`SVKApp text measure failed: ${JSON.stringify(error)}`);
      return Number.NaN;
    }
  }

  private requestFrame(): void {
    if (!this.pageActive || this.frameScheduled || !runtimeHost.hasApp()) return;
    this.frameScheduled = true;
    this.frameSync.start();
  }

  private renderFrame(): boolean {
    if (!this.pageActive || !runtimeHost.hasApp()) return false;
    this.overlayRenderer.clear(this.areaWidth, this.areaHeight);
    return runtimeHost.render(this.renderer, this.overlayRenderer, Date.now() / 1000.0);
  }

  private syncWebComponents(states: WebComponentState[]): void {
    const next: WebComponentEntry[] = [];
    const entries: Map<string, WebComponentEntry> = new Map();
    for (const state of states) {
      const key = `${state.routeId}:${state.viewId}`;
      let entry = this.webEntries.get(key);
      if (entry === undefined) {
        if (!state.visible && !state.preload) continue;
        entry = new WebComponentEntry(state.routeId, state);
        if (state.transitionPreload) {
          this.pendingWebReady.set(state.routeId, (this.pendingWebReady.get(state.routeId) ?? 0) + 1);
        }
      } else {
        const scrollChanged = entry.interaction.scrollY !== state.scrollY;
        entry.interaction.scrollY = state.scrollY;
        if (this.sameWebFrame(entry.state, state)) {
          if (scrollChanged) entry.interaction.scrollListener(state.scrollY);
        } else {
          entry.state = state;
        }
      }
      entries.set(key, entry);
      next.push(entry);
    }
    this.webEntries = entries;
    if (next.length !== this.webComponents.length ||
      next.some((entry: WebComponentEntry, index: number) => entry.key !== this.webComponents[index].key)) {
      this.webComponents = next;
    }
  }

  private sameWebFrame(current: WebComponentState, next: WebComponentState): boolean {
    return current.routeId === next.routeId && current.left === next.left && current.top === next.top &&
      current.width === next.width && current.height === next.height &&
      current.clipLeft === next.clipLeft && current.clipTop === next.clipTop &&
      current.clipRight === next.clipRight && current.clipBottom === next.clipBottom &&
      current.visible === next.visible && current.fitContent === next.fitContent &&
      current.inputMode === next.inputMode && current.inputEnabled === next.inputEnabled &&
      current.preload === next.preload &&
      current.transitionPreload === next.transitionPreload &&
      current.background === next.background &&
      current.html === next.html && current.url === next.url;
  }

  private findWebEntry(x: number, y: number): WebComponentEntry | null {
    for (let index = this.webComponents.length - 1; index >= 0; --index) {
      const entry = this.webComponents[index];
      const state = entry.state;
      if (state.visible && !state.preload && x >= state.left && x < state.left + state.width &&
        y >= state.top && y < state.top + state.height &&
        x >= state.clipLeft && x < state.clipRight && y >= state.clipTop && y < state.clipBottom) {
        return entry;
      }
    }
    return null;
  }

  private onWebHostReady(routeId: number): void {
    const pending = this.pendingWebReady.get(routeId) ?? 0;
    if (pending <= 0) return;
    if (pending === 1) {
      this.pendingWebReady.delete(routeId);
      runtimeHost.webViewsPrepared(routeId);
    } else {
      this.pendingWebReady.set(routeId, pending - 1);
    }
  }

  private interceptTouch(event: TouchEvent): HitTestMode {
    if (this.activePointer >= 0 || event.changedTouches.length === 0) return HitTestMode.Block;
    const touch = event.changedTouches[0];
    const entry = this.findWebEntry(vp2px(touch.x), vp2px(touch.y));
    if (entry === null || !entry.state.inputEnabled || entry.state.inputMode === WebInputMode.Scene) {
      return HitTestMode.Block;
    }
    // 固定的全屏层与 Web 同时收到候选序列。移动中的 Web 局部坐标不能用于计算拖动。
    return entry.state.inputMode === WebInputMode.Coordinated ? HitTestMode.Transparent : HitTestMode.None;
  }

  private handleTouch(event: TouchEvent): void {
    const down = event.type === TouchType.Down;
    const sampleTime = event.timestamp / 1e9;
    if (down && event.touches.length === 1) {
      const touch = event.changedTouches[0];
      if (!touch) return;
      this.activePointer = touch.id;
      // 输入用原始采样间隔计算速度，只在 Down 对齐动画帧使用的秒时钟。
      this.touchEpoch = Date.now() / 1000 - sampleTime;
      const entry = this.findWebEntry(vp2px(touch.x), vp2px(touch.y));
      this.webTouch = entry !== null && entry.state.inputEnabled &&
        entry.state.inputMode === WebInputMode.Coordinated ? entry : null;
      if (this.webTouch !== null) this.webTouch.interaction.hit = WebHit.Unknown;
    }
    if (this.activePointer < 0) return;
    const cancel = event.type === TouchType.Cancel || event.touches.length > 1;
    const touch = event.changedTouches.find((sample: TouchObject) => sample.id === this.activePointer);
    if (!touch && !cancel) return;
    let action = 3;
    if (!cancel) {
      if (down) action = 0;
      else if (event.type === TouchType.Move) action = 1;
      else if (event.type === TouchType.Up) action = 2;
    }
    const x = touch ? vp2px(touch.x) : 0;
    const y = touch ? vp2px(touch.y) : 0;
    const time = this.touchEpoch + sampleTime;
    if (this.webTouch !== null) {
      const interaction = this.webTouch.interaction;
      interaction.owner = runtimeHost.webTouch(action, this.activePointer, x, y, time, interaction.hit);
    } else {
      runtimeHost.touch(action, this.activePointer, x, y, time);
    }
    if (action === 2 || action === 3) {
      this.activePointer = -1;
      this.webTouch = null;
    }
  }

  build() {
    Stack() {
      Canvas(this.renderer.context)
        .width('100%')
        .height('100%')
        .onReady(() => {
          runtimeHost.create(this.frameHost, display.getDefaultDisplaySync().densityPixels);
          this.updateViewport();
          this.requestFrame();
        })
        .onAreaChange((oldArea: Area, newArea: Area) => {
          this.areaWidth = vp2px(newArea.width as number);
          this.areaHeight = vp2px(newArea.height as number);
          this.updateViewport();
        })

      ForEach(this.webComponents, (entry: WebComponentEntry) => {
        WebComponentHost({
          entry: entry,
          onDocumentHeight: (routeId: number, viewId: number, height: number) =>
            runtimeHost.setWebDocumentHeight(routeId, viewId, height),
          onReady: (routeId: number) => this.onWebHostReady(routeId),
        })
      }, (entry: WebComponentEntry) => entry.key)

      Canvas(this.overlayRenderer.context)
        .width('100%')
        .height('100%')
        .backgroundColor('#00000000')
        .onTouchIntercept((event: TouchEvent) => this.interceptTouch(event))
        .onTouch((event: TouchEvent) => this.handleTouch(event))
        .onReady(() => this.requestFrame())
    }
    .alignContent(Alignment.TopStart)
    .width('100%')
    .height('100%')
  }
}
