import webview from '@ohos.web.webview';
import svkNative from 'libsvkapp.so';

// 数值与 core 的 WebInputMode、GestureOwner、WebHit 一致。
export enum WebInputMode { Native, Coordinated, Scene }
export enum GestureOwner { Pending, Web, Scene }
export enum WebHit { Unknown, Content, Horizontal }

// 手势和控制器滚动不参与 ArkUI 的布局观察。
class WebInteraction {
  hit: WebHit = WebHit.Unknown;
  owner: GestureOwner = GestureOwner.Web;
  scrollY: number = 0;
  scrollListener: (scrollY: number) => void = () => {};
}

// 来自同一 C++ 帧的物理像素坐标。left/top 已包含文档平移，clip 仍是视口坐标。
export interface WebComponentState {
  routeId: number;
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
  inputMode: WebInputMode;
  inputEnabled: boolean;
  preload: boolean;
  transitionPreload: boolean;
  scrollY: number;
  background: number;
  html: string;
  url: string;
}

@Observed
export class WebComponentEntry {
  readonly key: string;
  state: WebComponentState;
  readonly interaction: WebInteraction = new WebInteraction();

  constructor(routeId: number, state: WebComponentState) {
    this.key = `${routeId}:${state.viewId}`;
    this.state = state;
    this.interaction.scrollY = state.scrollY;
  }
}

class WebBridge {
  interaction: WebInteraction | null = null;
  contentListener: (range: number) => void = () => {};

  setHorizontalTarget(horizontal: boolean): number {
    if (this.interaction === null) return GestureOwner.Web;
    this.interaction.hit = horizontal ? WebHit.Horizontal : WebHit.Content;
    return this.interaction.owner;
  }

  gestureOwner(): number {
    return this.interaction?.owner ?? GestureOwner.Web;
  }

  onContentChanged(range: number): void {
    this.contentListener(range);
  }
}

@Component
export struct WebComponentHost {
  @ObjectLink @Watch('updateWebContent') entry: WebComponentEntry;
  onDocumentHeight: (routeId: number, viewId: number, height: number) => void = () => {};
  onReady: (routeId: number) => void = () => {};
  private controller: webview.WebviewController = new webview.WebviewController();
  private bridge: WebBridge = new WebBridge();
  private attached: boolean = false;
  private active: boolean = false;
  private loadedHtml: string | null = null;
  private loadedUrl: string | null = null;
  private appliedScrollY: number = -1;
  private reportedHeight: number = -1;
  private documentRange: number = -1;

  aboutToAppear(): void {
    this.active = true;
    this.bridge.interaction = this.entry.interaction;
    this.entry.interaction.scrollListener = (scrollY: number) => this.applyScrollY(scrollY);
    this.bridge.contentListener = (range: number) => {
      if (!Number.isFinite(range) || range < 0) return;
      this.documentRange = range;
      this.reportDocumentHeight();
    };
  }

  aboutToDisappear(): void {
    this.active = false;
    this.attached = false;
    this.bridge.interaction = null;
    this.bridge.contentListener = () => {};
    this.entry.interaction.scrollListener = () => {};
  }

  private updateWebContent(): void {
    const state = this.entry.state;
    if (!this.active || !this.attached || (!state.visible && !state.preload)) return;
    try {
      if (state.url.length > 0 && this.loadedUrl !== state.url) {
        this.controller.loadUrl(state.url);
        this.loadedUrl = state.url;
        this.reportedHeight = -1;
        this.documentRange = -1;
        this.loadedHtml = null;
        this.appliedScrollY = -1;
      } else if (state.url.length === 0 && (this.loadedUrl !== null || this.loadedHtml !== state.html)) {
        // 空占位避免 HTML 中的 # 颜色值被当作 URL 片段解析。
        this.controller.loadData(state.html, 'text/html', 'UTF-8', ' ', ' ');
        this.loadedUrl = null;
        this.loadedHtml = state.html;
        this.appliedScrollY = -1;
      }
      this.applyScrollY(this.entry.interaction.scrollY);
    } catch (error) {
      console.error(`SVKApp Web update failed: ${JSON.stringify(error)}`);
    }
  }

  private applyScrollY(scrollY: number): void {
    if (!this.active || !this.attached || (!this.entry.state.visible && !this.entry.state.preload) ||
      this.entry.state.fitContent) return;
    if (Math.abs(this.appliedScrollY - scrollY) <= 0.5) return;
    try {
      this.controller.scrollTo(0, px2vp(scrollY), 0);
      this.appliedScrollY = scrollY;
    } catch (error) {
      console.error(`SVKApp Web scroll failed: ${JSON.stringify(error)}`);
    }
  }

  private reportDocumentHeight(settled: boolean = false): void {
    if (!this.active || !this.attached || this.entry.state.url.length === 0) return;
    try {
      const state = this.entry.state;
      // ArkWeb 在路由重建时可能短暂返回上一份文档的高度。优先取当前 DOM 的排版结果。
      if (this.documentRange < 0 && !settled) return;
      const height = this.documentRange >= 0 ? state.height + state.width * this.documentRange :
        vp2px(this.controller.getPageHeight());
      if (!Number.isFinite(height) || height <= 0 || height === this.reportedHeight) return;
      if (this.reportedHeight < 0 && state.inputMode !== WebInputMode.Native) {
        this.appliedScrollY = -1;
        this.applyScrollY(this.entry.interaction.scrollY);
      }
      this.reportedHeight = height;
      this.onDocumentHeight(this.entry.state.routeId, this.entry.state.viewId, height);
    } catch (error) {
      console.error(`SVKApp Web height failed: ${JSON.stringify(error)}`);
    }
  }

  private installInputBridge(): void {
    const coordinated = this.entry.state.inputMode !== WebInputMode.Native;
    this.controller.runJavaScript(`${svkNative.webInputScript}(${coordinated})`)
      .catch((error: Error) => {
        console.error(`SVKApp Web input bridge failed: ${error.message}`);
      });
  }

  build() {
    Stack() {
      Web({
        src: 'about:blank',
        controller: this.controller,
        renderMode: this.entry.state.fitContent ? RenderMode.SYNC_RENDER : RenderMode.ASYNC_RENDER,
      })
        .width(px2vp(Math.round(this.entry.state.width)))
        .height(this.entry.state.fitContent ? 'auto' : px2vp(Math.round(this.entry.state.height)))
        .layoutMode(this.entry.state.fitContent ? WebLayoutMode.FIT_CONTENT : WebLayoutMode.NONE)
        .position({
          x: px2vp(this.entry.state.visible ? this.entry.state.left - this.entry.state.clipLeft : 0),
          y: px2vp(this.entry.state.visible ? this.entry.state.top - this.entry.state.clipTop : 0),
        })
        .backgroundColor(this.entry.state.background)
        .opacity(this.entry.state.preload ? 0 : 1)
        .javaScriptAccess(this.entry.state.url.length > 0)
        // 远程排行页依赖 localStorage 缓存接口数据，ArkWeb 默认不开启 DOM Storage。
        .domStorageAccess(this.entry.state.url.length > 0)
        .javaScriptProxy({
          object: this.bridge,
          name: 'svkWeb',
          methodList: ['setHorizontalTarget', 'gestureOwner', 'onContentChanged'],
          controller: this.controller,
        })
        .fileAccess(false)
        .horizontalScrollBarAccess(false)
        .verticalScrollBarAccess(false)
        .overScrollMode(OverScrollMode.NEVER)
        .onControllerAttached(() => {
          this.attached = true;
          setTimeout(() => {
            if (!this.active) return;
            this.updateWebContent();
            if (this.entry.state.transitionPreload) this.onReady(this.entry.state.routeId);
          }, 0);
        })
        .onPageEnd((event) => {
          if (event?.url === 'about:blank' && this.entry.state.url.length > 0) return;
          this.appliedScrollY = -1;
          this.updateWebContent();
          const url = this.loadedUrl;
          if (url === null) return;
          this.installInputBridge();
          setTimeout(() => {
            if (this.active && this.loadedUrl === url) this.reportDocumentHeight(true);
          }, 500);
        })
    }
    .alignContent(Alignment.TopStart)
    .position({
      x: px2vp(this.entry.state.visible ? this.entry.state.clipLeft : this.entry.state.left),
      y: px2vp(this.entry.state.visible ? this.entry.state.clipTop : this.entry.state.top),
    })
    .width(px2vp(this.entry.state.visible ?
      Math.max(0, this.entry.state.clipRight - this.entry.state.clipLeft) : this.entry.state.width))
    .height(px2vp(this.entry.state.visible ?
      Math.max(0, this.entry.state.clipBottom - this.entry.state.clipTop) : this.entry.state.height))
    .clip(true)
    // 隐藏预取仍挂载 ArkWeb 以完成初始化，子 Web 的 opacity 保持为 0。
    .visibility(this.entry.state.visible || this.entry.state.preload ? Visibility.Visible : Visibility.Hidden)
  }
}
