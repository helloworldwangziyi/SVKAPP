import webview from '@ohos.web.webview';
import { RectShape } from '@kit.ArkUI';

// 来自同一 C++ 帧的物理像素坐标。left/top 已包含文档平移，clip 仍是视口坐标。
export interface WebComponentState {
  viewId: number;
  left: number;
  top: number;
  width: number;
  height: number;
  clipLeft: number;
  clipTop: number;
  clipRight: number;
  clipBottom: number;
  visible: boolean;
  fitContent: boolean;
  scrollY: number;
  background: number;
  html: string;
  url: string;
}

@Observed
export class WebComponentEntry {
  readonly key: string;
  state: WebComponentState;

  constructor(routeId: number, state: WebComponentState) {
    this.key = `${routeId}:${state.viewId}`;
    this.state = state;
  }
}

@Component
export struct WebComponentHost {
  @ObjectLink @Watch('updateWebContent') entry: WebComponentEntry;
  private controller: webview.WebviewController = new webview.WebviewController();
  private attached: boolean = false;
  private active: boolean = false;
  private loadedHtml: string | null = null;
  private loadedUrl: string | null = null;
  private appliedScrollY: number = -1;

  aboutToAppear(): void {
    this.active = true;
  }

  aboutToDisappear(): void {
    this.active = false;
    this.attached = false;
  }

  private updateWebContent(): void {
    const state = this.entry.state;
    if (!this.active || !this.attached || !state.visible) return;
    try {
      if (state.url.length > 0 && this.loadedUrl !== state.url) {
        this.controller.loadUrl(state.url);
        this.loadedUrl = state.url;
        this.loadedHtml = null;
        this.appliedScrollY = -1;
      } else if (state.url.length === 0 && (this.loadedUrl !== null || this.loadedHtml !== state.html)) {
        // 空占位避免 HTML 中的 # 颜色值被当作 URL 片段解析。
        this.controller.loadData(state.html, 'text/html', 'UTF-8', ' ', ' ');
        this.loadedUrl = null;
        this.loadedHtml = state.html;
        this.appliedScrollY = -1;
      }
      if (!state.fitContent && Math.abs(this.appliedScrollY - state.scrollY) > 0.5) {
        this.controller.scrollTo(0, px2vp(state.scrollY), 0);
        this.appliedScrollY = state.scrollY;
      }
    } catch (error) {
      console.error(`SVKApp Web update failed: ${JSON.stringify(error)}`);
    }
  }

  build() {
    Stack() {
      Web({ src: 'about:blank', controller: this.controller, renderMode: RenderMode.SYNC_RENDER })
        .width(px2vp(Math.round(this.entry.state.width)))
        .height(this.entry.state.fitContent ? 'auto' : px2vp(Math.round(this.entry.state.height)))
        .layoutMode(this.entry.state.fitContent ? WebLayoutMode.FIT_CONTENT : WebLayoutMode.NONE)
        .position({ x: 0, y: 0 })
        .translate({ x: px2vp(this.entry.state.left), y: px2vp(this.entry.state.top) })
        .backgroundColor(this.entry.state.background)
        .javaScriptAccess(this.entry.state.url.length > 0)
        .fileAccess(false)
        .horizontalScrollBarAccess(false)
        .verticalScrollBarAccess(false)
        .onControllerAttached(() => {
          this.attached = true;
          setTimeout(() => this.updateWebContent(), 0);
        })
        .onPageEnd(() => {
          this.appliedScrollY = -1;
          this.updateWebContent();
        })
    }
    .alignContent(Alignment.TopStart)
    .width('100%')
    .height('100%')
    .clipShape(new RectShape({
      width: px2vp(this.entry.state.clipRight - this.entry.state.clipLeft),
      height: px2vp(this.entry.state.clipBottom - this.entry.state.clipTop),
    }).offset({ x: px2vp(this.entry.state.clipLeft), y: px2vp(this.entry.state.clipTop) }))
    .visibility(this.entry.state.visible ? Visibility.Visible : Visibility.Hidden)
  }
}
