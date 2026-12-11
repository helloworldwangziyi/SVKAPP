import display from '@ohos.display';
import displaySync from '@ohos.graphics.displaySync';
import { CanvasRenderer } from '../host/CanvasRenderer';
import { FrameHost, runtimeHost } from '../host/RuntimeHost';
import { WebComponentEntry, WebComponentHost, WebComponentState } from '../host/WebComponentHost';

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
    (routeId: number, states: WebComponentState[]) => this.syncWebComponents(routeId, states),
  );
  private webRouteId: number = 0;
  private webEntries: Map<number, WebComponentEntry> = new Map();
  private frameScheduled: boolean = false;
  private areaWidth: number = 0;
  private areaHeight: number = 0;
  private activePointer: number = -1;
  private multiTouch: boolean = false;

  @State private webComponents: WebComponentEntry[] = [];

  aboutToAppear(): void {
    this.frameSync.setExpectedFrameRateRange({ min: 30, max: 120, expected: 120 });
    this.frameSync.on('frame', this.frameCallback);
    runtimeHost.create(this.frameHost, display.getDefaultDisplaySync().densityPixels);
    this.updateViewport();
    runtimeHost.resume();
  }

  onPageShow(): void {
    runtimeHost.resume();
    this.requestFrame();
  }

  onPageHide(): void {
    this.frameSync.stop();
    this.frameScheduled = false;
    runtimeHost.pause();
  }

  aboutToDisappear(): void {
    this.frameSync.off('frame', this.frameCallback);
    this.frameSync.stop();
    this.webEntries.clear();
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

  private requestFrame(): void {
    if (this.frameScheduled || !runtimeHost.hasApp()) return;
    this.frameScheduled = true;
    this.frameSync.start();
  }

  private renderFrame(): boolean {
    if (!runtimeHost.hasApp()) return false;
    this.overlayRenderer.clear(this.areaWidth, this.areaHeight);
    return runtimeHost.render(this.renderer, this.overlayRenderer, Date.now() / 1000.0);
  }

  private syncWebComponents(routeId: number, states: WebComponentState[]): void {
    if (this.webRouteId !== routeId) {
      this.webEntries.clear();
      this.webRouteId = routeId;
    }
    const next: WebComponentEntry[] = [];
    const entries: Map<number, WebComponentEntry> = new Map();
    for (const state of states) {
      let entry = this.webEntries.get(state.viewId);
      if (entry === undefined) {
        if (!state.visible) continue;
        entry = new WebComponentEntry(routeId, state);
      } else {
        entry.state = state;
      }
      entries.set(state.viewId, entry);
      next.push(entry);
    }
    this.webEntries = entries;
    if (next.length !== this.webComponents.length ||
      next.some((entry: WebComponentEntry, index: number) => entry.key !== this.webComponents[index].key)) {
      this.webComponents = next;
    }
  }

  private touch(action: number, id: number, x: number, y: number): void {
    runtimeHost.touch(action, id, x, y, Date.now() / 1000.0);
  }

  private handleTouch(event: TouchEvent): void {
    if (event.changedTouches.length === 0) return;
    const touch = event.changedTouches[0];
    const x = vp2px(touch.x);
    const y = vp2px(touch.y);
    if (event.type === TouchType.Down && event.touches.length > 1) {
      if (!this.multiTouch && this.activePointer >= 0) this.touch(3, this.activePointer, x, y);
      this.multiTouch = true;
      return;
    }
    switch (event.type) {
      case TouchType.Down:
        this.activePointer = touch.id;
        this.multiTouch = false;
        this.touch(0, touch.id, x, y);
        break;
      case TouchType.Move:
        if (!this.multiTouch && this.activePointer >= 0) this.touch(1, this.activePointer, x, y);
        break;
      case TouchType.Up:
        if (!this.multiTouch && this.activePointer >= 0) this.touch(2, this.activePointer, x, y);
        this.activePointer = -1;
        this.multiTouch = false;
        break;
      case TouchType.Cancel:
        if (this.activePointer >= 0) this.touch(3, this.activePointer, x, y);
        this.activePointer = -1;
        this.multiTouch = false;
        break;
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
        WebComponentHost({ entry: entry })
      }, (entry: WebComponentEntry) => entry.key)

      Canvas(this.overlayRenderer.context)
        .width('100%')
        .height('100%')
        .backgroundColor('#00000000')
        .hitTestBehavior(HitTestMode.Block)
        .onTouch((event: TouchEvent) => this.handleTouch(event))
        .onReady(() => this.requestFrame())
    }
    .alignContent(Alignment.TopStart)
    .width('100%')
    .height('100%')
  }
}
