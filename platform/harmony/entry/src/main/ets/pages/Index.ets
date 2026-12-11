import display from '@ohos.display';
import displaySync from '@ohos.graphics.displaySync';
import webview from '@ohos.web.webview';
import { CanvasRenderer } from '../host/CanvasRenderer';
import { FrameHost, runtimeHost, WebComponentState } from '../host/RuntimeHost';

@Entry
@Component
struct Index {
  private renderer: CanvasRenderer = new CanvasRenderer();
  private overlayRenderer: CanvasRenderer = new CanvasRenderer();
  private frameSync: displaySync.DisplaySync = displaySync.create();
  private frameCallback: (info: displaySync.IntervalInfo) => void = () => {
    this.frameSync.stop();
    this.frameScheduled = false;
    this.renderFrame();
  };
  private frameHost: FrameHost = new FrameHost(
    () => this.requestFrame(),
    (state: WebComponentState) => this.syncWebComponent(state),
    (routeId: number) => this.hideWebComponent(routeId),
  );
  private webController: webview.WebviewController = new webview.WebviewController();
  private webHtml: string = '';
  private loadedHtml: string = '';
  private webRouteId: number = 0;
  private webViewId: number = 0;
  private webControllerAttached: boolean = false;
  private lastAppliedScrollY: number = -1;
  private frameScheduled: boolean = false;
  private areaWidth: number = 0;
  private areaHeight: number = 0;
  private activePointer: number = -1;
  private multiTouch: boolean = false;

  @State private webCreated: boolean = false;
  @State private webVisible: boolean = false;
  @State private webLeft: number = 0;
  @State private webTop: number = 0;
  @State private webRight: number = 0;
  @State private webBottom: number = 0;
  @State private webClipLeft: number = 0;
  @State private webClipTop: number = 0;
  @State private webClipRight: number = 0;
  @State private webClipBottom: number = 0;
  @State private webScrollY: number = 0;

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
    this.webCreated = false;
    this.webVisible = false;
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

  private renderFrame(): void {
    if (!runtimeHost.hasApp()) return;
    this.overlayRenderer.clear(this.areaWidth, this.areaHeight);
    const needsFrame = runtimeHost.render(this.renderer, this.overlayRenderer, Date.now() / 1000.0);
    if (needsFrame) this.requestFrame();
  }

  private syncWebComponent(state: WebComponentState): void {
    if (this.webRouteId !== state.routeId || this.webViewId !== state.viewId) {
      this.loadedHtml = '';
      this.lastAppliedScrollY = -1;
      this.webControllerAttached = false;
      this.webRouteId = state.routeId;
      this.webViewId = state.viewId;
    }
    if (this.webHtml !== state.html) this.webHtml = state.html;
    this.webLeft = state.left;
    this.webTop = state.top;
    this.webRight = state.right;
    this.webBottom = state.bottom;
    this.webClipLeft = state.clipLeft;
    this.webClipTop = state.clipTop;
    this.webClipRight = state.clipRight;
    this.webClipBottom = state.clipBottom;
    this.webScrollY = state.scrollY;
    this.webCreated = true;
    this.webVisible = true;
    this.updateWebContent();
  }

  private hideWebComponent(routeId: number): void {
    if (this.webRouteId !== routeId) {
      this.webRouteId = routeId;
      this.webViewId = 0;
      this.webCreated = false;
      this.webControllerAttached = false;
      this.loadedHtml = '';
      this.lastAppliedScrollY = -1;
    }
    this.webVisible = false;
  }

  private updateWebContent(): void {
    if (!this.webVisible || !this.webControllerAttached || this.webHtml.length === 0) return;
    try {
      if (this.loadedHtml !== this.webHtml) {
        console.info(`SVKApp Web loadData length=${this.webHtml.length}`);
        // 空占位避免 HTML 中的 # 颜色值被鸿蒙当作 URL 片段解析。
        this.webController.loadData(this.webHtml, 'text/html', 'UTF-8', ' ', ' ');
        this.loadedHtml = this.webHtml;
        this.lastAppliedScrollY = -1;
      }
      if (Math.abs(this.lastAppliedScrollY - this.webScrollY) > 0.5) {
        this.webController.scrollTo(0, px2vp(this.webScrollY), 0);
        this.lastAppliedScrollY = this.webScrollY;
      }
    } catch (error) {
      console.error(`SVKApp Web update failed: ${JSON.stringify(error)}`);
    }
  }

  private touch(action: number, id: number, x: number, y: number): void {
    runtimeHost.touch(action, id, x, y, Date.now() / 1000.0);
  }

  private handleTouch(event: TouchEvent, offsetX: number = 0, offsetY: number = 0): void {
    if (event.changedTouches.length === 0) return;
    const touch = event.changedTouches[0];
    const x = vp2px(touch.x) + offsetX;
    const y = vp2px(touch.y) + offsetY;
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
          this.renderFrame();
        })
        .onAreaChange((oldArea: Area, newArea: Area) => {
          this.areaWidth = vp2px(newArea.width as number);
          this.areaHeight = vp2px(newArea.height as number);
          this.updateViewport();
        })
        .onTouch((event: TouchEvent) => this.handleTouch(event))

      if (this.webCreated) {
        Stack() {
          Web({ src: 'about:blank', controller: this.webController })
            .width(px2vp(this.webRight - this.webLeft))
            .height(px2vp(this.webBottom - this.webTop))
            .position({
              x: px2vp(this.webLeft - this.webClipLeft),
              y: px2vp(this.webTop - this.webClipTop),
            })
            .javaScriptAccess(false)
            .fileAccess(false)
            .onControllerAttached(() => {
              this.webControllerAttached = true;
              setTimeout(() => this.updateWebContent(), 0);
            })
            .onPageEnd(() => {
              this.webControllerAttached = true;
              console.info('SVKApp Web pageEnd');
              this.updateWebContent();
            })

          Column()
            .width(px2vp(this.webRight - this.webLeft))
            .height(px2vp(this.webBottom - this.webTop))
            .position({
              x: px2vp(this.webLeft - this.webClipLeft),
              y: px2vp(this.webTop - this.webClipTop),
            })
            .backgroundColor('#00000000')
            .hitTestBehavior(HitTestMode.Block)
            .onTouch((event: TouchEvent) => this.handleTouch(event, this.webLeft, this.webTop))
        }
        .alignContent(Alignment.TopStart)
        .width(px2vp(this.webClipRight - this.webClipLeft))
        .height(px2vp(this.webClipBottom - this.webClipTop))
        .position({ x: px2vp(this.webClipLeft), y: px2vp(this.webClipTop) })
        .visibility(this.webVisible ? Visibility.Visible : Visibility.Hidden)
        .clip(true)
      }

      Canvas(this.overlayRenderer.context)
        .width('100%')
        .height('100%')
        .backgroundColor('#00000000')
        .hitTestBehavior(HitTestMode.None)
        .onReady(() => this.renderFrame())
    }
    .alignContent(Alignment.TopStart)
    .width('100%')
    .height('100%')
  }
}
