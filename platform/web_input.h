#pragma once

namespace svk::platform {

// 两端注入同一份文档适配脚本。网页提供按下命中，不提交坐标、时间或滚动量。
// gestureOwner 对应 GestureOwner，通过平台读取已锁定的结果，避免逐帧跨 JS 桥传递拖动。
inline constexpr char kWebInputScript[] = R"JS(
(function (coordinated) {
  const bridge = window.svkWeb;
  if (!bridge || !document.documentElement || location.href === 'about:blank' || window.__svkInputInstalled) return;
  let scheduled = false;
  function contentChanged() {
    if (scheduled) return;
    scheduled = true;
    requestAnimationFrame(() => {
      scheduled = false;
      const root = document.scrollingElement || document.documentElement;
      // CSS 像素与宿主物理像素可能比例不同。按布局视口宽度归一化，只回报可滚动的部分。
      if (window.innerWidth > 0 && root.clientHeight > 0) {
        const range = Math.max(0, root.scrollHeight - root.clientHeight);
        bridge.onContentChanged(range / window.innerWidth);
      }
    });
  }
  if (typeof ResizeObserver !== 'undefined') {
    const resize = new ResizeObserver(contentChanged);
    resize.observe(document.documentElement);
    if (document.body) resize.observe(document.body);
  }
  new MutationObserver(contentChanged).observe(document.documentElement, {
    childList: true, subtree: true, characterData: true
  });
  window.addEventListener('load', contentChanged);
  window.addEventListener('resize', contentChanged);
  contentChanged();
  window.__svkInputInstalled = true;

  if (!coordinated) return;
  // 禁止浏览器另起纵向滚动，保留原生横向溢出容器和控件的默认行为。
  document.documentElement.style.touchAction = 'pan-x';
  const pending = 0, web = 1, scene = 2;
  let owner = web;
  let chart = false;
  let firstTouch = null;
  let firstPointer = null;
  const capture = {capture: true, passive: false};

  function start(event) {
    let horizontal = false;
    chart = false;
    for (const element of event.composedPath()) {
      if (!(element instanceof Element)) continue;
      if (element.matches('canvas, [_echarts_instance_]')) {
        chart = true;
        break;
      }
      if (element.matches('[data-svk-horizontal], input[type=range]') ||
          (element.scrollWidth > element.clientWidth + 1 &&
           /^(auto|scroll)$/.test(getComputedStyle(element).overflowX))) horizontal = true;
    }
    owner = bridge.setHorizontalTarget(chart || horizontal);
  }
  window.addEventListener('pointerdown', event => {
    if (!event.isTrusted || event.pointerType !== 'touch' || !event.isPrimary) return;
    firstPointer = event;
    start(event);
    if (chart && owner !== web) event.stopImmediatePropagation();
  }, true);
  window.addEventListener('touchstart', event => {
    if (!event.isTrusted || event.touches.length !== 1) return;
    if (!firstPointer) start(event);
    firstTouch = event.touches[0];
    if (chart && owner !== web) event.stopImmediatePropagation();
  }, true);

  // 图表在按下时就显示提示或移动滑块。只在点击或横滑成立后把起点交给图表。
  function resolve(event) {
    if (owner !== pending) return;
    owner = bridge.gestureOwner();
    if (owner === pending && (event.type === 'touchend' || event.type === 'pointerup')) owner = web;
    if (owner === pending) return;
    if (chart && owner === web) {
      if (firstPointer) firstPointer.target.dispatchEvent(new PointerEvent('pointerdown', firstPointer));
      if (firstTouch) firstTouch.target.dispatchEvent(new TouchEvent('touchstart', {
        bubbles: true, cancelable: true, touches: [firstTouch],
        targetTouches: [firstTouch], changedTouches: [firstTouch]
      }));
    } else if (!chart && owner === scene) {
      // ArkUI 的 Web 响应链在按下时固定。接管后结束网页已收到的序列。
      if (firstPointer) firstPointer.target.dispatchEvent(new PointerEvent('pointercancel', firstPointer));
      if (firstTouch) firstTouch.target.dispatchEvent(new TouchEvent('touchcancel', {
        bubbles: true, changedTouches: [firstTouch]
      }));
    }
  }
  function finish() {
    owner = web;
    chart = false;
    firstPointer = null;
    firstTouch = null;
  }
  function filter(event) {
    if (!event.isTrusted || (!firstPointer && !firstTouch)) return;
    resolve(event);
    if (owner === scene || (chart && owner === pending)) event.stopImmediatePropagation();
    if (event.cancelable && (owner === scene || (chart && event.type === 'touchmove'))) event.preventDefault();
    if (event.type === 'touchend') finish();
  }
  for (const name of ['pointermove', 'pointerup', 'touchmove', 'touchend']) {
    window.addEventListener(name, filter, capture);
  }
  window.addEventListener('touchcancel', event => { if (event.isTrusted) finish(); }, true);
})
)JS";

} // namespace svk::platform
