package com.svkapp.demo

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Rect
import android.view.Gravity
import android.view.View
import android.webkit.JavascriptInterface
import android.webkit.WebView
import android.webkit.WebViewClient
import android.widget.FrameLayout
import android.util.Log
import kotlin.math.ceil
import kotlin.math.floor
import kotlin.math.roundToInt

// 数值与 core 的 WebInputMode、GestureOwner、WebHit 一致。
internal enum class WebInputMode { Native, Coordinated, Scene }
internal enum class GestureOwner { Pending, Web, Scene }
internal enum class WebHit { Unknown, Content, Horizontal }

internal class InteractiveWebView(context: Context) : WebView(context) {
    var inputMode = WebInputMode.Native
    var inputEnabled = true
    // JavascriptInterface 运行在 WebView 的桥接线程，只交换命中结果和归属。
    @Volatile var hit = WebHit.Unknown
    @Volatile var owner = GestureOwner.Web

    // 使用当前合成视口的物理像素范围，避免异步排版期间按过期文档高度滚出内容。
    fun maxScrollY(): Int = (computeVerticalScrollRange() - computeVerticalScrollExtent()).coerceAtLeast(0)
}

// 按 RouteId + ViewId 保持 WebView，转场中可同时保留离场和入场 Route 的实例。
// beginFrame/sync/endFrame 在 UI 线程组成一次完整快照；暂时不可见的节点只隐藏不销毁，
// 节点从快照消失时才移除并释放，迟到的高度回调同时校验 Route 和 Entry 代次。
class WebComponentHost(
    private val container: FrameLayout,
    private val onDocumentHeight: (Long, Long, Float) -> Unit,
    private val onPreloadReady: (Long) -> Unit,
) {
    private data class WebKey(val routeId: Long, val viewId: Long)

    private class Entry(val view: InteractiveWebView) {
        var html: String? = null
        var url: String? = null
        var scrollY = 0
        var reportedHeight = -1.0F
        var visualRequest = 0L
        private var preRaster = false
        private val clip = Rect()
        var background: Int? = null
        var left = 0.0F
        var top = 0.0F
        var right = 0.0F
        var bottom = 0.0F
        var clipLeft = 0.0F
        var clipTop = 0.0F
        var clipRight = 0.0F
        var clipBottom = 0.0F

        fun updateClip() {
            val x0 = floor(clipLeft - left).toInt()
            val y0 = floor(clipTop - top).toInt()
            val x1 = ceil(clipRight - left).toInt()
            val y1 = ceil(clipBottom - top).toInt()
            if (clip.left == x0 && clip.top == y0 && clip.right == x1 && clip.bottom == y1) return
            clip.set(x0, y0, x1, y1)
            view.clipBounds = clip
        }

        fun setPreRasterEnabled(enabled: Boolean) {
            if (preRaster == enabled) return
            view.settings.offscreenPreRaster = enabled
            preRaster = enabled
        }

        fun applyScroll(offset: Int) {
            if (scrollY == offset && view.inputMode == WebInputMode.Native) return
            scrollY = offset
            if (view.scrollY == offset) return
            val target = offset.coerceIn(0, view.maxScrollY())
            if (view.scrollY != target) view.scrollTo(view.scrollX, target)
        }

        fun contains(x: Float, y: Float): Boolean {
            return view.visibility == View.VISIBLE &&
                x >= left && x < right && y >= top && y < bottom &&
                x >= clipLeft && x < clipRight && y >= clipTop && y < clipBottom
        }
    }

    private class WebBridge(
        private val view: InteractiveWebView,
        private val contentChanged: () -> Unit,
    ) {
        @JavascriptInterface
        fun setHorizontalTarget(horizontal: Boolean): Int {
            view.hit = if (horizontal) WebHit.Horizontal else WebHit.Content
            return view.owner.ordinal
        }

        @JavascriptInterface
        fun gestureOwner(): Int = view.owner.ordinal

        private var previousRange = -1.0

        @JavascriptInterface
        fun onContentChanged(range: Double) {
            if (!range.isFinite() || range < 0.0 || range == previousRange) return
            previousRange = range
            contentChanged()
        }
    }

    private val entries = mutableMapOf<WebKey, Entry>()
    private val seen = mutableListOf<WebKey>()
    private val preparedRoutes = linkedSetOf<Long>()
    private var mountedOrder = emptyList<WebKey>()

    fun beginFrame() {
        seen.clear()
    }

    // 接收一个节点的完整帧描述。几何、来源和输入模式逐项比对，未变化的网页不重复加载。
    // preload 节点必须在目标布局位置提前创建并开始加载，但本帧保持透明且不接收输入。
    @SuppressLint("SetJavaScriptEnabled")
    fun sync(
        routeId: Long,
        viewId: Long,
        left: Float,
        top: Float,
        width: Float,
        height: Float,
        clipLeft: Float,
        clipTop: Float,
        clipRight: Float,
        clipBottom: Float,
        html: String,
        scrollY: Float,
        background: Int,
        url: String,
        inputMode: Int,
        inputEnabled: Boolean,
        preload: Boolean,
        transitionPreload: Boolean,
    ) {
        val key = WebKey(routeId, viewId)
        seen.add(key)
        entries[key]?.view?.inputEnabled = inputEnabled
        val clipVisible = clipRight > clipLeft && clipBottom > clipTop
        val existing = entries[key]
        val entry = if (existing != null) {
            existing
        } else {
            // 普通隐藏节点只保留已有实例；preload 使用 bounds 提前创建，无需可见裁剪。
            if (!clipVisible && !preload) return
            val created = createWebView(key)
            if (transitionPreload) preparedRoutes.add(routeId)
            entries[key] = created
            created
        }
        entry.view.inputEnabled = inputEnabled
        if (!clipVisible && !preload) {
            entry.setPreRasterEnabled(false)
            entry.view.visibility = View.INVISIBLE
            return
        }
        val view = entry.view
        view.inputMode = WebInputMode.entries[inputMode]
        view.inputEnabled = inputEnabled
        entry.left = left
        entry.top = top
        entry.right = left + width
        entry.bottom = top + height
        entry.clipLeft = clipLeft
        entry.clipTop = clipTop
        entry.clipRight = clipRight
        entry.clipBottom = clipBottom
        val pixelWidth = width.roundToInt()
        val pixelHeight = height.roundToInt()
        val params = view.layoutParams
        if (params.width != pixelWidth || params.height != pixelHeight) {
            // 描述使用物理左上角坐标，与系统布局方向无关。
            view.layoutParams = FrameLayout.LayoutParams(pixelWidth, pixelHeight, Gravity.TOP or Gravity.LEFT)
        }
        view.translationX = left
        view.translationY = top
        entry.updateClip()
        if (entry.background != background) {
            entry.background = background
            view.setBackgroundColor(background)
        }
        val remote = url.isNotEmpty()
        val wasHidden = view.visibility != View.VISIBLE
        if (preload) {
            // 目标位置已排版，但动画开始前不能出现在离场页面之上；透明视图仍可加载和首绘。
            view.visibility = View.VISIBLE
            view.alpha = 0.0F
            entry.setPreRasterEnabled(false)
        } else {
            view.visibility = View.VISIBLE
            view.alpha = 1.0F
            // 只预绘当前可见、尺寸受限的联动视口，Header 收起时底部新露出的区域可直接合成。
            entry.setPreRasterEnabled(remote && view.inputMode == WebInputMode.Coordinated &&
                pixelWidth <= container.width && pixelHeight <= container.height)
        }
        if (remote && entry.url != url) {
            view.settings.javaScriptEnabled = true
            // 排行页的请求缓存和持仓数据依赖 localStorage；WebView 默认关闭 DOM Storage。
            view.settings.domStorageEnabled = true
            entry.url = url
            entry.html = null
            entry.reportedHeight = -1.0F
            view.loadUrl(url)
        } else if (!remote && (entry.url != null || entry.html != html)) {
            view.settings.javaScriptEnabled = false
            entry.url = null
            entry.html = html
            entry.reportedHeight = -1.0F
            view.loadDataWithBaseURL(null, html, "text/html", "UTF-8", null)
        }
        entry.applyScroll(scrollY.roundToInt())
        if (!preload && wasHidden && remote) requestContentHeight(key, entry)
    }

    // 与上一帧共享实例和裁剪视口。固定视口只滚内部，整页平移时同步更新命中和局部裁剪。
    fun syncScroll(routeId: Long, viewId: Long, top: Float, scrollY: Float) {
        val entry = entries[WebKey(routeId, viewId)] ?: return
        if (top != entry.top) {
            entry.bottom += top - entry.top
            entry.top = top
            entry.view.translationY = top
            entry.updateClip()
        }
        entry.applyScroll(scrollY.roundToInt())
    }

    fun endFrame() {
        // 未出现在本帧描述中的节点才销毁；seen 也包含裁剪为空的节点，因此隐藏不会误删。
        for (key in entries.keys.toList()) {
            if (key !in seen) {
                Log.d("SVKAppWeb", "remove route=${key.routeId} view=${key.viewId}")
                removeWebView(entries.remove(key)!!.view)
            }
        }
        // bringToFront 按 ViewTree 顺序重排系统 Web，后面的节点位于更上层。
        val nextOrder = seen.filter { it in entries }
        if (nextOrder != mountedOrder) {
            for (key in nextOrder) entries.getValue(key).view.bringToFront()
            mountedOrder = nextOrder
        }
        if (preparedRoutes.isNotEmpty()) {
            val ready = preparedRoutes.toList()
            preparedRoutes.clear()
            for (route in ready) onPreloadReady(route)
        }
    }

    internal fun findWebView(x: Float, y: Float): InteractiveWebView? {
        for (key in mountedOrder.asReversed()) {
            val entry = entries[key] ?: continue
            if (entry.view.inputEnabled && entry.contains(x, y)) return entry.view
        }
        return null
    }

    fun pause() {
        for (entry in entries.values) entry.view.onPause()
    }

    fun resume() {
        for (entry in entries.values) entry.view.onResume()
    }

    fun destroy() {
        val views = entries.values.map { it.view }
        entries.clear()
        seen.clear()
        mountedOrder = emptyList()
        for (view in views) removeWebView(view)
    }

    private fun createWebView(key: WebKey): Entry {
        Log.d("SVKAppWeb", "create route=${key.routeId} view=${key.viewId}")
        val view = InteractiveWebView(container.context)
        view.settings.javaScriptEnabled = false
        view.settings.allowFileAccess = false
        view.settings.allowContentAccess = false
        view.settings.builtInZoomControls = false
        view.settings.displayZoomControls = false
        view.overScrollMode = View.OVER_SCROLL_NEVER
        view.isVerticalScrollBarEnabled = false
        view.isHorizontalScrollBarEnabled = false
        val entry = Entry(view)
        view.addJavascriptInterface(WebBridge(view) {
            view.post { requestContentHeight(key, entry) }
        }, "svkWeb")
        view.addOnLayoutChangeListener { _, left, top, right, bottom, oldLeft, oldTop, oldRight, oldBottom ->
            if (right - left != oldRight - oldLeft || bottom - top != oldBottom - oldTop) {
                requestContentHeight(key, entry)
            }
        }
        view.webViewClient = object : WebViewClient() {
            override fun onPageFinished(view: WebView, url: String) {
                if (entries[key] !== entry) return
                if (entry.url == null) return
                val coordinated = entry.view.inputMode != WebInputMode.Native
                view.evaluateJavascript("${NativeBridge.nativeWebInputScript()}($coordinated)", null)
                requestContentHeight(key, entry)
            }
        }
        container.addView(view)
        return entry
    }

    // DOM 通知可能早于 Chromium 更新原生滚动范围。只在相应的页面状态可绘制后回报，
    // 期间若换页、移除节点或又发生重排，旧回调作废。
    private fun requestContentHeight(key: WebKey, entry: Entry) {
        val view = entry.view
        if (entries[key] !== entry || entry.url == null || view.visibility != View.VISIBLE) return
        val source = entry.url
        view.postVisualStateCallback(++entry.visualRequest, object : WebView.VisualStateCallback() {
            override fun onComplete(requestId: Long) {
                if (entries[key] !== entry || source != entry.url || entry.visualRequest != requestId) return
                if (view.height <= 0 || view.visibility != View.VISIBLE) return
                // 首次同步时文档可能尚未排版。即便高度和离开 Route 时相同，也要重试原偏移。
                entry.applyScroll(entry.scrollY)
                val height = view.height.toFloat() + view.maxScrollY()
                if (entry.reportedHeight == height) return
                entry.reportedHeight = height
                onDocumentHeight(key.routeId, key.viewId, height)
            }
        })
    }

    private fun removeWebView(view: InteractiveWebView) {
        container.removeView(view)
        view.destroy()
    }
}
